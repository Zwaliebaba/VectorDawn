#include "pch.h"

#include "Arena.h"
#include "Motion.h"
#include "Tuning.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <utility>
#include <vector>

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

// Level ground to x 100, then a slope up toward +X for ten meters, then level again.
Game::Arena RampArena(float _risePerMeter)
{
  const Game::Heightfield::Desc desc{.cellsX = 100, .cellsZ = 100, .spacingMeters = 2.0f};
  std::vector<float> heightsMeters;
  for (std::uint32_t sampleZ = 0; sampleZ <= desc.cellsZ; ++sampleZ)
  {
    for (std::uint32_t sampleX = 0; sampleX <= desc.cellsX; ++sampleX)
    {
      heightsMeters.push_back(std::clamp(static_cast<float>(sampleX) * desc.spacingMeters - 100.0f, 0.0f, 10.0f) * _risePerMeter);
    }
  }
  return {Game::Heightfield(desc, std::move(heightsMeters)), {}};
}

constexpr float EAST_RADIANS = 1.5707963f;

// Ground that rises and falls a few meters, so that hardly a cell of it is flat, and is gentle enough to run on everywhere.
Game::Heightfield RollingGround()
{
  const Game::Heightfield::Desc desc{.cellsX = 125, .cellsZ = 125, .spacingMeters = 2.0f};
  std::vector<float> heightsMeters;
  heightsMeters.reserve(static_cast<std::size_t>(desc.cellsX + 1) * (desc.cellsZ + 1));
  for (std::uint32_t sampleZ = 0; sampleZ <= desc.cellsZ; ++sampleZ)
  {
    for (std::uint32_t sampleX = 0; sampleX <= desc.cellsX; ++sampleX)
    {
      const float xMeters = static_cast<float>(sampleX) * desc.spacingMeters;
      const float zMeters = static_cast<float>(sampleZ) * desc.spacingMeters;
      heightsMeters.push_back(2.2f * std::sin(xMeters * 0.035f) * std::cos(zMeters * 0.028f) +
                              1.1f * std::sin((xMeters + zMeters) * 0.061f));
    }
  }
  return {desc, std::move(heightsMeters)};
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

  TEST_METHOD(WhoeverCarriesACaseRunsAndDoesNotSprintAndStillDashes)
  {
    const Game::Arena arena = LevelArena();
    Game::MotionState state = StandingAt(100.0f, 100.0f);
    state.carries = true;
    const Game::MoveInput input{.forward = 1.0f, .buttons = Game::Button::SPRINT};
    for (int tick = 0; tick < 30; ++tick)
    {
      Game::StepMotion(state, input, arena);
    }
    Assert::AreEqual(Game::LIGHT_RUN_METERS_PER_SECOND, state.velocity.z, 1.0e-4f);
    // The dash is as it is for anyone (Design/04-first-outing.md, section 4).
    Game::StepMotion(state, {.forward = 1.0f, .buttons = static_cast<std::uint8_t>(Game::Button::SPRINT | Game::Button::DASH)}, arena);
    Assert::AreEqual(Game::DASH_METERS_PER_SECOND, state.velocity.z, 1.0e-4f);
    Assert::IsTrue(state.carries);
  }

  TEST_METHOD(TheSeaIsWadedToTheAnklesAndNoDeeper)
  {
    // Level ground to x 100, then a bed that falls a meter over ten, and a sea as high as the level ground:
    // at x 104 the water is as deep as anybody wades.
    Game::Arena arena = RampArena(-0.1f);
    arena.SetSea(0.0f);
    Assert::IsFalse(arena.IsTooDeep(103.0f, 100.0f));
    Assert::IsTrue(arena.IsTooDeep(105.0f, 100.0f));
    const float shoreMeters = 100.0f + Game::DEEPEST_WADE_METERS * 10.0f;

    // Straight in: to the ankles and no farther, however long.
    Game::MotionState straight = StandingAt(90.0f, 100.0f);
    for (int tick = 0; tick < 400; ++tick)
    {
      Game::StepMotion(straight, {.forward = 1.0f, .yawRadians = EAST_RADIANS, .buttons = Game::Button::SPRINT}, arena);
      Assert::IsTrue(straight.feet.x <= shoreMeters + 1.0e-3f);
    }
    Assert::IsTrue(straight.feet.x > shoreMeters - 0.5f);

    // At a slant: along the shore, and not into it.
    Game::MotionState slanted = StandingAt(90.0f, 100.0f);
    for (int tick = 0; tick < 200; ++tick)
    {
      Game::StepMotion(slanted, {.forward = 1.0f, .yawRadians = EAST_RADIANS * 0.5f}, arena);
    }
    Assert::IsTrue(slanted.feet.x <= shoreMeters + 1.0e-3f);
    Assert::IsTrue(slanted.feet.z > 120.0f);

    // Whoever is in the deep all the same is not held there.
    Game::MotionState deep = StandingAt(150.0f, 100.0f);
    deep.feet.y = -1.0f;
    for (int tick = 0; tick < 400; ++tick)
    {
      Game::StepMotion(deep, {.forward = 1.0f, .yawRadians = -EAST_RADIANS, .buttons = Game::Button::SPRINT}, arena);
    }
    Assert::IsTrue(deep.feet.x < 100.0f);

    // Without a sea the same bed is walked down.
    const Game::Arena dry = RampArena(-0.1f);
    Game::MotionState walker = StandingAt(90.0f, 100.0f);
    for (int tick = 0; tick < 400; ++tick)
    {
      Game::StepMotion(walker, {.forward = 1.0f, .yawRadians = EAST_RADIANS, .buttons = Game::Button::SPRINT}, dry);
    }
    Assert::IsTrue(walker.feet.x > 120.0f);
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

    // On ground that rises and falls a run stays on the surface the whole way.
    const Game::Arena arena(RollingGround(), {});
    Game::MotionState runner = StandingAt(60.0f, 60.0f);
    runner.feet.y = arena.FloorMeters(DirectX::XMLoadFloat3(&runner.feet));
    for (int tick = 0; tick < 300; ++tick)
    {
      Game::StepMotion(runner, {.forward = 1.0f, .yawRadians = 0.7f, .buttons = Game::Button::SPRINT}, arena);
      Assert::IsTrue(runner.grounded);
      Assert::AreEqual(arena.FloorMeters(DirectX::XMLoadFloat3(&runner.feet)), runner.feet.y, 1.0e-4f);
    }
  }

  TEST_METHOD(AGentleSlopeIsWalkedUp)
  {
    const Game::Arena arena = RampArena(0.7f);
    Game::MotionState state = StandingAt(96.0f, 100.0f);
    const Game::MoveInput input{.forward = 1.0f, .yawRadians = EAST_RADIANS};
    for (int tick = 0; tick < 120; ++tick)
    {
      Game::StepMotion(state, input, arena);
    }
    Assert::IsTrue(state.feet.x > 112.0f);
    Assert::AreEqual(7.0f, state.feet.y, 1.0e-3f);
  }

  TEST_METHOD(ASteepSlopeStopsWalkingSprintingAndDashing)
  {
    const Game::Arena arena = RampArena(1.0f);
    for (const std::uint8_t buttons : {std::uint8_t{0}, Game::Button::SPRINT, Game::Button::DASH})
    {
      Game::MotionState state = StandingAt(96.0f, 100.0f);
      for (int tick = 0; tick < 240; ++tick)
      {
        // The button is pressed anew every fourth tick.
        const Game::MoveInput input{.forward = 1.0f, .yawRadians = EAST_RADIANS, .buttons = tick % 4 == 0 ? buttons : std::uint8_t{0}};
        Game::StepMotion(state, input, arena);
        Assert::IsTrue(state.feet.x <= 100.0f + 1.0e-3f);
      }
      Assert::IsTrue(state.feet.x > 99.0f);
    }
  }

  TEST_METHOD(AJumpGetsOneHopUpASteepSlopeAndNoFurther)
  {
    const Game::Arena arena = RampArena(1.0f);
    // Every speed toward the slope, slow hops included: a slow hop is the one that gains the most height.
    for (const float forward : {0.2f, 0.4f, 0.7f, 1.0f})
    {
      Game::MotionState state = StandingAt(96.0f, 100.0f);
      for (int tick = 0; tick < 900; ++tick)
      {
        const Game::MoveInput input{
          .forward = forward, .yawRadians = EAST_RADIANS, .buttons = tick % 2 == 0 ? Game::Button::JUMP : std::uint8_t{0}};
        Game::StepMotion(state, input, arena);
        Assert::IsTrue(arena.Ground().HeightMeters(state.feet.x, state.feet.z) <= 1.1f);
      }
    }
  }

  TEST_METHOD(ASteepSlopeIsNotClimbedInTurns)
  {
    const Game::Arena arena = RampArena(1.0f);
    Game::MotionState state = StandingAt(99.0f, 100.0f);
    for (int tick = 0; tick < 600; ++tick)
    {
      // Up and to the left for a second, then up and to the right.
      const float yawRadians = EAST_RADIANS + ((tick / 30) % 2 == 0 ? -1.2f : 1.2f);
      Game::StepMotion(state, {.forward = 1.0f, .yawRadians = yawRadians}, arena);
      Assert::IsTrue(state.feet.y <= 1.0e-3f);
    }
  }

  TEST_METHOD(TheFootOfASteepSlopeIsWalkedAlong)
  {
    const Game::Arena arena = RampArena(1.0f);
    Game::MotionState state = StandingAt(99.9f, 100.0f);
    for (int tick = 0; tick < 60; ++tick)
    {
      Game::StepMotion(state, {.forward = 1.0f, .yawRadians = EAST_RADIANS * 0.5f}, arena);
    }
    Assert::IsTrue(state.feet.z > 105.0f);
    Assert::IsTrue(state.feet.x <= 100.0f + 1.0e-3f);
  }

  TEST_METHOD(ASteepSlopeIsWalkedDownAndAcross)
  {
    const Game::Arena arena = RampArena(1.0f);
    Game::MotionState down = StandingAt(105.0f, 100.0f);
    down.feet.y = 5.0f;
    Game::MotionState across = down;
    for (int tick = 0; tick < 60; ++tick)
    {
      Game::StepMotion(down, {.forward = 1.0f, .yawRadians = -EAST_RADIANS}, arena);
      Game::StepMotion(across, {.forward = 1.0f}, arena);
    }
    Assert::IsTrue(down.feet.x < 98.0f);
    Assert::AreEqual(0.0f, down.feet.y, 1.0e-3f);
    Assert::IsTrue(across.feet.z > 108.0f);
    Assert::AreEqual(5.0f, across.feet.y, 0.05f);
  }

  TEST_METHOD(TheJumpJetLiftsFiveMetersForFiftyEnergy)
  {
    const Game::Arena arena = LevelArena();
    Game::MotionState state = StandingAt(100.0f, 100.0f);
    state.modules = Game::ModuleBit(Game::ModuleKind::JumpJet);
    Game::StepMotion(state, {.buttons = Game::Button::JET}, arena);
    Assert::IsFalse(state.grounded);
    Assert::AreEqual(Game::LIGHT_ENERGY_POINTS - Game::JUMP_JET_ENERGY_POINTS, state.energyPoints, 0.5f);

    float highestMeters = 0.0f;
    int ticks = 1;
    for (; ticks < 600 && !state.grounded; ++ticks)
    {
      Game::StepMotion(state, {.buttons = Game::Button::JET}, arena); // held: it fires once
      highestMeters = std::max(highestMeters, state.feet.y);
    }
    Assert::IsTrue(state.grounded);
    // A little over, by half a tick of the speed it leaves at.
    Assert::AreEqual(Game::JUMP_JET_LIFT_METERS, highestMeters, 0.2f);
    // Up and down again in about two seconds.
    const int second = static_cast<int>(Game::TICKS_PER_SECOND);
    Assert::IsTrue(ticks > 2 * second - 5 && ticks < 2 * second + 5);
  }

  TEST_METHOD(WithoutTheModuleOrTheEnergyTheJetDoesNothing)
  {
    const Game::Arena arena = LevelArena();
    Game::MotionState state = StandingAt(100.0f, 100.0f);
    Game::StepMotion(state, {.buttons = Game::Button::JET}, arena);
    Assert::IsTrue(state.grounded);
    Assert::AreEqual(Game::LIGHT_ENERGY_POINTS, state.energyPoints, 0.0f);

    state.modules = Game::ModuleBit(Game::ModuleKind::JumpJet);
    state.energyPoints = Game::JUMP_JET_ENERGY_POINTS - 1.0f;
    state.buttonsLastTick = 0;
    Game::StepMotion(state, {.buttons = Game::Button::JET}, arena);
    Assert::IsTrue(state.grounded);
    Assert::AreEqual(0.0f, state.feet.y, 0.0f);
  }

  TEST_METHOD(TheJetKeepsTheSpeedItIsFiredAtAndFiresAgainInTheAir)
  {
    const Game::Arena arena = LevelArena();
    Game::MotionState state = StandingAt(100.0f, 100.0f);
    state.modules = Game::ModuleBit(Game::ModuleKind::JumpJet);
    const Game::MoveInput sprint{.forward = 1.0f, .buttons = Game::Button::SPRINT};
    for (int tick = 0; tick < 60; ++tick)
    {
      Game::StepMotion(state, sprint, arena);
    }
    const float speed = state.velocity.z;
    Assert::AreEqual(Game::LIGHT_SPRINT_METERS_PER_SECOND, speed, 0.01f);

    Game::MoveInput jet = sprint;
    jet.buttons = static_cast<std::uint8_t>(jet.buttons | Game::Button::JET);
    Game::StepMotion(state, jet, arena);
    Assert::AreEqual(speed, state.velocity.z, 1.0e-4f);
    // At the top of the first burst a second one, from what is left and has refilled, goes higher still.
    const int second = static_cast<int>(Game::TICKS_PER_SECOND);
    for (int tick = 0; tick < second; ++tick)
    {
      Game::StepMotion(state, sprint, arena);
    }
    const float firstTopMeters = state.feet.y;
    Assert::IsTrue(state.energyPoints >= Game::JUMP_JET_ENERGY_POINTS);
    Game::StepMotion(state, jet, arena);
    float highestMeters = firstTopMeters;
    for (int tick = 0; tick < second; ++tick)
    {
      Game::StepMotion(state, sprint, arena);
      highestMeters = std::max(highestMeters, state.feet.y);
    }
    Assert::IsTrue(firstTopMeters > 4.5f && highestMeters > firstTopMeters + 4.5f);
    Assert::AreEqual(speed, state.velocity.z, 1.0e-4f);
  }

  TEST_METHOD(TheJetClearsCoverThatAJumpDoesNot)
  {
    // A wall three meters high across the way north.
    const Game::Arena arena(Game::Heightfield::Flat({.cellsX = 100, .cellsZ = 100, .spacingMeters = 2.0f}, 0.0f),
                            {Game::Box{.min = {90.0f, 0.0f, 106.0f}, .max = {110.0f, 3.0f, 108.0f}}});
    for (const std::uint8_t button : {Game::Button::JUMP, Game::Button::JET})
    {
      Game::MotionState state = StandingAt(100.0f, 100.0f);
      state.modules = Game::ModuleBit(Game::ModuleKind::JumpJet);
      const Game::MoveInput sprint{.forward = 1.0f, .buttons = Game::Button::SPRINT};
      for (int tick = 0; tick < 240; ++tick)
      {
        Game::MoveInput input = sprint;
        // Five meters before the wall.
        if (state.feet.z > 101.0f)
        {
          input.buttons = static_cast<std::uint8_t>(input.buttons | button);
        }
        Game::StepMotion(state, input, arena);
      }
      Assert::IsTrue((state.feet.z > 108.0f) == (button == Game::Button::JET));
    }
  }

  TEST_METHOD(ABodyKilledInTheAirFallsOnItsWayAndStaysWhereItLands)
  {
    const Game::Arena arena = LevelArena();
    Game::MotionState state = StandingAt(100.0f, 100.0f);
    state.feet.y = 2.0f;
    state.velocity = {0.0f, 1.0f, 6.0f};
    state.grounded = false;
    int ticks = 0;
    while (!state.grounded && ticks < 90)
    {
      Game::StepFallen(state, Game::GRAVITY_METERS_PER_SECOND_SQUARED, arena);
      ++ticks;
    }
    // Up at a meter a second and down two meters takes 0.75 s, and it covers 4.5 m meanwhile.
    Assert::AreEqual(0.75f, static_cast<float>(ticks) * Game::TICK_SECONDS, 0.05f);
    Assert::AreEqual(0.0f, state.feet.y);
    Assert::AreEqual(104.5f, state.feet.z, 0.3f);

    const float landedAtZ = state.feet.z;
    for (int tick = 0; tick < 30; ++tick)
    {
      Game::StepFallen(state, Game::GRAVITY_METERS_PER_SECOND_SQUARED, arena);
    }
    Assert::AreEqual(landedAtZ, state.feet.z);
    Assert::AreEqual(0.0f, state.feet.y);
  }

  TEST_METHOD(ABodyKilledOnItsFeetDropsWhereItStood)
  {
    const Game::Arena arena = LevelArena();
    Game::MotionState state = StandingAt(100.0f, 100.0f);
    state.velocity = {0.0f, 0.0f, 6.0f};
    state.dashDirection = {0.0f, 0.0f, 1.0f};
    state.dashTicksLeft = 3;
    for (int tick = 0; tick < 30; ++tick)
    {
      Game::StepFallen(state, Game::GRAVITY_METERS_PER_SECOND_SQUARED, arena);
    }
    Assert::AreEqual(100.0f, state.feet.z);
    Assert::AreEqual(0.0f, state.feet.y);
    Assert::IsTrue(state.grounded && state.dashTicksLeft == 0);
  }

  TEST_METHOD(ABodyKilledInADashInTheAirStopsDashingAndComesDown)
  {
    const Game::Arena arena = LevelArena();
    Game::MotionState state = StandingAt(100.0f, 100.0f);
    state.feet.y = 1.0f;
    state.velocity = {0.0f, 0.0f, Game::DASH_METERS_PER_SECOND};
    state.dashDirection = {0.0f, 0.0f, 1.0f};
    state.dashTicksLeft = 3;
    state.grounded = false;
    Game::StepFallen(state, Game::GRAVITY_METERS_PER_SECOND_SQUARED, arena);
    Assert::AreEqual(Game::LIGHT_SPRINT_METERS_PER_SECOND, state.velocity.z, 1.0e-4f);
    Assert::IsTrue(state.feet.y < 1.0f);
    for (int tick = 0; tick < 60; ++tick)
    {
      Game::StepFallen(state, Game::GRAVITY_METERS_PER_SECOND_SQUARED, arena);
    }
    Assert::AreEqual(0.0f, state.feet.y);
  }

  TEST_METHOD(ABodyLiesOnABoxItIsOverAndFallsPastOneItIsOnlyBeside)
  {
    const Game::Arena arena(Game::Heightfield::Flat({.cellsX = 100, .cellsZ = 100, .spacingMeters = 2.0f}, 0.0f),
                            {Game::Box{.min = {90.0f, 0.0f, 100.0f}, .max = {110.0f, 2.0f, 104.0f}}});
    for (const float zMeters : {102.0f, 99.5f})
    {
      // A runner is on top of a box up to 0.6 m outside its faces while it runs (RunnerMotion.h). Dead, it is not.
      Game::MotionState state = StandingAt(100.0f, zMeters);
      state.feet.y = 2.0f;
      for (int tick = 0; tick < 60; ++tick)
      {
        Game::StepFallen(state, Game::GRAVITY_METERS_PER_SECOND_SQUARED, arena);
      }
      Assert::IsTrue(state.grounded);
      Assert::AreEqual(zMeters > 100.0f ? 2.0f : 0.0f, state.feet.y);
      Assert::AreEqual(zMeters, state.feet.z, 1.0e-4f);
    }
  }
};

} // namespace GameCommonTests
