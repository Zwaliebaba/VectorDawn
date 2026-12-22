#include "pch.h"

#include "WaveDirector.h"

#include <DirectXMath.h>

#include "Motion.h"
#include "Vitals.h"

#include <algorithm>
#include <cstddef>

using namespace DirectX;

namespace Game
{

namespace
{

// How often a search for the ways to the player is begun: three times a second at the most.
constexpr std::uint32_t WAYS_EVERY_TICKS = 10;

// How much of that search one tick does, in corners of the ground's grid (ADR-034). A whole search goes
// outward from every corner within the ways' reach, ten thousand of them on open ground with a grid of
// two meters, and done in one tick it made every tenth step of the server many times as long as the
// others. At this many a tick it takes five ticks there. The ways then lead to where the player was up
// to half a second ago, and no longer up to a third: at a sprint under four meters away, two steps of
// that grid. A soldier that sees the player does not go by them.
constexpr std::size_t WAY_CORNERS_PER_TICK = 2048;

// How many places around the player a new soldier tries before it arrives where it cannot walk from.
constexpr int ARRIVE_BEARINGS = 16;

} // namespace

WaveDirector::WaveDirector(SoldierId _player, const WaveTuning& _tuning)
  : m_tuning(_tuning),
    m_random(_tuning.seed),
    m_player(_player)
{
}

std::uint32_t WaveDirector::SoldiersIn(std::uint32_t _wave) const noexcept
{
  if (_wave == 0)
  {
    return 0;
  }
  const std::uint64_t timesGrown = (_wave - 1) / std::max<std::uint32_t>(m_tuning.wavesOfEachSize, 1);
  const std::uint64_t grown = m_tuning.firstWaveSoldiers + timesGrown * m_tuning.soldiersAddedPerWave;
  return static_cast<std::uint32_t>(std::min<std::uint64_t>(grown, m_tuning.mostSoldiers));
}

std::uint32_t WaveDirector::RunnersIn(std::uint32_t _wave) const noexcept
{
  if (_wave == 0 || !m_tuning.mixesRunners)
  {
    return 0;
  }
  const std::uint64_t timesGrown = _wave / std::max<std::uint32_t>(m_tuning.wavesOfEachSize, 1);
  const std::uint64_t grown = m_tuning.firstWaveRunners + timesGrown * m_tuning.runnersAddedPerWave;
  return static_cast<std::uint32_t>(std::min<std::uint64_t>(grown, m_tuning.mostRunners));
}

void WaveDirector::SetRunnerTuning(const RunnerAiTuning& _tuning) noexcept
{
  m_tuning.runner = _tuning;
  for (RunnerAi& mind : m_runnerMinds)
  {
    mind.Retune(_tuning);
  }
}

void WaveDirector::SetSoldierTuning(const SoldierAiTuning& _tuning) noexcept
{
  m_tuning.soldier = _tuning;
  for (SoldierAi& mind : m_minds)
  {
    mind.Retune(_tuning);
  }
}

void WaveDirector::Step(Simulation& _simulation)
{
  StepPlayer(_simulation);
  LeadWays(_simulation);

  const std::size_t inWave = std::min<std::size_t>(SoldiersIn(m_wave), m_soldiers.size());
  m_standing = 0;
  for (std::size_t index = 0; index < inWave; ++index)
  {
    const Soldier* soldier = _simulation.Find(m_soldiers[index]);
    m_standing += soldier != nullptr && IsAlive(soldier->vitals) ? 1U : 0U;
  }
  // A runner that stands is of this wave: the last wave did not end before every one of its own had fallen.
  for (const SoldierId id : m_runners)
  {
    const Soldier* runner = _simulation.Find(id);
    m_standing += runner != nullptr && IsAlive(runner->vitals) ? 1U : 0U;
  }

  if (m_standing == 0)
  {
    if (m_quietTicks < m_tuning.ticksBetweenWaves)
    {
      if (m_quietTicks == 0 && m_wave > 0 && m_tuning.mendsPlayerBetweenWaves)
      {
        const Soldier* player = _simulation.Find(m_player);
        if (player != nullptr && IsAlive(player->vitals))
        {
          _simulation.Restore(m_player);
        }
      }
      ++m_quietTicks;
      return;
    }
    StartWave(_simulation);
  }

  const Soldier* player = _simulation.Find(m_player);
  const WayField* ways = m_ways.has_value() ? &*m_ways : nullptr;
  for (std::size_t index = 0; index < m_soldiers.size(); ++index)
  {
    const Soldier* soldier = _simulation.Find(m_soldiers[index]);
    if (soldier != nullptr && IsAlive(soldier->vitals))
    {
      _simulation.Command(soldier->id, m_minds[index].Think(_simulation.World(), *soldier, player, m_random, ways));
    }
  }
  // The design has misprints go for everyone. Here they go for the player alone: a soldier of the waves
  // knows no enemy but the player, and would be struck from behind without turning round.
  for (std::size_t index = 0; index < m_runners.size(); ++index)
  {
    const Soldier* runner = _simulation.Find(m_runners[index]);
    if (runner != nullptr && IsAlive(runner->vitals))
    {
      _simulation.Command(runner->id, m_runnerMinds[index].Think(*runner, player, m_random));
    }
  }
}

void WaveDirector::LeadWays(const Simulation& _simulation)
{
  const Soldier* player = _simulation.Find(m_player);
  if (player == nullptr || !IsAlive(player->vitals))
  {
    return;
  }
  // The ways to the player are a search over the ground, so they follow it a few times a second and not
  // every tick, and each tick does a part of the search and not all of it.
  if (!m_ways.has_value())
  {
    // The first is done whole: a wave that starts on this tick puts its soldiers where they can walk from.
    m_ways.emplace(_simulation.World());
    m_ways->LeadTo(XMLoadFloat3(&player->motion.feet));
    m_ticksUntilWays = WAYS_EVERY_TICKS;
  }
  else if (m_ticksUntilWays == 0 && !m_ways->IsSearching())
  {
    m_ways->BeginLeadTo(XMLoadFloat3(&player->motion.feet));
    m_ticksUntilWays = WAYS_EVERY_TICKS;
  }
  m_ways->Search(WAY_CORNERS_PER_TICK);
  if (m_ticksUntilWays > 0)
  {
    --m_ticksUntilWays;
  }
}

void WaveDirector::StepPlayer(Simulation& _simulation)
{
  const Soldier* player = _simulation.Find(m_player);
  if (player == nullptr || IsAlive(player->vitals))
  {
    m_playerDownTicks = 0;
    return;
  }
  if (m_playerDownTicks == 0)
  {
    ++m_playerDeaths;
  }
  if (++m_playerDownTicks > m_tuning.playerRespawnTicks)
  {
    // The player reappears in place (Design/03-mvp.md, section 3).
    _simulation.Restore(m_player);
    m_playerDownTicks = 0;
  }
}

void WaveDirector::StartWave(Simulation& _simulation)
{
  ++m_wave;
  m_quietTicks = 0;
  const std::uint32_t soldiers = SoldiersIn(m_wave);
  m_standing = soldiers + RunnersIn(m_wave);

  const Soldier* player = _simulation.Find(m_player);
  const XMVECTOR center = player != nullptr ? XMLoadFloat3(&player->motion.feet) : XMVectorZero();

  for (std::size_t index = 0; index < soldiers; ++index)
  {
    if (index < m_soldiers.size())
    {
      // A soldier that fought before reappears where it fell.
      _simulation.Restore(m_soldiers[index], m_tuning.soldier.strength);
      m_minds[index].Reset();
      continue;
    }
    // A soldier new to the fight arrives at a distance, anywhere around the player, facing it.
    float bearingRadians = m_random.Unit() * XM_2PI;
    XMVECTOR place = XMVectorAdd(center, XMVectorScale(FacingOf(bearingRadians), m_tuning.arriveMeters));
    // Where nobody can walk from is no place to arrive: look further round the player for one.
    for (int turn = 1; turn < ARRIVE_BEARINGS && m_ways.has_value() && m_ways->MetersFrom(place) == WayField::NO_WAY; ++turn)
    {
      bearingRadians += XM_2PI / static_cast<float>(ARRIVE_BEARINGS);
      place = XMVectorAdd(center, XMVectorScale(FacingOf(bearingRadians), m_tuning.arriveMeters));
    }
    m_soldiers.push_back(_simulation.Spawn(XMVectorGetX(place), XMVectorGetZ(place), bearingRadians + XM_PI));
    _simulation.Restore(m_soldiers.back(), m_tuning.soldier.strength);
    _simulation.SetGivesWay(m_soldiers.back(), true);
    m_minds.emplace_back(m_tuning.soldier);
    // Every other soldier goes around cover the other way.
    m_minds.back().SetFlank(m_minds.size() % 2 == 0 ? -1.0f : 1.0f);
  }
  SendPack(_simulation);
}

void WaveDirector::SendPack(Simulation& _simulation)
{
  const std::uint32_t runners = RunnersIn(m_wave);
  if (runners == 0)
  {
    return;
  }
  const Soldier* player = _simulation.Find(m_player);
  const XMVECTOR center = player != nullptr ? XMLoadFloat3(&player->motion.feet) : XMVectorZero();

  // The pack comes from one side, anywhere around the player, in a row across the way it will run.
  const float bearingRadians = m_random.Unit() * XM_2PI;
  const XMVECTOR outward = FacingOf(bearingRadians);
  const XMVECTOR middle = XMVectorAdd(center, XMVectorScale(outward, m_tuning.packArrivesMeters));
  for (std::uint32_t index = 0; index < runners; ++index)
  {
    const float alongRow = (static_cast<float>(index) - static_cast<float>(runners - 1) * 0.5f) * m_tuning.packSpacingMeters;
    const XMVECTOR place = XMVectorAdd(middle, XMVectorScale(AcrossOf(outward), alongRow));
    if (index < m_runners.size())
    {
      _simulation.Place(m_runners[index], XMVectorGetX(place), XMVectorGetZ(place));
      m_runnerMinds[index].Reset();
    }
    else
    {
      m_runners.push_back(_simulation.Spawn(XMVectorGetX(place), XMVectorGetZ(place), bearingRadians + XM_PI, BodyKind::Runner));
      m_runnerMinds.emplace_back(m_tuning.runner);
      _simulation.SetGivesWay(m_runners.back(), true);
    }
    _simulation.Restore(m_runners[index], m_tuning.runner.strength);
  }
}

} // namespace Game
