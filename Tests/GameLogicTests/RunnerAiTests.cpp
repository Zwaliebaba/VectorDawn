#include "pch.h"

#include "RunnerAi.h"

#include <algorithm>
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

Game::Arena LevelArena(std::vector<Game::Box> _cover = {})
{
  return {Game::Heightfield::Flat({.cellsX = 100, .cellsZ = 100, .spacingMeters = 2.0f}, 0.0f), std::move(_cover)};
}

// A player the test plays at (100, 100), and runners that start north of it and come for it.
struct Chase
{
  explicit Chase(const Game::RunnerAiTuning& _tuning, std::size_t _runners = 1, float _startMeters = 40.0f,
                 Game::Arena _arena = LevelArena())
    : simulation(std::move(_arena)),
      player(simulation.Spawn(100.0f, 100.0f, 0.0f)),
      random(7)
  {
    for (std::size_t index = 0; index < _runners; ++index)
    {
      runners.push_back(simulation.Spawn(100.0f, 100.0f + _startMeters, XM_PI, Game::BodyKind::Runner));
      minds.emplace_back(_tuning);
    }
  }

  void Step(const Game::MoveInput& _playerMove = {})
  {
    simulation.Command(player, {.move = _playerMove});
    const Game::Soldier* target = simulation.Find(player);
    for (std::size_t index = 0; index < runners.size(); ++index)
    {
      simulation.Command(runners[index], minds[index].Think(*simulation.Find(runners[index]), target, random));
    }
    simulation.Step();
    ++tick;
    for (const Game::CombatEvent& event : simulation.Events())
    {
      blows += event.kind == Game::CombatEventKind::Fired && event.weapon == Game::WeaponKind::Strike ? 1 : 0;
      if (event.kind == Game::CombatEventKind::Hit && event.target == player)
      {
        ++blowsLanded;
        firstLandedTick = firstLandedTick == 0 ? tick : firstLandedTick;
      }
    }
  }

  [[nodiscard]] const Game::Soldier& Player() const
  {
    return *simulation.Find(player);
  }
  [[nodiscard]] const Game::Soldier& Runner(std::size_t _index = 0) const
  {
    return *simulation.Find(runners[_index]);
  }
  [[nodiscard]] float ApartMeters(std::size_t _index = 0) const
  {
    return std::hypot(Runner(_index).motion.feet.x - Player().motion.feet.x, Runner(_index).motion.feet.z - Player().motion.feet.z);
  }

  Game::Simulation simulation;
  Game::SoldierId player;
  Game::Random random;
  std::vector<Game::SoldierId> runners;
  std::vector<Game::RunnerAi> minds;
  int tick = 0;
  int blows = 0;
  int blowsLanded = 0;
  int firstLandedTick = 0;
};

// The runner of the design, coming straight.
Game::RunnerAiTuning DesignRunner()
{
  Game::RunnerAiTuning tuning = Game::RunnerTuningFor(4);
  tuning.spreadMeters = 0.0f;
  return tuning;
}

} // namespace

TEST_CLASS(RunnerAiTests)
{
public:
  TEST_METHOD(EveryDifficultyIsARunnerAndTheFourthIsTheDesigns)
  {
    Assert::IsTrue(Game::RunnerTuningFor(Game::DEFAULT_DIFFICULTY) == Game::RunnerAiTuning{});
    Assert::IsTrue(Game::RunnerTuningFor(0) == Game::RunnerTuningFor(Game::EASIEST_DIFFICULTY));
    Assert::IsTrue(Game::RunnerTuningFor(9) == Game::RunnerTuningFor(Game::HARDEST_DIFFICULTY));
    for (std::uint8_t difficulty = Game::EASIEST_DIFFICULTY; difficulty <= Game::HARDEST_DIFFICULTY; ++difficulty)
    {
      const Game::RunnerAiTuning tuning = Game::RunnerTuningFor(difficulty);
      // Running away must not work at any difficulty, and a blow must be ready when it has been wound up.
      Assert::IsTrue(tuning.runMetersPerSecond > Game::LIGHT_SPRINT_METERS_PER_SECOND);
      Assert::IsTrue(tuning.runMetersPerSecond <= Game::RUNNER_METERS_PER_SECOND);
      Assert::IsTrue(tuning.windUpTicks + tuning.restTicks >= Game::STRIKE.ticksBetweenShots);
      Assert::IsTrue(tuning.strikeFromMeters > Game::STRIKE.reachMeters);
      if (difficulty > Game::EASIEST_DIFFICULTY)
      {
        const Game::RunnerAiTuning easier = Game::RunnerTuningFor(static_cast<std::uint8_t>(difficulty - 1));
        Assert::IsTrue(tuning.runMetersPerSecond >= easier.runMetersPerSecond);
        Assert::IsTrue(tuning.windUpTicks <= easier.windUpTicks);
        Assert::IsTrue(tuning.windUpTicks + tuning.restTicks <= easier.windUpTicks + easier.restTicks);
        Assert::IsTrue(tuning.strength >= easier.strength);
      }
    }
    // Design/04-first-outing.md, section 3: 8.5 m/s, 60 points, a blow a second after 0.4 seconds of wind-up.
    const Game::RunnerAiTuning design = Game::RunnerTuningFor(4);
    Assert::AreEqual(8.5f, design.runMetersPerSecond, 0.0f);
    Assert::AreEqual(12, static_cast<int>(design.windUpTicks));
    Assert::AreEqual(30, design.windUpTicks + design.restTicks);
    Assert::AreEqual(1.0f, design.strength, 0.0f);
  }

  TEST_METHOD(ARunnerClosesFortyMetersInUnderFiveSecondsAndStrikesOnceASecond)
  {
    Chase chase(DesignRunner());
    for (int tick = 0; tick < 150 && chase.blowsLanded == 0; ++tick)
    {
      chase.Step();
    }
    // The design's pack "that starts 40 meters out arrives in 4.7 seconds"; the first blow lands as it does.
    Assert::AreEqual(1, chase.blowsLanded);
    Assert::IsTrue(chase.firstLandedTick > 120 && chase.firstLandedTick <= 150);
    // Twenty kinetic points on a shield are fifteen.
    Assert::AreEqual(Game::LIGHT_SHIELD_POINTS - 15.0f, chase.Player().vitals.shieldPoints, 1.0e-3f);

    // It stops at arm's length and does not stand in the player.
    for (int tick = 0; tick < 300; ++tick)
    {
      chase.Step();
    }
    Assert::AreEqual(11, chase.blowsLanded);
    Assert::AreEqual(chase.blows, chase.blowsLanded);
    Assert::IsTrue(chase.ApartMeters() > 0.9f && chase.ApartMeters() < Game::STRIKE.reachMeters);
  }

  TEST_METHOD(ThreeRunnersKillAPlayerWhoDoesNothingInAboutFourSeconds)
  {
    // All three from one spot, straight in, so that they stand in one another: a blow goes through the pack.
    Chase chase(DesignRunner(), 3);
    for (int tick = 0; tick < 600 && Game::IsAlive(chase.Player().vitals); ++tick)
    {
      chase.Step();
    }
    Assert::IsFalse(Game::IsAlive(chase.Player().vitals));
    const float seconds = static_cast<float>(chase.tick - chase.firstLandedTick) * Game::TICK_SECONDS;
    // Eleven blows. Three that arrive together strike as one, and need four rounds a second apart for them.
    Assert::AreEqual(11, chase.blowsLanded);
    Assert::IsTrue(seconds >= 2.9f && seconds <= 5.0f);
    // And then they leave the fallen alone.
    const int blows = chase.blows;
    for (int tick = 0; tick < 60; ++tick)
    {
      chase.Step();
    }
    Assert::AreEqual(blows, chase.blows);
  }

  TEST_METHOD(ABlowIsSeenComingForAsLongAsTheTuningSays)
  {
    const Game::RunnerAiTuning tuning = DesignRunner();
    Chase chase(tuning);
    int windUpTicks = 0;
    float last = 0.0f;
    for (int tick = 0; tick < 200 && chase.blows == 0; ++tick)
    {
      chase.Step();
      const float windUp = chase.Runner().command.windUp;
      if (windUp > 0.0f)
      {
        ++windUpTicks;
        Assert::IsTrue(windUp > last);
        Assert::IsTrue(chase.minds[0].IsWindingUp() || windUp == 1.0f);
        last = windUp;
      }
    }
    Assert::AreEqual(1, chase.blows);
    // For the ticks of the wind-up, and whole on the tick of the blow.
    Assert::AreEqual(tuning.windUpTicks + 1, windUpTicks);
    Assert::AreEqual(1.0f, last, 0.0f);
    // After the blow there is nothing to see until the next one is on its way.
    chase.Step();
    Assert::AreEqual(0.0f, chase.Runner().command.windUp, 0.0f);
  }

  TEST_METHOD(RunningAwayDoesNotSaveThePlayerAndADashDoes)
  {
    // Sprinting straight away from it: the runner is faster, and it keeps coming while it winds up.
    Chase fleeing(DesignRunner(), 1, 10.0f);
    const Game::MoveInput away{.forward = 1.0f, .yawRadians = XM_PI, .buttons = Game::Button::SPRINT};
    for (int tick = 0; tick < 600 && fleeing.blowsLanded == 0; ++tick)
    {
      fleeing.Step(away);
    }
    Assert::AreEqual(1, fleeing.blowsLanded);

    // Dashing to the side when the blow is seen coming: the blow is struck, and it meets nothing.
    for (const int ticksIntoTheWindUp : {1, 6, 10})
    {
      Chase dashing(DesignRunner(), 1, 10.0f);
      int seen = 0;
      for (int tick = 0; tick < 300 && dashing.blows == 0; ++tick)
      {
        seen += dashing.Runner().command.windUp > 0.0f ? 1 : 0;
        Game::MoveInput move{.right = 1.0f};
        if (seen >= ticksIntoTheWindUp)
        {
          move.buttons = Game::Button::DASH;
        }
        dashing.Step(move);
      }
      Assert::AreEqual(1, dashing.blows);
      Assert::AreEqual(0, dashing.blowsLanded);
    }
  }

  TEST_METHOD(APackComesFromMoreThanOneSideAndEveryRunnerArrives)
  {
    Game::RunnerAiTuning tuning = Game::RunnerTuningFor(4);
    Chase chase(tuning, 5, 45.0f);
    float widestMeters = 0.0f;
    for (int tick = 0; tick < 110; ++tick)
    {
      chase.Step();
      float leftmost = 1.0e9f;
      float rightmost = -1.0e9f;
      for (std::size_t index = 0; index < chase.runners.size(); ++index)
      {
        leftmost = std::min(leftmost, chase.Runner(index).motion.feet.x);
        rightmost = std::max(rightmost, chase.Runner(index).motion.feet.x);
      }
      widestMeters = std::max(widestMeters, rightmost - leftmost);
    }
    // They started on one spot. On the way they are spread over more than a player can cover with one burst.
    Assert::IsTrue(widestMeters > 6.0f);
    for (int tick = 0; tick < 120; ++tick)
    {
      chase.Step();
    }
    for (std::size_t index = 0; index < chase.runners.size(); ++index)
    {
      Assert::IsTrue(chase.ApartMeters(index) < tuning.strikeFromMeters);
    }
  }

  TEST_METHOD(CoverBetweenThemDoesNotStopARunner)
  {
    // A wall as high as the highest box of the MVP's chunk, wider than a soldier's sidestep gets round.
    const Game::Box wall{.min = {80.0f, -0.5f, 118.0f}, .max = {120.0f, 2.6f, 122.0f}};
    Chase chase(DesignRunner(), 1, 40.0f, LevelArena({wall}));
    for (int tick = 0; tick < 200 && chase.blowsLanded == 0; ++tick)
    {
      chase.Step();
    }
    Assert::AreEqual(1, chase.blowsLanded);
    // The wall cost it less than a second.
    Assert::IsTrue(chase.firstLandedTick < 175);
  }

  TEST_METHOD(ARunnerWithNobodyToGoForStandsAndASlowerOneIsSlower)
  {
    Game::Simulation simulation(LevelArena());
    const Game::SoldierId runner = simulation.Spawn(100.0f, 100.0f, 0.0f, Game::BodyKind::Runner);
    Game::RunnerAi mind;
    Game::Random random(1);
    for (int tick = 0; tick < 30; ++tick)
    {
      simulation.Command(runner, mind.Think(*simulation.Find(runner), nullptr, random));
      simulation.Step();
    }
    Assert::AreEqual(100.0f, simulation.Find(runner)->motion.feet.z, 0.0f);
    Assert::IsTrue(simulation.Events().empty());

    Game::RunnerAiTuning slow = DesignRunner();
    slow.runMetersPerSecond = 7.7f;
    Chase chase(slow);
    for (int tick = 0; tick < 60; ++tick)
    {
      chase.Step();
    }
    Assert::AreEqual(7.7f, std::hypot(chase.Runner().motion.velocity.x, chase.Runner().motion.velocity.z), 1.0e-3f);
  }

  TEST_METHOD(ARunnerOnARoofOverItsTargetRunsOnAndDoesNotStopThere)
  {
    Game::RunnerAi mind;
    Game::Random random(3);
    Game::Soldier self;
    self.kind = Game::BodyKind::Runner;
    self.vitals.platingPoints = 45.0f;
    self.motion.feet = {100.0f, 3.0f, 100.4f};
    Game::Soldier target;
    target.vitals.platingPoints = 100.0f;
    target.motion.feet = {100.0f, 0.0f, 101.0f};
    // Level with its target and this close, it stands and strikes. Three meters over it, it keeps running.
    const Game::SoldierCommand high = mind.Think(self, &target, random);
    Assert::IsTrue(high.move.forward > 0.9f);
    Assert::AreEqual(0.0f, high.windUp, 0.0f);
    self.motion.feet.y = 0.0f;
    mind.Reset();
    const Game::SoldierCommand level = mind.Think(self, &target, random);
    Assert::IsTrue(level.move.forward < 0.5f);
  }
};

} // namespace GameLogicTests
