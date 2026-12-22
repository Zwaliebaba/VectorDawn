#include "pch.h"

#include "WaveDirector.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

using namespace DirectX;
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameLogicTests
{

namespace
{

Game::Arena LevelArena()
{
  return {Game::Heightfield::Flat({.cellsX = 100, .cellsZ = 100, .spacingMeters = 2.0f}, 0.0f), {}};
}

float ApartMeters(const Game::Soldier& _a, const Game::Soldier& _b)
{
  return std::hypot(_a.motion.feet.x - _b.motion.feet.x, _a.motion.feet.z - _b.motion.feet.z);
}

// Soldiers that walk and shoot and hit nothing, for the tests that are about the waves and not the fight,
// in the plainest waves there are: three seconds apart and one soldier more each time.
Game::WaveTuning WildShots()
{
  Game::WaveTuning tuning;
  tuning.soldier.aimErrorRadians = 1.5f;
  tuning.ticksBetweenWaves = 90;
  tuning.wavesOfEachSize = 1;
  tuning.mixesRunners = false;
  return tuning;
}

// Soldiers that kill a player who does nothing, for the tests that are about the player falling.
Game::WaveTuning HardSoldiers()
{
  Game::WaveTuning tuning;
  tuning.soldier = Game::SoldierTuningFor(4);
  tuning.mixesRunners = false;
  return tuning;
}

// A fight with a player the test plays: one that stands where it is and never misses, or does nothing.
struct Fight
{
  explicit Fight(const Game::WaveTuning& _tuning, Game::Arena _arena = LevelArena(), float _xMeters = 100.0f, float _zMeters = 100.0f)
    : simulation(std::move(_arena)),
      player(simulation.Spawn(_xMeters, _zMeters, 0.0f)),
      director(player, _tuning)
  {
  }

  void Step(bool _playerShoots)
  {
    Game::SoldierCommand command;
    const Game::Soldier* mark = _playerShoots ? Nearest() : nullptr;
    if (mark != nullptr)
    {
      XMFLOAT3 line;
      XMStoreFloat3(&line, XMVectorSubtract(XMLoadFloat3(&mark->motion.feet), XMLoadFloat3(&Player().motion.feet)));
      command.weapon = mark->vitals.shieldPoints > 0.0f ? Game::WeaponKind::PulseRifle : Game::WeaponKind::Autorifle;
      command.move.yawRadians = std::atan2(line.x, line.z);
      // From the chest to the middle of a soldier, or of a runner, which is lower.
      const float dropMeters = mark->kind == Game::BodyKind::Runner ? 0.95f : 0.4f;
      command.move.pitchRadians = std::atan2(line.y - dropMeters, std::hypot(line.x, line.z));
      command.move.buttons = Game::Button::FIRE;
    }
    simulation.Command(player, command);
    director.Step(simulation);
    simulation.Step();
  }

  // Step until the wave counter moves on, and say whether it did.
  bool StepToNextWave(bool _playerShoots, int _mostTicks)
  {
    const std::uint32_t wave = director.Wave();
    for (int tick = 0; tick < _mostTicks && director.Wave() == wave; ++tick)
    {
      Step(_playerShoots);
    }
    return director.Wave() == wave + 1;
  }

  [[nodiscard]] const Game::Soldier& Player() const
  {
    return *simulation.Find(player);
  }

  [[nodiscard]] const Game::Soldier* Nearest() const
  {
    const Game::Soldier* nearest = nullptr;
    for (const std::vector<Game::SoldierId>* ids : {&director.Soldiers(), &director.Runners()})
    {
      for (const Game::SoldierId id : *ids)
      {
        const Game::Soldier* soldier = simulation.Find(id);
        if (Game::IsAlive(soldier->vitals) && (nearest == nullptr || ApartMeters(*soldier, Player()) < ApartMeters(*nearest, Player())))
        {
          nearest = soldier;
        }
      }
    }
    return nearest;
  }

  [[nodiscard]] int Alive() const
  {
    int alive = 0;
    for (const Game::SoldierId id : director.Soldiers())
    {
      alive += Game::IsAlive(simulation.Find(id)->vitals) ? 1 : 0;
    }
    return alive;
  }

  [[nodiscard]] int RunnersAlive() const
  {
    int alive = 0;
    for (const Game::SoldierId id : director.Runners())
    {
      alive += Game::IsAlive(simulation.Find(id)->vitals) ? 1 : 0;
    }
    return alive;
  }

  Game::Simulation simulation;
  Game::SoldierId player;
  Game::WaveDirector director;
};

} // namespace

TEST_CLASS(WaveDirectorTests)
{
public:
  TEST_METHOD(WavesStartSmallAndGrowToTheMost)
  {
    const Game::WaveDirector byDefault(1);
    Assert::AreEqual(0U, byDefault.SoldiersIn(0));
    // Two waves of each size: 1, 1, 2, 2 and so on up to five.
    Assert::AreEqual(1U, byDefault.SoldiersIn(1));
    Assert::AreEqual(1U, byDefault.SoldiersIn(2));
    Assert::AreEqual(2U, byDefault.SoldiersIn(3));
    Assert::AreEqual(2U, byDefault.SoldiersIn(4));
    Assert::AreEqual(5U, byDefault.SoldiersIn(9));
    Assert::AreEqual(5U, byDefault.SoldiersIn(11));
    Assert::AreEqual(5U, byDefault.SoldiersIn(0xFFFFFFFFU));

    Game::WaveTuning tuning;
    tuning.firstWaveSoldiers = 2;
    tuning.soldiersAddedPerWave = 2;
    tuning.wavesOfEachSize = 1;
    tuning.mostSoldiers = 5;
    const Game::WaveDirector inPairs(1, tuning);
    Assert::AreEqual(2U, inPairs.SoldiersIn(1));
    Assert::AreEqual(4U, inPairs.SoldiersIn(2));
    Assert::AreEqual(5U, inPairs.SoldiersIn(3));
  }

  TEST_METHOD(TheFirstWaveArrivesAfterTheQuietAtADistanceFacingThePlayer)
  {
    Fight fight(WildShots());
    for (int tick = 0; tick < 90; ++tick)
    {
      fight.Step(false);
      Assert::AreEqual(0U, fight.director.Wave());
      Assert::AreEqual(1, static_cast<int>(fight.simulation.Soldiers().size()));
    }
    // The wave is sent and its soldier thinks in the same tick, and has not taken a step when this looks.
    fight.director.Step(fight.simulation);
    Assert::AreEqual(1U, fight.director.Wave());
    Assert::AreEqual(1U, fight.director.Standing());
    Assert::AreEqual(2, static_cast<int>(fight.simulation.Soldiers().size()));
    const Game::Soldier& soldier = *fight.simulation.Find(fight.director.Soldiers().front());
    Assert::AreEqual(45.0f, ApartMeters(soldier, fight.Player()), 0.01f);
    Assert::IsTrue(soldier.motion.grounded);
    // It walks toward the player from the first step, so it was facing it.
    fight.simulation.Step();
    fight.Step(false);
    Assert::IsTrue(ApartMeters(*fight.simulation.Find(soldier.id), fight.Player()) < 45.0f);
  }

  TEST_METHOD(TheNextWaveWaitsForTheLastSoldierAndTheFallenReappearInPlace)
  {
    Fight fight(WildShots());
    Assert::IsTrue(fight.StepToNextWave(false, 100));
    const Game::SoldierId first = fight.director.Soldiers().front();

    // The player shoots the one soldier of the first wave.
    int ticks = 0;
    for (; ticks < 900 && fight.Alive() > 0; ++ticks)
    {
      fight.Step(true);
    }
    Assert::AreEqual(0, fight.Alive());
    const XMFLOAT3 fellAt = fight.simulation.Find(first)->motion.feet;

    // Three seconds of quiet, counted from the first tick the director sees nobody standing.
    for (int tick = 0; tick < 90; ++tick)
    {
      fight.Step(false);
      Assert::AreEqual(1U, fight.director.Wave());
      Assert::AreEqual(0U, fight.director.Standing());
      Assert::AreEqual(0, fight.Alive());
    }
    fight.director.Step(fight.simulation);
    Assert::AreEqual(2U, fight.director.Wave());
    Assert::AreEqual(2U, fight.director.Standing());
    Assert::AreEqual(2, fight.Alive());
    Assert::AreEqual(2, static_cast<int>(fight.director.Soldiers().size()));

    // The one that fell is back where it fell, at full strength, and the new one arrives at a distance.
    const Game::Soldier& back = *fight.simulation.Find(first);
    Assert::IsTrue(back.motion.feet.x == fellAt.x && back.motion.feet.z == fellAt.z);
    const float strength = Game::SoldierAiTuning{}.strength;
    Assert::AreEqual(Game::LIGHT_SHIELD_POINTS * strength, back.vitals.shieldPoints, 1.0e-4f);
    Assert::AreEqual(Game::LIGHT_PLATING_POINTS * strength, back.vitals.platingPoints, 1.0e-4f);
    const Game::Soldier& fresh = *fight.simulation.Find(fight.director.Soldiers().back());
    Assert::AreEqual(45.0f, ApartMeters(fresh, fight.Player()), 0.01f);
  }

  TEST_METHOD(APlayerStillStandingIsMadeWholeWhenAWaveHasFallen)
  {
    for (const bool mends : {true, false})
    {
      // A soldier that hits what it shoots at, so that the player is hurt by the time it has won.
      Game::WaveTuning tuning;
      tuning.ticksBetweenWaves = 90;
      tuning.soldier = Game::SoldierTuningFor(4);
      tuning.soldier.aimErrorRadians = 0.0f;
      tuning.mendsPlayerBetweenWaves = mends;
      tuning.mixesRunners = false;
      Fight fight(tuning);
      Assert::IsTrue(fight.StepToNextWave(false, 100));
      // The player lets its shield be shot half away before it answers.
      for (int ticks = 0; ticks < 900 && fight.Player().vitals.shieldPoints > 0.5f * Game::LIGHT_SHIELD_POINTS; ++ticks)
      {
        fight.Step(false);
      }
      for (int ticks = 0; ticks < 900 && fight.Alive() > 0; ++ticks)
      {
        fight.Step(true);
      }
      Assert::AreEqual(0, fight.Alive());
      Assert::IsTrue(Game::IsAlive(fight.Player().vitals));
      const float platingLeft = fight.Player().vitals.platingPoints;
      Assert::IsTrue(platingLeft < Game::LIGHT_PLATING_POINTS);

      fight.Step(false);
      Assert::AreEqual(mends ? Game::LIGHT_PLATING_POINTS : platingLeft, fight.Player().vitals.platingPoints, 1.0e-4f);
      if (mends)
      {
        Assert::AreEqual(Game::LIGHT_SHIELD_POINTS, fight.Player().vitals.shieldPoints, 1.0e-4f);
      }
      Assert::AreEqual(0U, fight.director.PlayerDeaths());
    }
  }

  TEST_METHOD(TheWavesDoNotEndAndNeverHoldMoreThanTheMost)
  {
    Game::WaveTuning tuning = WildShots();
    tuning.mostSoldiers = 3;
    tuning.ticksBetweenWaves = 10;
    Fight fight(tuning);
    for (std::uint32_t wave = 1; wave <= 6; ++wave)
    {
      Assert::IsTrue(fight.StepToNextWave(true, 9000));
      Assert::AreEqual(wave, fight.director.Wave());
      Assert::AreEqual(wave < 3U ? static_cast<int>(wave) : 3, fight.Alive());
    }
    Assert::AreEqual(3, static_cast<int>(fight.director.Soldiers().size()));
    Assert::AreEqual(4, static_cast<int>(fight.simulation.Soldiers().size()));
  }

  TEST_METHOD(ThePlayerReappearsInPlaceAndTheWaveGoesOn)
  {
    // A hard soldier against a player that does nothing: it dies, and is back three seconds later.
    Fight fight(HardSoldiers());
    int ticks = 0;
    for (; ticks < 1800 && Game::IsAlive(fight.Player().vitals); ++ticks)
    {
      fight.Step(false);
    }
    Assert::IsFalse(Game::IsAlive(fight.Player().vitals));
    const XMFLOAT3 fellAt = fight.Player().motion.feet;

    for (int tick = 0; tick < 90; ++tick)
    {
      fight.Step(false);
      Assert::IsFalse(Game::IsAlive(fight.Player().vitals));
      Assert::AreEqual(1U, fight.director.PlayerDeaths());
      Assert::IsTrue(fight.director.Soldiers().empty() == false && fight.Alive() == 1);
    }
    fight.director.Step(fight.simulation);
    Assert::IsTrue(Game::IsAlive(fight.Player().vitals));
    Assert::AreEqual(Game::LIGHT_SHIELD_POINTS, fight.Player().vitals.shieldPoints, 1.0e-4f);
    Assert::AreEqual(Game::LIGHT_PLATING_POINTS, fight.Player().vitals.platingPoints, 1.0e-4f);
    Assert::IsTrue(fight.Player().motion.feet.x == fellAt.x && fight.Player().motion.feet.z == fellAt.z);
    Assert::AreEqual(1U, fight.director.Wave());
    Assert::AreEqual(1U, fight.director.PlayerDeaths());

    // It is killed again, and that is counted once more.
    for (ticks = 0; ticks < 1800 && fight.director.PlayerDeaths() == 1; ++ticks)
    {
      fight.Step(false);
    }
    Assert::AreEqual(2U, fight.director.PlayerDeaths());
  }

  TEST_METHOD(SoldiersHoldTheirFireWhileThePlayerIsDown)
  {
    Fight fight(HardSoldiers());
    for (int ticks = 0; ticks < 1800 && Game::IsAlive(fight.Player().vitals); ++ticks)
    {
      fight.Step(false);
    }
    // Bolts already in the air land in the first moments; after that nothing is fired until the player is back.
    for (int tick = 0; tick < 10; ++tick)
    {
      fight.Step(false);
    }
    for (int tick = 0; tick < 70; ++tick)
    {
      fight.Step(false);
      Assert::IsTrue(fight.simulation.Events().empty());
    }
  }

  TEST_METHOD(TheSameSeedGivesTheSameFightOnTheRealGround)
  {
    // Two minutes on the MVP's chunk, hills and cover and all, against the default soldiers.
    Fight first(Game::WaveTuning{}, Game::MakeMvpArena(), 0.0f, 0.0f);
    Fight second(Game::WaveTuning{}, Game::MakeMvpArena(), 0.0f, 0.0f);
    for (int tick = 0; tick < 3600; ++tick)
    {
      first.Step(true);
      second.Step(true);
    }
    Assert::IsTrue(first.director.Wave() >= 2);
    Assert::AreEqual(first.director.Wave(), second.director.Wave());
    Assert::AreEqual(first.director.PlayerDeaths(), second.director.PlayerDeaths());
    Assert::AreEqual(static_cast<int>(first.simulation.Soldiers().size()), static_cast<int>(second.simulation.Soldiers().size()));
    for (std::size_t index = 0; index < first.simulation.Soldiers().size(); ++index)
    {
      const Game::Soldier& one = first.simulation.Soldiers()[index];
      const Game::Soldier& other = second.simulation.Soldiers()[index];
      Assert::IsTrue(one.motion.feet.x == other.motion.feet.x && one.motion.feet.z == other.motion.feet.z);
      Assert::IsTrue(one.vitals.platingPoints == other.vitals.platingPoints);
    }

    // A different seed is a different fight.
    Game::WaveTuning reseeded;
    reseeded.seed = 99;
    Fight third(reseeded, Game::MakeMvpArena(), 0.0f, 0.0f);
    third.StepToNextWave(false, 200);
    first = Fight(Game::WaveTuning{}, Game::MakeMvpArena(), 0.0f, 0.0f);
    first.StepToNextWave(false, 200);
    const Game::Soldier& here = *first.simulation.Find(first.director.Soldiers().front());
    const Game::Soldier& there = *third.simulation.Find(third.director.Soldiers().front());
    Assert::IsTrue(here.motion.feet.x != there.motion.feet.x || here.motion.feet.z != there.motion.feet.z);
  }

  TEST_METHOD(APackGrowsWithTheWavesOneWaveOutOfStepWithTheSoldiers)
  {
    const Game::WaveDirector byDefault(1);
    Assert::AreEqual(0U, byDefault.RunnersIn(0));
    const std::uint32_t packs[] = {1, 2, 2, 3, 3, 4, 4, 5, 5, 5};
    for (std::uint32_t wave = 1; wave <= 10; ++wave)
    {
      Assert::AreEqual(packs[wave - 1], byDefault.RunnersIn(wave));
      if (wave > 1 && wave < 9)
      {
        // Every wave is one body more than the last.
        Assert::AreEqual(byDefault.SoldiersIn(wave - 1) + byDefault.RunnersIn(wave - 1) + 1,
                         byDefault.SoldiersIn(wave) + byDefault.RunnersIn(wave));
      }
    }
    Assert::AreEqual(5U, byDefault.RunnersIn(0xFFFFFFFFU));

    Game::WaveTuning alone;
    alone.mixesRunners = false;
    const Game::WaveDirector soldiersAlone(1, alone);
    Assert::AreEqual(0U, soldiersAlone.RunnersIn(4));
  }

  TEST_METHOD(APackArrivesTogetherAtADistanceInEveryWave)
  {
    // Runners that never get to strike, so that the test is about where they arrive.
    Game::WaveTuning tuning = WildShots();
    tuning.wavesOfEachSize = 2;
    tuning.mixesRunners = true;
    tuning.runner.runMetersPerSecond = 0.0f;
    tuning.runner.strength = 0.5f;
    Fight fight(tuning);
    Assert::IsTrue(fight.StepToNextWave(false, 200));
    Assert::AreEqual(1, fight.RunnersAlive());
    Assert::AreEqual(2U, fight.director.Standing());
    const Game::Soldier& first = *fight.simulation.Find(fight.director.Runners().front());
    Assert::IsTrue(first.kind == Game::BodyKind::Runner);
    Assert::AreEqual(45.0f, ApartMeters(first, fight.Player()), 0.01f);
    // Plating and no shield, at the strength of its tuning.
    Assert::AreEqual(0.0f, first.vitals.shieldPoints, 0.0f);
    Assert::AreEqual(Game::RUNNER_PLATING_POINTS * 0.5f, first.vitals.platingPoints, 1.0e-4f);

    // The wave is over when the soldier and the runner have both fallen, and not before.
    for (int ticks = 0; ticks < 3000 && fight.RunnersAlive() + fight.Alive() > 1; ++ticks)
    {
      fight.Step(true);
    }
    fight.Step(false);
    Assert::AreEqual(1U, fight.director.Standing());
    Assert::AreEqual(1U, fight.director.Wave());
    Assert::IsTrue(fight.StepToNextWave(true, 3000));

    // The second wave has a pack of two: the one that fell is not where it fell, and they are side by side.
    Assert::AreEqual(2, fight.RunnersAlive());
    Assert::AreEqual(3U, fight.director.Standing());
    const Game::Soldier& one = *fight.simulation.Find(fight.director.Runners()[0]);
    const Game::Soldier& other = *fight.simulation.Find(fight.director.Runners()[1]);
    Assert::AreEqual(tuning.packSpacingMeters, ApartMeters(one, other), 0.01f);
    Assert::IsTrue(ApartMeters(one, fight.Player()) > 44.9f && ApartMeters(one, fight.Player()) < 45.1f);
    Assert::IsTrue(ApartMeters(other, fight.Player()) > 44.9f && ApartMeters(other, fight.Player()) < 45.1f);
  }

  TEST_METHOD(RunnersCanBeSwitchedOffAndOnBetweenWaves)
  {
    Game::WaveTuning tuning = WildShots();
    tuning.mixesRunners = true;
    tuning.runner.runMetersPerSecond = 0.0f;
    Fight fight(tuning);
    Assert::IsTrue(fight.StepToNextWave(false, 200));
    Assert::AreEqual(2, fight.RunnersAlive());

    // Switched off in the middle of a wave: the pack that is here stays until it has fallen.
    fight.director.SetMixesRunners(false);
    fight.Step(false);
    Assert::AreEqual(2, fight.RunnersAlive());
    Assert::AreEqual(3U, fight.director.Standing());
    Assert::IsTrue(fight.StepToNextWave(true, 3000));
    Assert::AreEqual(0, fight.RunnersAlive());
    Assert::AreEqual(2, fight.Alive());
    Assert::AreEqual(2U, fight.director.Standing());

    fight.director.SetMixesRunners(true);
    Assert::IsTrue(fight.StepToNextWave(true, 3000));
    Assert::AreEqual(4, fight.RunnersAlive());
    Assert::AreEqual(3, fight.Alive());
  }

  TEST_METHOD(RunnersOfAWaveReachThePlayerAndTheirTuningCanBeChanged)
  {
    Game::WaveTuning tuning = WildShots();
    tuning.mixesRunners = true;
    tuning.runner = Game::RunnerTuningFor(4);
    Fight fight(tuning);
    Assert::IsTrue(fight.StepToNextWave(false, 200));
    for (int ticks = 0; ticks < 240; ++ticks)
    {
      fight.Step(false);
    }
    // Forty-five meters in under six seconds, and blows since.
    Assert::IsTrue(fight.Player().vitals.shieldPoints < Game::LIGHT_SHIELD_POINTS);
    const Game::Soldier& runner = *fight.simulation.Find(fight.director.Runners().front());
    Assert::IsTrue(ApartMeters(runner, fight.Player()) < 2.0f);

    // A runner told to stand still does, from the next tick.
    Game::RunnerAiTuning still = tuning.runner;
    still.runMetersPerSecond = 0.0f;
    fight.director.SetRunnerTuning(still);
    Game::SoldierCommand away;
    away.move.forward = 1.0f;
    for (int ticks = 0; ticks < 60; ++ticks)
    {
      fight.simulation.Command(fight.player, away);
      fight.director.Step(fight.simulation);
      fight.simulation.Step();
    }
    Assert::IsTrue(ApartMeters(runner, fight.Player()) > 8.0f);
  }

  TEST_METHOD(APackCrowdsThePlayerWithoutStandingInEachOther)
  {
    // Five runners at once on a player that stands still, with the longest rest between blows there is.
    Game::WaveTuning tuning = WildShots();
    tuning.mixesRunners = true;
    tuning.firstWaveRunners = 5;
    tuning.runner = Game::RunnerTuningFor(4);
    tuning.runner.restTicks = 255;
    Fight fight(tuning);
    Assert::IsTrue(fight.StepToNextWave(false, 200));
    Assert::AreEqual(5, fight.RunnersAlive());
    for (int ticks = 0; ticks < 240; ++ticks)
    {
      fight.Step(false);
    }

    float nearestPairMeters = 1.0e9f;
    float furthestFromPlayerMeters = 0.0f;
    for (int ticks = 0; ticks < 300; ++ticks)
    {
      fight.Step(false);
      const std::vector<Game::SoldierId>& runners = fight.director.Runners();
      for (std::size_t first = 0; first < runners.size(); ++first)
      {
        const Game::Soldier& one = *fight.simulation.Find(runners[first]);
        furthestFromPlayerMeters = std::max(furthestFromPlayerMeters, ApartMeters(one, fight.Player()));
        // Nobody stands in the player either.
        Assert::IsTrue(ApartMeters(one, fight.Player()) > Game::CHARACTER_RADIUS_METERS + Game::RUNNER_HALF_WIDTH_METERS - 0.05f);
        for (std::size_t second = first + 1; second < runners.size(); ++second)
        {
          nearestPairMeters = std::min(nearestPairMeters, ApartMeters(one, *fight.simulation.Find(runners[second])));
        }
      }
    }
    Assert::AreEqual(5, fight.RunnersAlive());
    // Each runner is 1.2 meters wide. Pressed together they give a little, and no more than a hand's width.
    Assert::IsTrue(nearestPairMeters > 2.0f * Game::RUNNER_HALF_WIDTH_METERS - 0.1f);
    // And all five are within reach of a blow, around the player and not in a queue behind one another.
    Assert::IsTrue(furthestFromPlayerMeters < tuning.runner.strikeFromMeters);
    Assert::IsTrue(fight.Player().vitals.shieldPoints < Game::LIGHT_SHIELD_POINTS);
  }

  TEST_METHOD(SoldiersStandUpWithTheStrengthOfTheirTuning)
  {
    // The MVP's soldiers are built weaker than the player (ADR-014), and the player is not.
    Game::WaveTuning tuning = WildShots();
    tuning.soldier.strength = 0.5f;
    Fight fight(tuning);
    Assert::IsTrue(fight.StepToNextWave(false, 200));
    const Game::Soldier* soldier = fight.Nearest();
    Assert::IsTrue(soldier != nullptr);
    Assert::AreEqual(Game::LIGHT_SHIELD_POINTS * 0.5f, soldier->vitals.shieldPoints, 1.0e-4f);
    Assert::AreEqual(Game::LIGHT_PLATING_POINTS * 0.5f, soldier->vitals.platingPoints, 1.0e-4f);
    Assert::AreEqual(Game::LIGHT_SHIELD_POINTS, fight.Player().vitals.shieldPoints, 1.0e-4f);

    // Other numbers count from the next wave: the soldier that fell stands up with them, and so does the new one.
    Game::SoldierAiTuning tougher = tuning.soldier;
    tougher.strength = 1.0f;
    fight.director.SetSoldierTuning(tougher);
    Assert::AreEqual(Game::LIGHT_PLATING_POINTS * 0.5f, fight.Nearest()->vitals.platingPoints, 1.0e-4f);
    Assert::IsTrue(fight.StepToNextWave(true, 3000));
    Assert::AreEqual(2, fight.Alive());
    for (const Game::SoldierId id : fight.director.Soldiers())
    {
      Assert::AreEqual(Game::LIGHT_PLATING_POINTS, fight.simulation.Find(id)->vitals.platingPoints, 1.0e-4f);
    }
  }
};

} // namespace GameLogicTests
