#include "pch.h"

#include "Arena.h"
#include "Motion.h"
#include "Tuning.h"

#include <cstdint>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameCommonTests
{

namespace
{

Game::Arena LevelArena()
{
  return {Game::Heightfield::Flat({.cellsX = 100, .cellsZ = 100, .spacingMeters = 2.0f}, 0.0f), {}};
}

Game::MotionState StandingAt(float _xMeters, float _zMeters)
{
  Game::MotionState state;
  state.feet = {_xMeters, 0.0f, _zMeters};
  state.grounded = true;
  return state;
}

} // namespace

TEST_CLASS(MotionTests)
{
public:
  TEST_METHOD(SprintReachesFullSpeedInAQuarterSecond)
  {
    const Game::Arena arena = LevelArena();
    Game::MotionState state = StandingAt(100.0f, 100.0f);
    const Game::MoveInput input{.forward = 1.0f, .buttons = Game::Button::SPRINT};
    for (int tick = 0; tick < 7; ++tick)
    {
      Game::StepMotion(state, input, arena);
    }
    Assert::IsTrue(state.velocity.z < Game::LIGHT_SPRINT_METERS_PER_SECOND);
    Game::StepMotion(state, input, arena);
    Assert::AreEqual(Game::LIGHT_SPRINT_METERS_PER_SECOND, state.velocity.z, 1.0e-4f);
    Assert::AreEqual(0.0f, state.velocity.x, 1.0e-4f);
  }

  TEST_METHOD(RunIsSlowerThanSprintAndYawTurnsRight)
  {
    const Game::Arena arena = LevelArena();
    Game::MotionState state = StandingAt(100.0f, 100.0f);
    const Game::MoveInput input{.forward = 1.0f, .yawRadians = 1.5707963f};
    for (int tick = 0; tick < 30; ++tick)
    {
      Game::StepMotion(state, input, arena);
    }
    Assert::AreEqual(Game::LIGHT_RUN_METERS_PER_SECOND, state.velocity.x, 1.0e-3f);
    Assert::AreEqual(0.0f, state.velocity.z, 1.0e-3f);
    Assert::IsTrue(state.feet.x > 104.0f);
  }

  TEST_METHOD(DashCoversSixMetersForFortyEnergy)
  {
    const Game::Arena arena = LevelArena();
    Game::MotionState state = StandingAt(100.0f, 100.0f);
    const Game::MoveInput input{.buttons = Game::Button::DASH};
    for (int tick = 0; tick < Game::DASH_TICKS; ++tick)
    {
      Game::StepMotion(state, input, arena);
    }
    Assert::AreEqual(106.0f, state.feet.z, 1.0e-3f);
    Assert::AreEqual(0, static_cast<int>(state.dashTicksLeft));
    // Forty spent on the first tick, and seven ticks of refill since.
    const float refilled = Game::ENERGY_REFILL_POINTS_PER_SECOND * Game::TICK_SECONDS * static_cast<float>(Game::DASH_TICKS - 1);
    Assert::AreEqual(Game::LIGHT_ENERGY_POINTS - Game::DASH_ENERGY_POINTS + refilled, state.energyPoints, 1.0e-3f);
  }

  TEST_METHOD(AFullPoolPaysForThreeDashesAndNotAFourth)
  {
    const Game::Arena arena = LevelArena();
    Game::MotionState state = StandingAt(20.0f, 20.0f);
    int dashes = 0;
    // Press and release the button every other tick for two seconds.
    for (int tick = 0; tick < 60; ++tick)
    {
      const bool wasDashing = state.dashTicksLeft > 0;
      Game::StepMotion(state, {.buttons = static_cast<std::uint8_t>(tick % 2 == 0 ? Game::Button::DASH : 0)}, arena);
      if (!wasDashing && state.dashTicksLeft > 0)
      {
        ++dashes;
      }
    }
    Assert::AreEqual(3, dashes);
  }

  TEST_METHOD(HoldingDashDoesNotDashAgain)
  {
    const Game::Arena arena = LevelArena();
    Game::MotionState state = StandingAt(20.0f, 20.0f);
    for (int tick = 0; tick < 30; ++tick)
    {
      Game::StepMotion(state, {.buttons = Game::Button::DASH}, arena);
    }
    Assert::IsTrue(state.energyPoints > Game::LIGHT_ENERGY_POINTS - Game::DASH_ENERGY_POINTS);
  }

  TEST_METHOD(ThereIsNoSteeringInTheAir)
  {
    const Game::Arena arena = LevelArena();
    Game::MotionState state = StandingAt(100.0f, 100.0f);
    for (int tick = 0; tick < 15; ++tick)
    {
      Game::StepMotion(state, {.forward = 1.0f}, arena);
    }
    Game::StepMotion(state, {.forward = 1.0f, .buttons = Game::Button::JUMP}, arena);
    Assert::IsFalse(state.grounded);
    // Pull back and to the side for the whole flight.
    int ticksInAir = 0;
    while (!state.grounded && ticksInAir < 90)
    {
      Game::StepMotion(state, {.forward = -1.0f, .right = 1.0f, .buttons = Game::Button::JUMP}, arena);
      if (!state.grounded)
      {
        Assert::AreEqual(Game::LIGHT_RUN_METERS_PER_SECOND, state.velocity.z, 1.0e-3f);
        Assert::AreEqual(0.0f, state.velocity.x, 1.0e-3f);
      }
      ++ticksInAir;
    }
    Assert::IsTrue(state.grounded);
    Assert::IsTrue(ticksInAir > 20); // about 0.9 seconds at this jump speed
    Assert::AreEqual(0.0f, state.feet.y, 1.0e-4f);
  }

  TEST_METHOD(CoverStopsARunAndTheGroundCarriesOne)
  {
    const Game::Arena blocked(Game::Heightfield::Flat({.cellsX = 100, .cellsZ = 100, .spacingMeters = 2.0f}, 0.0f),
                              {Game::Box{.min = {95.0f, 0.0f, 105.0f}, .max = {105.0f, 2.0f, 106.0f}}});
    Game::MotionState state = StandingAt(100.0f, 100.0f);
    for (int tick = 0; tick < 60; ++tick)
    {
      Game::StepMotion(state, {.forward = 1.0f}, blocked);
    }
    Assert::AreEqual(105.0f - Game::CHARACTER_RADIUS_METERS, state.feet.z, 1.0e-3f);

    // The real ground: a run across it stays on the surface the whole way.
    const Game::Arena arena = Game::MakeMvpArena();
    Game::MotionState runner = StandingAt(-60.0f, -60.0f);
    runner.feet.y = arena.FloorMeters(DirectX::XMLoadFloat3(&runner.feet));
    for (int tick = 0; tick < 300; ++tick)
    {
      Game::StepMotion(runner, {.forward = 1.0f, .yawRadians = 0.7f, .buttons = Game::Button::SPRINT}, arena);
      Assert::IsTrue(runner.grounded);
      Assert::AreEqual(arena.FloorMeters(DirectX::XMLoadFloat3(&runner.feet)), runner.feet.y, 1.0e-4f);
    }
  }
};

} // namespace GameCommonTests
