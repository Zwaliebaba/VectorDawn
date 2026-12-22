#include "pch.h"

#include "OrderDirector.h"

#include <DirectXMath.h>

#include "Motion.h"
#include "SiteKit.h"
#include "Vitals.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

using namespace DirectX;

namespace Game
{

namespace
{

// How often the ways to the player are worked out again, as for the waves: three times a second.
constexpr std::uint32_t WAYS_EVERY_TICKS = 10;
// Riflemen stand in groups of this many.
constexpr std::size_t GROUP_RIFLEMEN = 2;
constexpr std::uint16_t MOST_COUNTED = 0xFFFFU;
constexpr std::uint32_t MOST_MONEY = 0xFFFFFFFFU;

constexpr std::array<GarrisonDesc, STRONGEST_ORDER_STRENGTH> GARRISONS = {
  GarrisonDesc{.riflemen = 2, .runners = 0}, GarrisonDesc{.riflemen = 2, .runners = 2}, GarrisonDesc{.riflemen = 3, .runners = 3},
  GarrisonDesc{.riflemen = 4, .runners = 4}, GarrisonDesc{.riflemen = 5, .runners = 6}};

[[nodiscard]] float PointsOf(const Soldier& _soldier) noexcept
{
  return _soldier.vitals.shieldPoints + _soldier.vitals.platingPoints;
}

[[nodiscard]] float XM_CALLCONV FlatMeters(FXMVECTOR _feet, float _xMeters, float _zMeters) noexcept
{
  return std::hypot(XMVectorGetX(_feet) - _xMeters, XMVectorGetZ(_feet) - _zMeters);
}

} // namespace

GarrisonDesc GarrisonOf(std::uint8_t _strength) noexcept
{
  return GARRISONS[std::clamp(_strength, WEAKEST_ORDER_STRENGTH, STRONGEST_ORDER_STRENGTH) - WEAKEST_ORDER_STRENGTH];
}

OrderDirector::OrderDirector(SoldierId _player, const Arena& _arena, const OrderTuning& _tuning)
  : m_tuning(_tuning),
    m_random(_tuning.seed),
    m_desk(_arena.Sites().size(), _tuning.seed),
    m_player(_player),
    m_sites(_arena.Sites()),
    m_hub(_arena.Hub().value_or(Arena::HubDesc{})),
    m_start(_arena.Start())
{
  ShowOffers();
}

void OrderDirector::ShowOffers() noexcept
{
  const std::span<const OrderOffer> offers = m_desk.Offers();
  m_board.offerCount = static_cast<std::uint8_t>(offers.size());
  std::ranges::copy(offers, m_board.offers.begin());
}

std::vector<SoldierId> OrderDirector::Garrison() const
{
  std::vector<SoldierId> garrison;
  garrison.reserve(m_riflemenOut + m_runnersOut);
  for (std::size_t index = 0; index < m_riflemenOut; ++index)
  {
    garrison.push_back(m_riflemen[index].id);
  }
  for (std::size_t index = 0; index < m_runnersOut; ++index)
  {
    garrison.push_back(m_runners[index].id);
  }
  return garrison;
}

bool OrderDirector::IsAwake(SoldierId _id) const noexcept
{
  const auto isAwake = [this, _id](const std::vector<Guard>& _guards, std::size_t _out)
  {
    for (std::size_t index = 0; index < _out; ++index)
    {
      if (_guards[index].id == _id)
      {
        return static_cast<bool>(m_groupAwake[_guards[index].group]);
      }
    }
    return false;
  };
  return isAwake(m_riflemen, m_riflemenOut) || isAwake(m_runners, m_runnersOut);
}

void OrderDirector::SetSoldierTuning(const SoldierAiTuning& _tuning) noexcept
{
  m_tuning.soldier = _tuning;
  for (SoldierAi& mind : m_minds)
  {
    mind.Retune(_tuning);
  }
}

void OrderDirector::SetRunnerTuning(const RunnerAiTuning& _tuning) noexcept
{
  m_tuning.runner = _tuning;
  for (RunnerAi& mind : m_runnerMinds)
  {
    mind.Retune(_tuning);
  }
}

void OrderDirector::SetMoney(std::uint32_t _money) noexcept
{
  m_board.money = _money;
  ++m_revision;
}

void OrderDirector::GiveWays(WayField&& _ways)
{
  m_ways.emplace(std::move(_ways));
  m_ticksUntilWays = 0;
}

bool OrderDirector::Take(std::size_t _offer, const OrderOffer& _seen, Simulation& _simulation)
{
  const Soldier* player = _simulation.Find(m_player);
  if (m_board.stage != OrderStage::None || player == nullptr || !IsAlive(player->vitals))
  {
    return false;
  }
  // The server decides whether the player is at the terminal: a client that says so is not believed.
  if (FlatMeters(XMLoadFloat3(&player->motion.feet), m_hub.terminalXMeters, m_hub.terminalZMeters) > TERMINAL_REACH_METERS)
  {
    return false;
  }
  const std::span<const OrderOffer> offers = m_desk.Offers();
  if (_offer >= offers.size() || offers[_offer] != _seen || _seen.site >= m_sites.size())
  {
    return false;
  }
  OrderOffer taken;
  if (!m_desk.Take(_offer, taken))
  {
    return false;
  }
  m_board.active = taken;
  m_board.stage = OrderStage::Out;
  m_orderTicks = 0;
  ShowOffers();
  StandGarrison(_simulation);
  ++m_revision;
  return true;
}

void OrderDirector::StandGarrison(Simulation& _simulation)
{
  const Arena::SiteDesc& site = m_sites[m_board.active.site];
  const GarrisonDesc garrison = GarrisonOf(m_board.active.strength);
  const std::size_t rifleGroups = (garrison.riflemen + GROUP_RIFLEMEN - 1) / GROUP_RIFLEMEN;
  const std::size_t groups = rifleGroups + (garrison.runners > 0 ? 1U : 0U);
  m_groupAwake.assign(groups, false);
  m_riflemenOut = garrison.riflemen;
  m_runnersOut = garrison.runners;
  m_standing = garrison.riflemen + garrison.runners;

  // The groups stand around the middle of the pad, evenly, the first of them anywhere.
  const float firstBearingRadians = m_random.Unit() * XM_2PI;
  const auto stand = [&](Guard& _guard, std::size_t _group, std::size_t _place, std::size_t _groupSize, float _strength)
  {
    const float bearingRadians = firstBearingRadians + XM_2PI * static_cast<float>(_group) / static_cast<float>(groups);
    const XMVECTOR outward = FacingOf(bearingRadians);
    const float alongRow = (static_cast<float>(_place) - static_cast<float>(_groupSize - 1) * 0.5f) * m_tuning.spacingMeters;
    const XMVECTOR post =
      XMVectorAdd(XMVectorAdd(XMVectorSet(site.xMeters, 0.0f, site.zMeters, 0.0f), XMVectorScale(outward, m_tuning.ringMeters)),
                  XMVectorScale(AcrossOf(outward), alongRow));
    _guard.group = _group;
    _guard.postXMeters = XMVectorGetX(post);
    _guard.postZMeters = XMVectorGetZ(post);
    _simulation.Place(_guard.id, _guard.postXMeters, _guard.postZMeters);
    _simulation.Restore(_guard.id, _strength);
    // It looks out from the site, and does nothing else until it is woken.
    SoldierCommand idle;
    idle.move.yawRadians = bearingRadians;
    _simulation.Command(_guard.id, idle);
    const Soldier* body = _simulation.Find(_guard.id);
    _guard.pointsLastTick = body != nullptr ? PointsOf(*body) : 0.0f;
  };

  for (std::size_t index = 0; index < m_riflemenOut; ++index)
  {
    if (index == m_riflemen.size())
    {
      m_riflemen.push_back({.id = _simulation.Spawn(site.xMeters, site.zMeters, 0.0f)});
      m_minds.emplace_back(m_tuning.soldier);
      // Every other rifleman goes around cover the other way.
      m_minds.back().SetFlank(m_minds.size() % 2 == 0 ? -1.0f : 1.0f);
    }
    m_minds[index].Reset();
    const std::size_t group = index / GROUP_RIFLEMEN;
    const std::size_t groupSize = std::min(GROUP_RIFLEMEN, m_riflemenOut - group * GROUP_RIFLEMEN);
    stand(m_riflemen[index], group, index % GROUP_RIFLEMEN, groupSize, m_tuning.soldier.strength);
  }
  for (std::size_t index = 0; index < m_runnersOut; ++index)
  {
    if (index == m_runners.size())
    {
      m_runners.push_back({.id = _simulation.Spawn(site.xMeters, site.zMeters, 0.0f, BodyKind::Runner)});
      m_runnerMinds.emplace_back(m_tuning.runner);
    }
    m_runnerMinds[index].Reset();
    stand(m_runners[index], rifleGroups, index, m_runnersOut, m_tuning.runner.strength);
  }
}

void OrderDirector::End(OrderEnding _ending, Simulation& _simulation)
{
  // Whoever of the garrison still stands is taken out of the fight where it was posted, so that nobody
  // follows the player into the next order. The bodies are stood up again for the next garrison.
  const auto dismiss = [&_simulation](const std::vector<Guard>& _guards)
  {
    for (const Guard& guard : _guards)
    {
      const Soldier* body = _simulation.Find(guard.id);
      if (body != nullptr && IsAlive(body->vitals))
      {
        _simulation.Place(guard.id, guard.postXMeters, guard.postZMeters);
        _simulation.Restore(guard.id, 0.0f);
      }
      _simulation.Command(guard.id, {});
    }
  };
  dismiss(m_riflemen);
  dismiss(m_runners);
  m_riflemenOut = 0;
  m_runnersOut = 0;
  m_groupAwake.clear();
  m_standing = 0;

  // The order pays at the hub, and only when it is brought home (Design/04-first-outing.md, section 6).
  m_board.lastPay = _ending == OrderEnding::Completed ? m_board.active.reward : std::uint16_t{0};
  m_board.money += std::min<std::uint32_t>(m_board.lastPay, MOST_MONEY - m_board.money);
  m_board.stage = OrderStage::None;
  m_board.active = {};
  m_board.lastEnding = _ending;
  std::uint16_t& count = _ending == OrderEnding::Completed ? m_board.completed : m_board.failed;
  count = static_cast<std::uint16_t>(std::min<std::uint32_t>(count + 1U, MOST_COUNTED));
  ++m_revision;
}

void OrderDirector::StepPlayer(Simulation& _simulation)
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
    // Dying fails the order (Design/04-first-outing.md, section 6).
    if (m_board.stage != OrderStage::None)
    {
      End(OrderEnding::Failed, _simulation);
    }
  }
  if (++m_playerDownTicks > m_tuning.playerRespawnTicks)
  {
    // The player reappears at the hub, whole.
    _simulation.Place(m_player, m_start.xMeters, m_start.zMeters);
    _simulation.Restore(m_player);
    m_playerDownTicks = 0;
  }
}

void OrderDirector::WakeGroups(const Simulation& _simulation, const Soldier* _player)
{
  const bool playerIsThere = _player != nullptr && IsAlive(_player->vitals);
  const XMVECTOR playerFeet = playerIsThere ? XMLoadFloat3(&_player->motion.feet) : XMVectorZero();
  bool anyAwake = false;
  const auto look = [&](std::vector<Guard>& _guards, std::size_t _out)
  {
    for (std::size_t index = 0; index < _out; ++index)
    {
      Guard& guard = _guards[index];
      const Soldier* body = _simulation.Find(guard.id);
      if (body == nullptr)
      {
        continue;
      }
      const float points = PointsOf(*body);
      const bool wasHit = points < guard.pointsLastTick;
      guard.pointsLastTick = points;
      const bool seesPlayer =
        playerIsThere && IsAlive(body->vitals) && FlatMeters(playerFeet, body->motion.feet.x, body->motion.feet.z) <= m_tuning.wakeMeters;
      if (wasHit || seesPlayer)
      {
        m_groupAwake[guard.group] = true;
      }
      anyAwake = anyAwake || m_groupAwake[guard.group];
    }
  };
  look(m_riflemen, m_riflemenOut);
  look(m_runners, m_runnersOut);
  // The pack is let loose as soon as anyone at the site fights: the riflemen pin and the runners flush out.
  if (anyAwake && m_runnersOut > 0)
  {
    m_groupAwake[m_runners.front().group] = true;
  }
}

void OrderDirector::LeadWays(const Simulation& _simulation, const Soldier& _player)
{
  if (!m_ways.has_value())
  {
    m_ways.emplace(_simulation.World());
    m_ticksUntilWays = 0;
  }
  if (m_ticksUntilWays == 0)
  {
    m_ways->LeadTo(XMLoadFloat3(&_player.motion.feet));
    m_ticksUntilWays = WAYS_EVERY_TICKS;
  }
  --m_ticksUntilWays;
}

void OrderDirector::Step(Simulation& _simulation)
{
  StepPlayer(_simulation);
  if (m_board.stage == OrderStage::None)
  {
    return;
  }
  if (++m_orderTicks > m_tuning.limitTicks)
  {
    End(OrderEnding::Failed, _simulation);
    return;
  }

  const Soldier* player = _simulation.Find(m_player);
  const bool playerIsThere = player != nullptr && IsAlive(player->vitals);
  if (m_board.stage == OrderStage::Homeward)
  {
    // The order is done when the player walks back into the hub, and is made whole there.
    if (playerIsThere && FlatMeters(XMLoadFloat3(&player->motion.feet), m_hub.xMeters, m_hub.zMeters) <= HUB_RADIUS_METERS)
    {
      End(OrderEnding::Completed, _simulation);
      _simulation.Restore(m_player);
    }
    return;
  }

  WakeGroups(_simulation, player);

  m_standing = 0;
  bool riflemanAwake = false;
  for (std::size_t index = 0; index < m_riflemenOut; ++index)
  {
    const Soldier* body = _simulation.Find(m_riflemen[index].id);
    const bool stands = body != nullptr && IsAlive(body->vitals);
    m_standing += stands ? 1U : 0U;
    riflemanAwake = riflemanAwake || (stands && m_groupAwake[m_riflemen[index].group]);
  }
  for (std::size_t index = 0; index < m_runnersOut; ++index)
  {
    const Soldier* body = _simulation.Find(m_runners[index].id);
    m_standing += body != nullptr && IsAlive(body->vitals) ? 1U : 0U;
  }
  if (m_standing == 0)
  {
    m_board.stage = OrderStage::Homeward;
    ++m_revision;
    return;
  }

  if (riflemanAwake && playerIsThere)
  {
    LeadWays(_simulation, *player);
  }
  const WayField* ways = m_ways.has_value() ? &*m_ways : nullptr;
  for (std::size_t index = 0; index < m_riflemenOut; ++index)
  {
    const Soldier* body = _simulation.Find(m_riflemen[index].id);
    if (body != nullptr && IsAlive(body->vitals) && m_groupAwake[m_riflemen[index].group])
    {
      _simulation.Command(body->id, m_minds[index].Think(_simulation.World(), *body, player, m_random, ways));
    }
  }
  for (std::size_t index = 0; index < m_runnersOut; ++index)
  {
    const Soldier* body = _simulation.Find(m_runners[index].id);
    if (body != nullptr && IsAlive(body->vitals) && m_groupAwake[m_runners[index].group])
    {
      _simulation.Command(body->id, m_runnerMinds[index].Think(*body, player, m_random));
    }
  }
}

} // namespace Game
