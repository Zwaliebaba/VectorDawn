#include "pch.h"

#include "Interest.h"

#include <cstddef>
#include <cstdint>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameLogicTests
{

namespace
{

// A kilometer of level ground, a viewer in the middle of it, and whoever a test stands around it.
struct Field
{
  Field()
    : simulation(Game::Arena(Game::Heightfield::Flat({.cellsX = 500, .cellsZ = 500, .spacingMeters = 2.0f}, 0.0f), {})),
      viewer(simulation.Spawn(500.0f, 500.0f, 0.0f))
  {
  }

  // A body this far east of the viewer.
  Game::SoldierId Stand(float _metersEast)
  {
    return simulation.Spawn(500.0f + _metersEast, 500.0f, 0.0f);
  }

  // Sort everybody as they stand now and decide whom the viewer is told of.
  void Look()
  {
    const std::vector<Game::Soldier>& bodies = simulation.Soldiers();
    grid.Clear();
    for (std::size_t index = 0; index < bodies.size(); ++index)
    {
      grid.Add(static_cast<std::uint32_t>(index), bodies[index].motion.feet.x, bodies[index].motion.feet.z);
    }
    grid.Close();
    interest.Update(grid, bodies, simulation.Find(viewer));
  }

  [[nodiscard]] std::vector<Game::SoldierId> Held() const
  {
    std::vector<Game::SoldierId> held;
    for (const Game::Interest::Held& body : interest.Bodies())
    {
      Assert::IsTrue(simulation.Soldiers()[body.index].id == body.id);
      held.push_back(body.id);
    }
    return held;
  }

  Game::Simulation simulation;
  Game::SoldierId viewer;
  Game::EntityGrid grid;
  Game::Interest interest;
};

} // namespace

TEST_CLASS(InterestTests)
{
public:
  TEST_METHOD(TheRuleIsThreeHundredMetersAndCoversEveryWeapon)
  {
    Assert::AreEqual(300.0f, Game::INTEREST_METERS, 0.0f);
    Assert::IsTrue(Game::INTEREST_LEAVE_METERS > Game::INTEREST_METERS);
    // Nobody can be shot by a body they were not told of.
    for (const Game::WeaponKind weapon : {Game::WeaponKind::PulseRifle, Game::WeaponKind::Autorifle, Game::WeaponKind::Strike})
    {
      Assert::IsTrue(Game::SpecOf(weapon).reachMeters * 2.0f <= Game::INTEREST_METERS);
    }
  }

  TEST_METHOD(AClientIsToldOfTheBodiesNearItTheNearestFirstAndNotOfItself)
  {
    Field field;
    const Game::SoldierId far = field.Stand(299.0f);
    const Game::SoldierId beyond = field.Stand(301.0f);
    const Game::SoldierId near = field.Stand(-5.0f);
    const Game::SoldierId middle = field.Stand(120.0f);
    field.Look();
    Assert::IsTrue(field.Held() == std::vector<Game::SoldierId>{near, middle, far});
    Assert::AreEqual(25.0f, field.interest.Bodies()[0].metersSquared, 1.0e-2f);
    (void)beyond;
  }

  TEST_METHOD(ABodyOnceToldOfStaysUntilItIsWellBeyondTheEdge)
  {
    Field field;
    const Game::SoldierId walker = field.Stand(310.0f);
    field.Look();
    Assert::IsTrue(field.Held().empty(), L"told of a body that came no nearer than 310 m");

    field.simulation.Place(walker, 500.0f + 295.0f, 500.0f);
    field.Look();
    Assert::IsTrue(field.Held() == std::vector<Game::SoldierId>{walker});

    // Back out to where it was not told of before: now it is, and it stays for as long as it stands there.
    field.simulation.Place(walker, 500.0f + 310.0f, 500.0f);
    field.Look();
    field.Look();
    Assert::IsTrue(field.Held() == std::vector<Game::SoldierId>{walker});

    field.simulation.Place(walker, 500.0f + 325.0f, 500.0f);
    field.Look();
    Assert::IsTrue(field.Held().empty());
    // And having left, it is not told of again at 310 m.
    field.simulation.Place(walker, 500.0f + 310.0f, 500.0f);
    field.Look();
    Assert::IsTrue(field.Held().empty());
  }

  TEST_METHOD(TwoAtTheSameDistanceComeInTheOrderOfTheirNumbers)
  {
    Field field;
    const Game::SoldierId east = field.Stand(50.0f);
    const Game::SoldierId west = field.Stand(-50.0f);
    field.Look();
    Assert::IsTrue(field.Held() == std::vector<Game::SoldierId>{east, west});
  }

  TEST_METHOD(AClientHearsWhatHappensNearItAndWhatHappensToItsOwnBody)
  {
    Field field;
    const Game::SoldierId other = field.Stand(10.0f);
    field.Look();
    const Game::CombatEvent near{
      .kind = Game::CombatEventKind::Fired, .source = other, .target = other, .position = {700.0f, 2.0f, 500.0f}};
    const Game::CombatEvent far{.kind = Game::CombatEventKind::Fired, .source = other, .target = other, .position = {900.0f, 2.0f, 500.0f}};
    Game::CombatEvent farButOwn = far;
    farButOwn.kind = Game::CombatEventKind::Hit;
    farButOwn.target = field.viewer;
    Game::CombatEvent farByOwn = far;
    farByOwn.source = field.viewer;
    Assert::IsTrue(field.interest.Hears(near));
    Assert::IsFalse(field.interest.Hears(far));
    Assert::IsTrue(field.interest.Hears(farButOwn));
    Assert::IsTrue(field.interest.Hears(farByOwn));
  }

  TEST_METHOD(AClientWithoutABodyIsToldOfNobodyAndHearsNothing)
  {
    Field field;
    const Game::SoldierId other = field.Stand(10.0f);
    Game::Interest interest;
    Assert::IsTrue(interest.Bodies().empty());
    interest.Update(field.grid, field.simulation.Soldiers(), nullptr);
    Assert::IsTrue(interest.Bodies().empty());
    Assert::IsFalse(
      interest.Hears({.kind = Game::CombatEventKind::Fired, .source = other, .target = other, .position = {500.0f, 0.0f, 500.0f}}));
  }
};

} // namespace GameLogicTests
