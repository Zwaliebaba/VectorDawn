#include "pch.h"

#include "WayField.h"

#include "Motion.h"
#include "Simulation.h"
#include "SoldierAi.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <system_error>
#include <utility>
#include <vector>

using namespace DirectX;
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameLogicTests
{

namespace
{

constexpr Game::Heightfield::Desc FIELD{.cellsX = 100, .cellsZ = 100, .spacingMeters = 2.0f};

Game::Arena LevelArena(std::vector<Game::Box> _cover = {})
{
  return {Game::Heightfield::Flat(FIELD, 0.0f), std::move(_cover)};
}

Game::Arena LevelArenaWithTurnedCover(std::vector<Game::TurnedBox> _turnedCover)
{
  return {Game::Heightfield::Flat(FIELD, 0.0f), {}, std::move(_turnedCover), {}};
}

// The deployed landscape, found from the working directory as the game finds it from its own.
[[nodiscard]] std::filesystem::path LandscapeDirectory()
{
  std::error_code ignored;
  std::filesystem::path at = std::filesystem::absolute(std::filesystem::current_path(), ignored);
  while (!at.empty())
  {
    const std::filesystem::path found = Game::FindLandscapeDirectory(at / "VectorDawn");
    if (!found.empty())
    {
      return found;
    }
    const std::filesystem::path above = at.parent_path();
    if (above == at)
    {
      break;
    }
    at = above;
  }
  return {};
}

// Level ground with a ridge across it along X at z 100: ten meters high, six meters from foot to crest,
// far too steep to climb, from the western edge to `_untilXMeters`. East of that the ground is level.
Game::Arena RidgeArena(float _untilXMeters)
{
  std::vector<float> heightsMeters;
  for (std::uint32_t sampleZ = 0; sampleZ <= FIELD.cellsZ; ++sampleZ)
  {
    for (std::uint32_t sampleX = 0; sampleX <= FIELD.cellsX; ++sampleX)
    {
      const float xMeters = static_cast<float>(sampleX) * FIELD.spacingMeters;
      const float fromCrestMeters = std::abs(static_cast<float>(sampleZ) * FIELD.spacingMeters - 100.0f);
      heightsMeters.push_back(xMeters <= _untilXMeters ? std::max(0.0f, 10.0f - fromCrestMeters * 10.0f / 6.0f) : 0.0f);
    }
  }
  return {Game::Heightfield(FIELD, std::move(heightsMeters)), {}};
}

XMVECTOR XM_CALLCONV At(float _xMeters, float _zMeters)
{
  return XMVectorSet(_xMeters, 0.0f, _zMeters, 0.0f);
}

// Somebody who walks where the ways say, by the rule everybody moves by.
struct Walker
{
  Walker(const Game::Arena& _arena, float _xMeters, float _zMeters)
    : arena(_arena)
  {
    state.feet = {_xMeters, arena.Ground().HeightMeters(_xMeters, _zMeters), _zMeters};
    state.grounded = true;
  }

  // Walk for at most so many ticks. Answers how near the place it came.
  float Follow(const Game::WayField& _ways, float _placeXMeters, float _placeZMeters, std::uint32_t _ticks)
  {
    for (std::uint32_t tick = 0; tick < _ticks; ++tick)
    {
      const XMVECTOR toward = _ways.Toward(XMLoadFloat3(&state.feet));
      Game::MoveInput input;
      if (XMVectorGetX(XMVector3Length(toward)) > 0.5f)
      {
        input.forward = 1.0f;
        input.yawRadians = std::atan2(XMVectorGetX(toward), XMVectorGetZ(toward));
      }
      Game::StepMotion(state, input, arena);
      highestMeters = std::max(highestMeters, state.feet.y);
    }
    return std::hypot(state.feet.x - _placeXMeters, state.feet.z - _placeZMeters);
  }

  const Game::Arena& arena;
  Game::MotionState state;
  float highestMeters = 0.0f;
};

} // namespace

TEST_CLASS(WayFieldTests)
{
public:
  TEST_METHOD(NoWayLeadsThroughWaterTooDeepToWade)
  {
    // Level ground with a channel across it along X at z 100: a meter deep and twenty wide, with the sea as
    // high as the ground, from the western edge to x 80. East of that the ground is dry.
    std::vector<float> heightsMeters;
    for (std::uint32_t sampleZ = 0; sampleZ <= FIELD.cellsZ; ++sampleZ)
    {
      for (std::uint32_t sampleX = 0; sampleX <= FIELD.cellsX; ++sampleX)
      {
        const bool inChannel = static_cast<float>(sampleX) * FIELD.spacingMeters <= 80.0f &&
                               std::abs(static_cast<float>(sampleZ) * FIELD.spacingMeters - 100.0f) <= 10.0f;
        heightsMeters.push_back(inChannel ? -1.0f : 0.0f);
      }
    }
    Game::Arena arena{Game::Heightfield(FIELD, std::move(heightsMeters)), {}};
    const XMVECTOR place = XMVectorSet(60.0f, 0.0f, 130.0f, 0.0f);
    const XMVECTOR across = XMVectorSet(60.0f, 0.0f, 70.0f, 0.0f);

    // Dry, it is walked through: 60 m straight across.
    Game::WayField dry(arena);
    dry.LeadTo(place);
    Assert::IsTrue(dry.MetersFrom(across) < 70.0f);

    // With the sea in it the way leads around its end, which is a quarter as far again at the least.
    arena.SetSea(0.0f);
    Game::WayField wet(arena);
    wet.LeadTo(place);
    Assert::IsTrue(wet.MetersFrom(across) > 75.0f);
    Assert::IsTrue(wet.MetersFrom(across) < Game::WayField::NO_WAY);
  }

  TEST_METHOD(OverOpenGroundTheWayIsAboutTheStraightLine)
  {
    const Game::Arena arena = LevelArena();
    Game::WayField ways(arena);
    ways.LeadTo(At(100.3f, 100.7f));
    // Along the grid and its diagonals a way is at most a twelfth longer than the line.
    const float straightMeters = std::hypot(60.3f, 30.7f);
    const float wayMeters = ways.MetersFrom(At(40.0f, 70.0f));
    Assert::IsTrue(wayMeters >= straightMeters - 0.01f);
    Assert::IsTrue(wayMeters <= straightMeters * 1.09f);

    Walker walker(arena, 40.0f, 70.0f);
    Assert::IsTrue(walker.Follow(ways, 100.3f, 100.7f, 15 * Game::TICKS_PER_SECOND) < 0.5f);
  }

  TEST_METHOD(NothingIsKnownBeforeItLeadsAnywhere)
  {
    const Game::Arena arena = LevelArena();
    const Game::WayField ways(arena);
    Assert::AreEqual(Game::WayField::NO_WAY, ways.MetersFrom(At(40.0f, 70.0f)));
    Assert::AreEqual(0.0f, XMVectorGetX(XMVector3Length(ways.Toward(At(40.0f, 70.0f)))));
  }

  TEST_METHOD(AWallIsWalkedAround)
  {
    // A wall forty meters long, thin enough to stand between two lines of the grid.
    const Game::Arena arena = LevelArena({{.min = {80.0f, -0.5f, 100.4f}, .max = {120.0f, 3.0f, 101.6f}}});
    Game::WayField ways(arena);
    ways.LeadTo(At(100.0f, 110.0f));
    const float wayMeters = ways.MetersFrom(At(100.0f, 90.0f));
    // Around the nearer end: at least to the end of the wall and back.
    Assert::IsTrue(wayMeters > 2.0f * std::hypot(20.0f, 10.0f) - 1.0f);
    Assert::IsTrue(wayMeters < 60.0f);

    Walker walker(arena, 100.0f, 90.0f);
    Assert::IsTrue(walker.Follow(ways, 100.0f, 110.0f, 15 * Game::TICKS_PER_SECOND) < 0.5f);
  }

  TEST_METHOD(ATurnedWallIsWalkedAround)
  {
    // The same wall, forty meters long and 1.2 thick, turned an eighth of a circle about (100, 0, 100): it
    // runs from about (86, 114) to (114, 86), across the straight line between the two places.
    const Game::Arena arena =
      LevelArenaWithTurnedCover({{.centerMeters = {100.0f, 1.25f, 100.0f}, .halfMeters = {20.0f, 1.75f, 0.6f}, .yawRadians = XM_PIDIV4}});
    Game::WayField ways(arena);
    ways.LeadTo(At(110.0f, 110.0f));
    const float wayMeters = ways.MetersFrom(At(90.0f, 90.0f));
    // Straight through would be 28.3 m. Around either end is to the end of the wall and back.
    Assert::IsTrue(wayMeters > 2.0f * std::hypot(20.0f, std::hypot(10.0f, 10.0f)) - 1.0f);
    Assert::IsTrue(wayMeters < 60.0f);

    Walker walker(arena, 90.0f, 90.0f);
    Assert::IsTrue(walker.Follow(ways, 110.0f, 110.0f, 15 * Game::TICKS_PER_SECOND) < 0.5f);
  }

  TEST_METHOD(ATurnedWallThatIsNotTurnedIsTheSameAsAWall)
  {
    // Every corner within reach is as far by one as by the other.
    const Game::Arena straight = LevelArena({{.min = {80.0f, -0.5f, 100.4f}, .max = {120.0f, 3.0f, 101.6f}}});
    const Game::Arena turned =
      LevelArenaWithTurnedCover({{.centerMeters = {100.0f, 1.25f, 101.0f}, .halfMeters = {20.0f, 1.75f, 0.6f}, .yawRadians = 0.0f}});
    Game::WayField straightWays(straight);
    Game::WayField turnedWays(turned);
    straightWays.LeadTo(At(100.0f, 110.0f));
    turnedWays.LeadTo(At(100.0f, 110.0f));
    for (std::uint32_t sampleZ = 0; sampleZ <= FIELD.cellsZ; ++sampleZ)
    {
      for (std::uint32_t sampleX = 0; sampleX <= FIELD.cellsX; ++sampleX)
      {
        const XMVECTOR corner = At(static_cast<float>(sampleX) * FIELD.spacingMeters, static_cast<float>(sampleZ) * FIELD.spacingMeters);
        Assert::AreEqual(straightWays.MetersFrom(corner), turnedWays.MetersFrom(corner));
      }
    }
  }

  TEST_METHOD(ATurnedBoxLowEnoughToStepOntoIsNoWall)
  {
    const Game::Arena arena = LevelArenaWithTurnedCover(
      {{.centerMeters = {100.0f, 0.0f, 100.0f}, .halfMeters = {20.0f, Game::STEP_HEIGHT_METERS * 0.5f, 0.6f}, .yawRadians = XM_PIDIV4}});
    Game::WayField ways(arena);
    ways.LeadTo(At(110.0f, 110.0f));
    Assert::IsTrue(ways.MetersFrom(At(90.0f, 90.0f)) < 30.0f);
  }

  TEST_METHOD(OnTheDeployedLandscapeATrunkIsWalkedAroundInAFewSteps)
  {
    const std::optional<Game::Arena> land = Game::LoadLandscapeArena(LandscapeDirectory());
    if (!land.has_value())
    {
      Assert::Fail(L"The deployed landscape was refused.");
      return;
    }
    Game::WayField way(*land);
    // From one side of a trunk to the other, where both sides can be stood on: around it, and never the long
    // way around a wood whose trunks stand too near each other to pass between.
    constexpr float BESIDE_METERS = 2.0f;
    constexpr float AROUND_A_TRUNK_METERS = 9.0f;
    constexpr std::size_t EVERY = 6;
    std::size_t walkedAround = 0;
    std::size_t trees = 0;
    for (const Game::PlacedPlant& plant : land->Plants())
    {
      if (!Game::IsTree(plant.kind) || trees++ % EVERY != 0)
      {
        continue;
      }
      const float x = plant.placeMeters.x;
      const float z = plant.placeMeters.z;
      way.LeadTo(XMVectorSet(x, land->GroundMeters(x, z + BESIDE_METERS), z + BESIDE_METERS, 0.0f));
      const float meters = way.MetersFrom(XMVectorSet(x, land->GroundMeters(x, z - BESIDE_METERS), z - BESIDE_METERS, 0.0f));
      Assert::IsTrue(meters >= 2.0f * BESIDE_METERS - 0.5f, L"The way goes through a trunk.");
      Assert::IsTrue(meters <= AROUND_A_TRUNK_METERS, L"A trunk is not walked around in a few steps.");
      ++walkedAround;
    }
    Assert::IsTrue(walkedAround >= 20);
  }

  TEST_METHOD(ARidgeIsWalkedAroundAndNeverOnto)
  {
    const Game::Arena arena = RidgeArena(130.0f);
    Game::WayField ways(arena);
    ways.LeadTo(At(100.0f, 120.0f));
    const float wayMeters = ways.MetersFrom(At(100.0f, 80.0f));
    // Around the eastern end, by the grid's lines and diagonals.
    Assert::IsTrue(wayMeters > 2.0f * std::hypot(30.0f, 20.0f) - 1.0f);
    Assert::IsTrue(wayMeters < 96.0f);

    Walker walker(arena, 100.0f, 80.0f);
    Assert::IsTrue(walker.Follow(ways, 100.0f, 120.0f, 25 * Game::TICKS_PER_SECOND) < 0.5f);
    Assert::IsTrue(walker.highestMeters < 0.01f);
  }

  TEST_METHOD(AcrossARidgeFromEdgeToEdgeThereIsNoWay)
  {
    const Game::Arena arena = RidgeArena(1000.0f);
    Game::WayField ways(arena);
    ways.LeadTo(At(100.0f, 120.0f));
    Assert::AreEqual(Game::WayField::NO_WAY, ways.MetersFrom(At(100.0f, 80.0f)));
    Assert::AreEqual(0.0f, XMVectorGetX(XMVector3Length(ways.Toward(At(100.0f, 80.0f)))));
    Assert::IsTrue(ways.MetersFrom(At(100.0f, 140.0f)) < 22.0f);
  }

  TEST_METHOD(NoWayIsKnownFartherThanItsReach)
  {
    const Game::Arena arena = LevelArena();
    Game::WayField ways(arena);
    ways.LeadTo(At(10.0f, 10.0f));
    Assert::IsTrue(ways.MetersFrom(At(100.0f, 10.0f)) < Game::WayField::REACH_METERS);
    Assert::AreEqual(Game::WayField::NO_WAY, ways.MetersFrom(At(190.0f, 190.0f)));
  }

  TEST_METHOD(APlaceOnSteepGroundIsLedToFromTheNearestGroundThatIsNot)
  {
    const Game::Arena arena = RidgeArena(1000.0f);
    Game::WayField ways(arena);
    // Halfway up the northern face of the ridge.
    ways.LeadTo(At(100.0f, 103.0f));
    Assert::IsTrue(ways.MetersFrom(At(100.0f, 140.0f)) < 40.0f);
    Assert::AreEqual(Game::WayField::NO_WAY, ways.MetersFrom(At(100.0f, 80.0f)));

    // Whoever walks there stops at the foot of the face.
    Walker walker(arena, 100.0f, 140.0f);
    const float apartMeters = walker.Follow(ways, 100.0f, 103.0f, 15 * Game::TICKS_PER_SECOND);
    Assert::IsTrue(apartMeters < 8.0f);
    Assert::IsTrue(walker.highestMeters < 0.01f);
  }

  TEST_METHOD(OnASteepFaceWithNoWayTheWayIsDown)
  {
    const Game::Arena arena = RidgeArena(1000.0f);
    Game::WayField ways(arena);
    ways.LeadTo(At(100.0f, 140.0f));
    // On the northern face, which falls toward +Z.
    const XMVECTOR toward = ways.Toward(At(101.0f, 103.0f));
    Assert::AreEqual(1.0f, XMVectorGetZ(toward), 1.0e-3f);
  }

  TEST_METHOD(ASoldierThatCannotSeeItsTargetWalksTheWayToIt)
  {
    // A lane forty meters deep, closed at its southern end, with the target at that end and the soldier
    // south of it: going around on a curve ends against the lane's walls, and the way leads in.
    Game::Simulation simulation(LevelArena({{.min = {95.0f, -0.5f, 88.0f}, .max = {105.0f, 4.0f, 89.2f}},
                                            {.min = {95.0f, -0.5f, 88.0f}, .max = {96.2f, 4.0f, 128.0f}},
                                            {.min = {103.8f, -0.5f, 88.0f}, .max = {105.0f, 4.0f, 128.0f}}}));
    const Game::SoldierId target = simulation.Spawn(100.0f, 92.0f, 0.0f);
    const Game::SoldierId soldier = simulation.Spawn(100.0f, 60.0f, 0.0f);
    Game::SoldierAiTuning tuning;
    tuning.aimErrorRadians = 1.5f;
    Game::SoldierAi mind(tuning);
    Game::Random random(7);
    Game::WayField ways(simulation.World());
    ways.LeadTo(XMLoadFloat3(&simulation.Find(target)->motion.feet));

    // Thirty seconds at the most.
    int ticksUntilSeen = -1;
    for (int tick = 0; tick < 900 && ticksUntilSeen < 0; ++tick)
    {
      simulation.Restore(target);
      simulation.Command(soldier, mind.Think(simulation.World(), *simulation.Find(soldier), simulation.Find(target), random, &ways));
      simulation.Step();
      if (mind.Mode() == Game::SoldierAiMode::Engage)
      {
        ticksUntilSeen = tick;
      }
    }
    Assert::IsTrue(ticksUntilSeen >= 0);
  }

  // The search hands corners out in rings by distance, not strictly nearest first. On open level ground
  // the shortest way over the grid is known exactly, so any corner settled too early would show here.
  TEST_METHOD(EveryCornerOfOpenGroundIsExactlyAsFarAsTheGridAllows)
  {
    const Game::Arena arena = LevelArena();
    Game::WayField ways(arena);
    ways.LeadTo(At(100.0f, 100.0f));

    const float diagonalExtra = std::sqrt(2.0f) - 1.0f;
    for (std::uint32_t cornerZ = 5; cornerZ <= 95; ++cornerZ)
    {
      for (std::uint32_t cornerX = 5; cornerX <= 95; ++cornerX)
      {
        const float xMeters = static_cast<float>(cornerX) * FIELD.spacingMeters;
        const float zMeters = static_cast<float>(cornerZ) * FIELD.spacingMeters;
        const float alongX = std::abs(xMeters - 100.0f);
        const float alongZ = std::abs(zMeters - 100.0f);
        const float expected = std::max(alongX, alongZ) + diagonalExtra * std::min(alongX, alongZ);
        if (expected <= Game::WayField::REACH_METERS - 1.0f)
        {
          Assert::AreEqual(expected, ways.MetersFrom(At(xMeters, zMeters)), 0.01f);
        }
      }
    }
  }
};

} // namespace GameLogicTests
