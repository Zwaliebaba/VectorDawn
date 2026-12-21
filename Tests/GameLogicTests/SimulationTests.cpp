#include "pch.h"

#include "Simulation.h"

#include <cmath>
#include <initializer_list>
#include <utility>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameLogicTests
{

namespace
{

Game::Arena LevelArena(std::vector<Game::Box> _cover = {})
{
  return {Game::Heightfield::Flat({.cellsX = 100, .cellsZ = 100, .spacingMeters = 2.0f}, 0.0f), std::move(_cover)};
}

Game::SoldierCommand Firing(Game::WeaponKind _weapon, float _pitchRadians = 0.0f)
{
  return {.move = {.pitchRadians = _pitchRadians, .buttons = Game::Button::FIRE}, .weapon = _weapon};
}

// The seconds it takes a shooter that never misses to kill a target standing 20 meters in front of it.
float SecondsToKill(Game::WeaponKind _first, Game::WeaponKind _second)
{
  Game::Simulation simulation(LevelArena());
  const Game::SoldierId shooter = simulation.Spawn(100.0f, 100.0f, 0.0f);
  const Game::SoldierId target = simulation.Spawn(100.0f, 120.0f, 0.0f);
  simulation.Command(shooter, Firing(_first));
  for (int tick = 1; tick <= 600; ++tick)
  {
    simulation.Step();
    const Game::Soldier* hit = simulation.Find(target);
    if (hit == nullptr || !Game::IsAlive(hit->vitals))
    {
      return static_cast<float>(tick) * Game::TICK_SECONDS;
    }
    if (hit->vitals.shieldPoints <= 0.0f)
    {
      simulation.Command(shooter, Firing(_second));
    }
  }
  return 1.0e9f;
}

int CountEvents(const Game::Simulation& _simulation, Game::CombatEventKind _kind)
{
  int count = 0;
  for (const Game::CombatEvent& event : _simulation.Events())
  {
    count += event.kind == _kind ? 1 : 0;
  }
  return count;
}

} // namespace

TEST_CLASS(SimulationTests)
{
public:
  TEST_METHOD(ADuelAtPerfectAccuracyLandsInTheDecidedBand)
  {
    // Design/02-combat-and-arena.md gives 3.6 s, 3.5 s and 3.2 s for the light frame; the band is three to five seconds.
    const float energyOnly = SecondsToKill(Game::WeaponKind::PulseRifle, Game::WeaponKind::PulseRifle);
    const float kineticOnly = SecondsToKill(Game::WeaponKind::Autorifle, Game::WeaponKind::Autorifle);
    const float energyThenKinetic = SecondsToKill(Game::WeaponKind::PulseRifle, Game::WeaponKind::Autorifle);
    Assert::IsTrue(energyOnly >= 3.0f && energyOnly <= 5.0f);
    Assert::IsTrue(kineticOnly >= 3.0f && kineticOnly <= 5.0f);
    Assert::AreEqual(3.6f, energyOnly, 0.35f);
    Assert::AreEqual(3.5f, kineticOnly, 0.35f);
    // The right weapon on each layer is the fastest way, before the half second a real switch costs.
    Assert::IsTrue(energyThenKinetic < energyOnly && energyThenKinetic < kineticOnly);
  }

  TEST_METHOD(ABoltTakesTimeToArriveAndASlugDoesNot)
  {
    Game::Simulation slugs(LevelArena());
    const Game::SoldierId rifleman = slugs.Spawn(100.0f, 100.0f, 0.0f);
    (void)slugs.Spawn(100.0f, 130.0f, 0.0f);
    slugs.Command(rifleman, Firing(Game::WeaponKind::Autorifle));
    slugs.Step();
    Assert::AreEqual(1, CountEvents(slugs, Game::CombatEventKind::Fired));
    Assert::AreEqual(1, CountEvents(slugs, Game::CombatEventKind::Hit));

    // Thirty meters at 120 m/s is a quarter of a second: the bolt lands on the eighth step after the one it left on.
    Game::Simulation bolts(LevelArena());
    const Game::SoldierId pulser = bolts.Spawn(100.0f, 100.0f, 0.0f);
    (void)bolts.Spawn(100.0f, 130.0f, 0.0f);
    bolts.Command(pulser, Firing(Game::WeaponKind::PulseRifle));
    bolts.Step();
    Assert::AreEqual(1, CountEvents(bolts, Game::CombatEventKind::Fired));
    Assert::AreEqual(1, static_cast<int>(bolts.Bolts().size()));
    bolts.Command(pulser, {});
    for (int step = 0; step < 7; ++step)
    {
      bolts.Step();
      Assert::AreEqual(0, CountEvents(bolts, Game::CombatEventKind::Hit));
    }
    bolts.Step();
    Assert::AreEqual(1, CountEvents(bolts, Game::CombatEventKind::Hit));
    Assert::IsTrue(bolts.Bolts().empty());
  }

  TEST_METHOD(ABoltCanBeSidesteppedAndDiesAtItsReach)
  {
    Game::Simulation simulation(LevelArena());
    const Game::SoldierId shooter = simulation.Spawn(100.0f, 100.0f, 0.0f);
    const Game::SoldierId target = simulation.Spawn(100.0f, 140.0f, 0.0f);
    simulation.Command(shooter, Firing(Game::WeaponKind::PulseRifle));
    simulation.Step();
    simulation.Command(shooter, {});
    // The target sprints across the line of fire while the bolt is on its way.
    simulation.Command(target, {.move = {.right = 1.0f, .buttons = Game::Button::SPRINT}});
    for (int step = 0; step < 30; ++step)
    {
      simulation.Step();
      Assert::AreEqual(0, CountEvents(simulation, Game::CombatEventKind::Hit));
    }
    Assert::IsTrue(simulation.Bolts().empty());
    const Game::Soldier* dodger = simulation.Find(target);
    Assert::IsTrue(dodger != nullptr && dodger->vitals.shieldPoints == Game::LIGHT_SHIELD_POINTS);
  }

  TEST_METHOD(CoverStopsBoltsAndSlugs)
  {
    for (const Game::WeaponKind weapon : {Game::WeaponKind::PulseRifle, Game::WeaponKind::Autorifle})
    {
      Game::Simulation simulation(LevelArena({Game::Box{.min = {98.0f, 0.0f, 110.0f}, .max = {102.0f, 2.5f, 111.0f}}}));
      const Game::SoldierId shooter = simulation.Spawn(100.0f, 100.0f, 0.0f);
      const Game::SoldierId target = simulation.Spawn(100.0f, 120.0f, 0.0f);
      simulation.Command(shooter, Firing(weapon));
      for (int step = 0; step < 60; ++step)
      {
        simulation.Step();
      }
      const Game::Soldier* covered = simulation.Find(target);
      Assert::IsTrue(covered != nullptr && covered->vitals.shieldPoints == Game::LIGHT_SHIELD_POINTS);
    }
  }

  TEST_METHOD(AShotToTheHeadIsReportedAndCountsOnPlating)
  {
    Game::Simulation simulation(LevelArena());
    const Game::SoldierId shooter = simulation.Spawn(100.0f, 100.0f, 0.0f);
    const Game::SoldierId target = simulation.Spawn(100.0f, 110.0f, 0.0f);
    // From 1.4 m up to the middle of a head at 1.67 m, ten meters away.
    const float pitchRadians = std::atan2(0.27f, 10.0f - Game::CHARACTER_RADIUS_METERS);
    simulation.Command(shooter, Firing(Game::WeaponKind::Autorifle, pitchRadians));
    bool sawHead = false;
    int steps = 0;
    while (steps < 600 && Game::IsAlive(simulation.Find(target)->vitals))
    {
      simulation.Step();
      ++steps;
      for (const Game::CombatEvent& event : simulation.Events())
      {
        sawHead = sawHead || (event.kind == Game::CombatEventKind::Hit && event.toHead);
        Assert::IsTrue(event.kind == Game::CombatEventKind::Fired || event.toHead);
      }
    }
    Assert::IsTrue(sawHead);
    Assert::AreEqual(1, CountEvents(simulation, Game::CombatEventKind::Killed));
    // Shield 90 at 4.5 a shot is 20 shots; plating 110 at 11.25 a shot is 10 more. Thirty shots, three ticks apart.
    Assert::AreEqual(88, steps);
  }

  TEST_METHOD(TheDeadDoNotActAndRestoreBringsThemBack)
  {
    Game::Simulation simulation(LevelArena());
    const Game::SoldierId shooter = simulation.Spawn(100.0f, 100.0f, 0.0f);
    const Game::SoldierId target = simulation.Spawn(100.0f, 110.0f, 3.14159265f);
    simulation.Command(shooter, Firing(Game::WeaponKind::Autorifle));
    simulation.Command(target, {.move = {.forward = 1.0f, .yawRadians = 0.0f}});
    for (int step = 0; step < 300; ++step)
    {
      simulation.Step();
    }
    const Game::Soldier* fallen = simulation.Find(target);
    Assert::IsTrue(fallen != nullptr && !Game::IsAlive(fallen->vitals));
    const float restedAtZ = fallen->motion.feet.z;
    simulation.Step();
    Assert::AreEqual(restedAtZ, simulation.Find(target)->motion.feet.z, 1.0e-6f);

    simulation.Command(shooter, {});
    simulation.Restore(target);
    simulation.Step();
    const Game::Soldier* back = simulation.Find(target);
    Assert::IsTrue(back != nullptr && Game::IsAlive(back->vitals));
    Assert::AreEqual(Game::LIGHT_SHIELD_POINTS, back->vitals.shieldPoints, 1.0e-4f);
    Assert::IsTrue(back->motion.feet.z > restedAtZ);
  }
};

} // namespace GameLogicTests
