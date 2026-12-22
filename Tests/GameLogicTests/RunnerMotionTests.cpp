#include "pch.h"

#include "RunnerMotion.h"

#include <algorithm>
#include <cmath>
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

// A box across the way north of (100, 100): its near face at z = 120, four meters deep.
Game::Box BoxAhead(float _heightMeters)
{
  return {.min = {96.0f, -0.5f, 120.0f}, .max = {104.0f, _heightMeters, 124.0f}};
}

Game::MotionState StandingAt(float _xMeters, float _zMeters)
{
  Game::MotionState state;
  state.feet = {_xMeters, 0.0f, _zMeters};
  state.grounded = true;
  return state;
}

bool IsOver(const Game::Box& _box, const Game::MotionState& _state)
{
  return _state.feet.x > _box.min.x && _state.feet.x < _box.max.x && _state.feet.z > _box.min.z && _state.feet.z < _box.max.z;
}

float LevelSpeed(const Game::MotionState& _state)
{
  return std::hypot(_state.velocity.x, _state.velocity.z);
}

// What a run north over a box looked like.
struct Crossing
{
  float mostRiseInATickMeters = 0.0f;
  float slowestMetersPerSecond = 1.0e9f; // once up to speed
  bool wasEverInside = false;
  bool leftTheGroundBeforeTheBox = false;
  bool stoodOnTop = false;
  Game::MotionState end;
};

Crossing RunOver(const Game::Box& _box, float _startZMeters, int _ticks)
{
  const Game::Arena arena = LevelArena({_box});
  Game::MotionState state = StandingAt(100.0f, _startZMeters);
  Crossing crossing;
  for (int tick = 0; tick < _ticks; ++tick)
  {
    const float before = state.feet.y;
    Game::StepRunnerMotion(state, {.forward = 1.0f}, arena);
    crossing.mostRiseInATickMeters = std::max(crossing.mostRiseInATickMeters, state.feet.y - before);
    if (tick > 15)
    {
      crossing.slowestMetersPerSecond = std::min(crossing.slowestMetersPerSecond, LevelSpeed(state));
    }
    const bool over = IsOver(_box, state);
    crossing.wasEverInside = crossing.wasEverInside || (over && state.feet.y < _box.max.y - 1.0e-3f);
    crossing.leftTheGroundBeforeTheBox = crossing.leftTheGroundBeforeTheBox || (!state.grounded && state.feet.z < _box.min.z - 1.0f);
    crossing.stoodOnTop = crossing.stoodOnTop || (over && state.grounded && std::abs(state.feet.y - _box.max.y) < 1.0e-3f);
  }
  crossing.end = state;
  return crossing;
}

} // namespace

TEST_CLASS(RunnerMotionTests)
{
public:
  TEST_METHOD(ARunnerOutrunsASprintAndTurnsOnTheSpot)
  {
    const Game::Arena arena = LevelArena();
    Game::MotionState state = StandingAt(100.0f, 100.0f);
    for (int tick = 0; tick < 60; ++tick)
    {
      Game::StepRunnerMotion(state, {.forward = 1.0f}, arena);
    }
    Assert::AreEqual(Game::RUNNER_METERS_PER_SECOND, LevelSpeed(state), 1.0e-3f);
    Assert::IsTrue(Game::RUNNER_METERS_PER_SECOND > Game::LIGHT_SPRINT_METERS_PER_SECOND);
    // Two seconds, less the fifth of a second it takes to get going.
    Assert::IsTrue(state.feet.z > 100.0f + 15.5f && state.feet.z < 100.0f + 17.0f);
    Assert::IsTrue(state.grounded);

    // Half a second later it runs the other way as fast.
    for (int tick = 0; tick < 15; ++tick)
    {
      Game::StepRunnerMotion(state, {.forward = 1.0f, .yawRadians = XM_PI}, arena);
    }
    Assert::AreEqual(-Game::RUNNER_METERS_PER_SECOND, state.velocity.z, 1.0e-3f);

    // It runs as slowly as it is asked to.
    for (int tick = 0; tick < 30; ++tick)
    {
      Game::StepRunnerMotion(state, {.forward = 0.5f}, arena);
    }
    Assert::AreEqual(Game::RUNNER_METERS_PER_SECOND * 0.5f, LevelSpeed(state), 1.0e-3f);
  }

  TEST_METHOD(ARunnerLeapsOntoHighCoverRunsAcrossAndDropsOffBehindIt)
  {
    // The highest box of the MVP's chunk, which stops a soldier and hides a player.
    const Game::Box box = BoxAhead(2.6f);
    const Crossing crossing = RunOver(box, 100.0f, 150);
    Assert::IsTrue(crossing.leftTheGroundBeforeTheBox);
    Assert::IsFalse(crossing.wasEverInside);
    Assert::IsTrue(crossing.stoodOnTop);
    // It rose by leaping. Being put on top of the box would be the whole height in one tick.
    Assert::IsTrue(crossing.mostRiseInATickMeters < Game::RUNNER_MOST_LEAP_METERS_PER_SECOND * Game::TICK_SECONDS + 1.0e-3f);
    // It never broke stride, and it is back on the ground beyond the box.
    Assert::IsTrue(crossing.slowestMetersPerSecond > Game::RUNNER_METERS_PER_SECOND - 0.01f);
    Assert::IsTrue(crossing.end.feet.z > box.max.z + 5.0f);
    Assert::IsTrue(crossing.end.grounded);
    Assert::AreEqual(0.0f, crossing.end.feet.y, 1.0e-4f);
  }

  TEST_METHOD(ALowWallIsTakenInOneLeap)
  {
    Game::Box wall = BoxAhead(1.3f);
    wall.max.z = wall.min.z + 1.2f;
    const Crossing crossing = RunOver(wall, 100.0f, 120);
    Assert::IsTrue(crossing.leftTheGroundBeforeTheBox);
    Assert::IsFalse(crossing.wasEverInside);
    Assert::IsTrue(crossing.slowestMetersPerSecond > Game::RUNNER_METERS_PER_SECOND - 0.01f);
    Assert::IsTrue(crossing.end.feet.z > wall.max.z + 5.0f);
    Assert::IsTrue(crossing.end.grounded);
  }

  TEST_METHOD(ARunnerThatStartsAgainstCoverIsNeverInsideIt)
  {
    // Too near for any leap: it goes up the hardest it can, and what is missing it is put up by.
    const Game::Box box = BoxAhead(2.6f);
    const Crossing crossing = RunOver(box, 119.0f, 90);
    Assert::IsFalse(crossing.wasEverInside);
    Assert::IsTrue(crossing.end.feet.z > box.max.z);
    Assert::IsTrue(crossing.end.grounded);
  }

  TEST_METHOD(RisingGroundIsRunUpAndNotLeaptAt)
  {
    // A ramp of 45 degrees along z, steeper than anything a soldier will be allowed to climb.
    const Game::Heightfield::Desc desc{.cellsX = 100, .cellsZ = 100, .spacingMeters = 2.0f};
    std::vector<float> heightsMeters;
    for (std::uint32_t sampleZ = 0; sampleZ <= desc.cellsZ; ++sampleZ)
    {
      for (std::uint32_t sampleX = 0; sampleX <= desc.cellsX; ++sampleX)
      {
        heightsMeters.push_back(std::max(0.0f, static_cast<float>(sampleZ) * desc.spacingMeters - 110.0f));
      }
    }
    const Game::Arena arena{Game::Heightfield(desc, std::move(heightsMeters)), {}};
    Game::MotionState state = StandingAt(100.0f, 100.0f);
    for (int tick = 0; tick < 90; ++tick)
    {
      Game::StepRunnerMotion(state, {.forward = 1.0f}, arena);
      Assert::IsTrue(state.grounded);
    }
    Assert::IsTrue(state.feet.y > 10.0f);
    Assert::AreEqual(state.feet.z - 110.0f, state.feet.y, 1.0e-2f);
  }

  TEST_METHOD(InTheAirARunnerCannotTurn)
  {
    const Game::Box box = BoxAhead(2.6f);
    const Game::Arena arena = LevelArena({box});
    Game::MotionState state = StandingAt(100.0f, 100.0f);
    int ticks = 0;
    for (; ticks < 200 && state.grounded; ++ticks)
    {
      Game::StepRunnerMotion(state, {.forward = 1.0f}, arena);
    }
    Assert::IsFalse(state.grounded);
    const XMFLOAT3 leaving = state.velocity;
    Game::StepRunnerMotion(state, {.forward = 1.0f, .yawRadians = XM_PIDIV2}, arena);
    Game::StepRunnerMotion(state, {.forward = 1.0f, .yawRadians = XM_PIDIV2}, arena);
    Assert::IsFalse(state.grounded);
    Assert::AreEqual(leaving.x, state.velocity.x, 0.0f);
    Assert::AreEqual(leaving.z, state.velocity.z, 0.0f);
    Assert::IsTrue(state.velocity.y < leaving.y);
  }

  TEST_METHOD(TheFloorUnderARunnerIsTheTopOfAnyCoverItIsOver)
  {
    const Game::Box box = BoxAhead(2.6f);
    const Game::Arena arena = LevelArena({box});
    Assert::AreEqual(0.0f, Game::RunnerFloorMeters(arena, 100.0f, 110.0f), 0.0f);
    Assert::AreEqual(2.6f, Game::RunnerFloorMeters(arena, 100.0f, 122.0f), 0.0f);
    // Half its own width outside the faces it is already over the box, so that none of it is in the box.
    Assert::AreEqual(2.6f, Game::RunnerFloorMeters(arena, 100.0f, 120.0f - Game::RUNNER_HALF_WIDTH_METERS + 0.01f), 0.0f);
    Assert::AreEqual(0.0f, Game::RunnerFloorMeters(arena, 100.0f, 120.0f - Game::RUNNER_HALF_WIDTH_METERS - 0.01f), 0.0f);
  }

  TEST_METHOD(ARunnerStaysInsideTheField)
  {
    const Game::Arena arena = LevelArena();
    Game::MotionState state = StandingAt(100.0f, 190.0f);
    for (int tick = 0; tick < 120; ++tick)
    {
      Game::StepRunnerMotion(state, {.forward = 1.0f}, arena);
    }
    Assert::IsTrue(state.feet.z < 200.0f);
  }

  TEST_METHOD(CoverTooHighToLeapOntoIsAWallToARunner)
  {
    // A tower ten meters high: the hardest leap rises under five.
    const Game::Box tower = BoxAhead(10.0f);
    const Game::Arena arena = LevelArena({tower});
    Assert::AreEqual(10.0f, Game::RunnerFloorMeters(arena, 100.0f, 122.0f), 0.0f);
    Assert::AreEqual(0.0f, Game::RunnerFloorMeters(arena, 100.0f, 122.0f, 0.0f), 0.0f);
    // From high enough beside it, it is something to land on again.
    Assert::AreEqual(10.0f, Game::RunnerFloorMeters(arena, 100.0f, 122.0f, 10.0f - Game::RUNNER_HIGHEST_CLIMB_METERS), 0.0f);

    Game::MotionState state = StandingAt(100.0f, 100.0f);
    for (int tick = 0; tick < 150; ++tick)
    {
      Game::StepRunnerMotion(state, {.forward = 1.0f}, arena);
      // Never on top of it, and never in it.
      Assert::IsTrue(state.feet.y < 5.0f);
      Assert::IsFalse(IsOver(tower, state));
    }
    // It is against the near face, where it was stopped.
    Assert::IsTrue(state.feet.z < 120.0f && state.feet.z > 118.0f);
  }

  TEST_METHOD(ARunnerComingAtATowerFromTheSideSlidesPastIt)
  {
    const Game::Box tower = BoxAhead(10.0f);
    const Game::Arena arena = LevelArena({tower});
    // Running north-east at its near face, from the west of its middle: it ends up beyond its east side.
    Game::MotionState state = StandingAt(92.0f, 110.0f);
    for (int tick = 0; tick < 150; ++tick)
    {
      Game::StepRunnerMotion(state, {.forward = 1.0f, .yawRadians = 0.7f}, arena);
      Assert::IsFalse(IsOver(tower, state));
    }
    Assert::IsTrue(state.feet.x > tower.max.x && state.feet.z > tower.max.z);
  }
};

} // namespace GameLogicTests
