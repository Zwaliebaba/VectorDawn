#include "pch.h"

#include "WayField.h"

#include "Motion.h"
#include "Simulation.h"
#include "SoldierAi.h"
#include "WaveDirector.h"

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

constexpr Game::Heightfield::Desc FIELD{.cellsX = 100, .cellsZ = 100, .spacingMeters = 2.0f};

Game::Arena LevelArena(std::vector<Game::Box> _cover = {})
{
  return {Game::Heightfield::Flat(FIELD, 0.0f), std::move(_cover)};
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

  TEST_METHOD(ASearchInPartsFindsWhatAWholeOneFinds)
  {
    const Game::Arena arena = LevelArena({{.min = {80.0f, -0.5f, 100.4f}, .max = {120.0f, 3.0f, 101.6f}}});
    Game::WayField whole(arena);
    whole.LeadTo(At(100.3f, 110.7f));
    Game::WayField parts(arena);
    parts.BeginLeadTo(At(100.3f, 110.7f));
    int calls = 1;
    while (!parts.Search(500))
    {
      ++calls;
    }
    // The ground has 101 corners a side, and all of them are within reach.
    Assert::AreEqual(21, calls);
    Assert::IsFalse(parts.IsSearching());
    for (int row = 0; row < 28; ++row)
    {
      for (int column = 0; column < 28; ++column)
      {
        const XMVECTOR feet = At(1.0f + 7.3f * static_cast<float>(column), 1.0f + 7.3f * static_cast<float>(row));
        Assert::AreEqual(whole.MetersFrom(feet), parts.MetersFrom(feet));
        Assert::IsTrue(XMVector3Equal(whole.Toward(feet), parts.Toward(feet)));
      }
    }
  }

  TEST_METHOD(UntilASearchIsDoneTheWaysLeadWhereTheyLed)
  {
    const Game::Arena arena = LevelArena();
    Game::WayField ways(arena);
    // Nothing was begun, so nothing is left to do.
    Assert::IsTrue(ways.Search(1));
    ways.LeadTo(At(40.0f, 40.0f));
    const float beforeMeters = ways.MetersFrom(At(100.0f, 100.0f));
    const XMVECTOR beforeToward = ways.Toward(At(100.0f, 100.0f));

    ways.BeginLeadTo(At(160.0f, 160.0f));
    Assert::IsTrue(ways.IsSearching());
    Assert::IsFalse(ways.Search(4000));
    Assert::AreEqual(beforeMeters, ways.MetersFrom(At(100.0f, 100.0f)));
    Assert::IsTrue(XMVector3Equal(beforeToward, ways.Toward(At(100.0f, 100.0f))));

    // A search that is begun again starts over, for the new place.
    ways.BeginLeadTo(At(100.0f, 160.0f));
    Assert::IsFalse(ways.Search(4000));
    Assert::AreEqual(beforeMeters, ways.MetersFrom(At(100.0f, 100.0f)));
    Assert::IsFalse(ways.Search(4000));
    Assert::IsTrue(ways.Search(4000));
    Assert::IsFalse(ways.IsSearching());
    Assert::AreEqual(60.0f, ways.MetersFrom(At(100.0f, 100.0f)), 0.01f);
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

  TEST_METHOD(ANewSoldierArrivesWhereItCanWalkFrom)
  {
    // The player stands thirty meters north of a ridge nobody crosses. Arriving anywhere around it at
    // forty-five meters would put a soldier in three behind the ridge or on it.
    Game::Simulation simulation(RidgeArena(1000.0f));
    const Game::SoldierId player = simulation.Spawn(100.0f, 130.0f, 0.0f);
    Game::WaveTuning tuning;
    tuning.soldier.aimErrorRadians = 1.5f;
    tuning.ticksBetweenWaves = 1;
    tuning.firstWaveSoldiers = 5;
    tuning.mixesRunners = false;
    for (std::uint64_t seed = 1; seed <= 8; ++seed)
    {
      tuning.seed = seed;
      Game::Simulation fight = simulation;
      Game::WaveDirector director(player, tuning);
      for (int tick = 0; tick < 3; ++tick)
      {
        director.Step(fight);
      }
      Assert::AreEqual(std::size_t{5}, director.Soldiers().size());
      for (const Game::SoldierId id : director.Soldiers())
      {
        Assert::IsTrue(fight.Find(id)->motion.feet.z > 106.0f);
      }
    }
  }
};

} // namespace GameLogicTests
