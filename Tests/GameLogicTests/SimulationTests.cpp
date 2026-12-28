#include "pch.h"

#include "Simulation.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <initializer_list>
#include <string>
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

float ApartMeters(const Game::Simulation& _simulation, Game::SoldierId _one, Game::SoldierId _other)
{
  const XMFLOAT3& one = _simulation.Find(_one)->motion.feet;
  const XMFLOAT3& other = _simulation.Find(_other)->motion.feet;
  return std::hypot(one.x - other.x, one.z - other.z);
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

// The rifle switch (Design/Evidence/G0/VD-02-rifle-switch.md): a target that stands still this far in front of the shooter, feet to feet.
constexpr float SWITCH_TARGET_METERS = 25.0f;
// Long enough for any of the kills, with room for tuning.
constexpr int SWITCH_LIMIT_TICKS = 600;

// The most bolts a script fires before it turns to slugs, for one that never does.
constexpr int NEVER_SWITCHES = SWITCH_LIMIT_TICKS;

// What became of one script. A tick here is counted from the step that fired the first shot, which is tick 0,
// and one that never came is -1.
struct RifleKill
{
  int boltsFired = 0;
  int slugsFired = 0;
  int boltHits = 0;
  int slugHits = 0;
  int lastBoltTick = -1;
  int firstSlugTick = -1;
  int breakTick = -1;
  int killTick = -1;
};

// How many hits to the body a full light frame takes: until its shield is gone, and after that.
struct HitsNeeded
{
  int onShield = 0;
  int onPlating = 0;
};

// Worked out from the constants and not by the simulation. What is left of the shot that breaks the shield goes on to the plating.
HitsNeeded HitsNeededBy(const Game::WeaponSpec& _onShield, const Game::WeaponSpec& _onPlating)
{
  // A shot that comes out even is one shot and not two for the sake of a rounding error.
  constexpr float ROUNDING_SHOTS = 1.0e-4f;
  const auto shieldScale = [](const Game::WeaponSpec& _spec)
  { return _spec.type == Game::DamageType::Energy ? Game::FAVORED_LAYER_SCALE : Game::OTHER_LAYER_SCALE; };
  const auto platingScale = [](const Game::WeaponSpec& _spec)
  { return _spec.type == Game::DamageType::Kinetic ? Game::FAVORED_LAYER_SCALE : Game::OTHER_LAYER_SCALE; };

  const float shotsOnShield = Game::LIGHT_SHIELD_POINTS / (_onShield.damagePoints * shieldScale(_onShield));
  const float wholeShots = std::ceil(shotsOnShield - ROUNDING_SHOTS);
  const float carriedPoints = std::max(wholeShots - shotsOnShield, 0.0f) * _onShield.damagePoints * platingScale(_onShield);
  const float platingLeft = std::max(Game::LIGHT_PLATING_POINTS - carriedPoints, 0.0f);
  const float shotsOnPlating = platingLeft / (_onPlating.damagePoints * platingScale(_onPlating));
  return {.onShield = static_cast<int>(wholeShots), .onPlating = static_cast<int>(std::ceil(shotsOnPlating - ROUNDING_SHOTS))};
}

// How many ticks after it is fired a shot reaches the near side of the target. A bolt first moves in the tick after it is fired.
int FlightTicks(const Game::WeaponSpec& _spec)
{
  if (_spec.boltMetersPerSecond <= 0.0f)
  {
    return 0;
  }
  const float metersPerTick = _spec.boltMetersPerSecond * Game::TICK_SECONDS;
  return static_cast<int>(std::ceil((SWITCH_TARGET_METERS - Game::CHARACTER_RADIUS_METERS) / metersPerTick));
}

// The tick at which one weapon alone kills, by the constants.
int KillTickBy(const Game::WeaponSpec& _spec)
{
  const HitsNeeded needed = HitsNeededBy(_spec, _spec);
  return (needed.onShield + needed.onPlating - 1) * _spec.ticksBetweenShots + FlightTicks(_spec);
}

// Hold the trigger on a light frame that stands still, with the pulse rifle for so many shots and the autorifle from the tick after the
// last of them. The command changes there, and the simulation says when the first slug leaves. Whatever would make the result
// something else than two default soldiers and hits to the body fails here.
RifleKill KillWithRifles(int _boltsBeforeSwitch)
{
  Game::Simulation simulation(LevelArena());
  const Game::SoldierId shooter = simulation.Spawn(100.0f, 100.0f, 0.0f);
  const Game::SoldierId target = simulation.Spawn(100.0f, 100.0f + SWITCH_TARGET_METERS, 0.0f);
  for (const Game::Soldier& soldier : simulation.Soldiers())
  {
    Assert::IsTrue(soldier.kind == Game::BodyKind::Soldier && soldier.motion.modules == 0 && !soldier.motion.carries);
    Assert::AreEqual(Game::LIGHT_SHIELD_POINTS, soldier.vitals.shieldPoints);
    Assert::AreEqual(Game::LIGHT_SHIELD_POINTS, soldier.vitals.fullShieldPoints);
    Assert::AreEqual(Game::LIGHT_PLATING_POINTS, soldier.vitals.platingPoints);
  }

  RifleKill kill;
  float shieldBefore = Game::LIGHT_SHIELD_POINTS;
  float platingBefore = Game::LIGHT_PLATING_POINTS;
  for (int tick = 0; tick < SWITCH_LIMIT_TICKS && kill.killTick < 0; ++tick)
  {
    const bool bolts = kill.boltsFired < _boltsBeforeSwitch;
    simulation.Command(shooter, Firing(bolts ? Game::WeaponKind::PulseRifle : Game::WeaponKind::Autorifle));
    simulation.Step();
    for (const Game::CombatEvent& event : simulation.Events())
    {
      const bool isBolt = event.weapon == Game::WeaponKind::PulseRifle;
      Assert::IsTrue(event.source == shooter);
      switch (event.kind)
      {
      case Game::CombatEventKind::Fired:
        ++(isBolt ? kill.boltsFired : kill.slugsFired);
        if (isBolt)
        {
          kill.lastBoltTick = tick;
        }
        else if (kill.firstSlugTick < 0)
        {
          kill.firstSlugTick = tick;
        }
        break;
      case Game::CombatEventKind::Hit:
        ++(isBolt ? kill.boltHits : kill.slugHits);
        Assert::IsTrue(event.target == target && !event.toHead);
        break;
      case Game::CombatEventKind::ShieldBroke:
        kill.breakTick = tick;
        break;
      case Game::CombatEventKind::Killed:
        kill.killTick = tick;
        break;
      }
    }
    Assert::IsTrue(kill.boltsFired + kill.slugsFired > 0, L"the first step fires the first shot");

    // Nothing comes back, nobody moves and no ability is used.
    const Game::Soldier* standing = simulation.Find(target);
    const Game::Soldier* firing = simulation.Find(shooter);
    Assert::IsTrue(standing->vitals.shieldPoints <= shieldBefore && standing->vitals.platingPoints <= platingBefore);
    Assert::IsTrue(kill.boltHits + kill.slugHits == 0 || standing->vitals.ticksSinceHit < Game::SHIELD_REFILL_DELAY_TICKS);
    Assert::IsTrue(standing->vitals.overchargeTicksLeft == 0 && firing->vitals.overchargeTicksLeft == 0);
    Assert::AreEqual(SWITCH_TARGET_METERS, ApartMeters(simulation, shooter, target));
    shieldBefore = standing->vitals.shieldPoints;
    platingBefore = standing->vitals.platingPoints;
  }
  Assert::IsTrue(kill.killTick >= 0 && kill.breakTick >= 0, L"the target falls");
  return kill;
}

void Report(const char* _name, const RifleKill& _kill)
{
  Logger::WriteMessage(
    std::format("{}: {} bolts and {} slugs fired, {} and {} hit; last bolt at tick {}, first slug at {}, shield broke at {}, "
                "killed at {} ({:.2f} s after the first shot)\n",
                _name, _kill.boltsFired, _kill.slugsFired, _kill.boltHits, _kill.slugHits, _kill.lastBoltTick, _kill.firstSlugTick,
                _kill.breakTick, _kill.killTick, static_cast<float>(_kill.killTick) * Game::TICK_SECONDS)
      .c_str());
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

  TEST_METHOD(SwitchingRiflesAtTheShieldIsTheFastestOfThreeKills)
  {
    // The ticks are reported and not asserted: they are a measurement of today's tuning, and tuning is meant to change.
    const HitsNeeded bolts = HitsNeededBy(Game::PULSE_RIFLE, Game::PULSE_RIFLE);
    const HitsNeeded slugs = HitsNeededBy(Game::AUTORIFLE, Game::AUTORIFLE);
    const HitsNeeded both = HitsNeededBy(Game::PULSE_RIFLE, Game::AUTORIFLE);
    const RifleKill pulse = KillWithRifles(NEVER_SWITCHES);
    const RifleKill autorifle = KillWithRifles(0);
    const RifleKill switched = KillWithRifles(both.onShield);
    Report("Pulse rifle only", pulse);
    Report("Autorifle only", autorifle);
    Report("Pulse rifle, then autorifle", switched);

    // The right weapon on each layer is the fastest way. Which weapon alone is the slower one is up to the constants.
    Assert::IsTrue(switched.killTick < autorifle.killTick && switched.killTick < pulse.killTick);
    Assert::AreEqual(KillTickBy(Game::AUTORIFLE) < KillTickBy(Game::PULSE_RIFLE), autorifle.killTick < pulse.killTick);
    Assert::AreEqual(bolts.onShield + bolts.onPlating, pulse.boltHits);
    Assert::AreEqual(0, pulse.slugsFired);
    Assert::AreEqual(slugs.onShield + slugs.onPlating, autorifle.slugHits);
    Assert::AreEqual(0, autorifle.boltsFired);
    Assert::AreEqual(both.onShield, switched.boltsFired);
    // Only while the last bolt lands before the first slug does each weapon meet its own layer and no other.
    if (switched.lastBoltTick + FlightTicks(Game::PULSE_RIFLE) <= switched.firstSlugTick)
    {
      Assert::AreEqual(both.onShield, switched.boltHits);
      Assert::AreEqual(both.onPlating, switched.slugHits);
    }
  }

  TEST_METHOD(EveryMomentToSwitchRiflesIsReported)
  {
    // Whether it pays to change over before the shield breaks, or costs much to be late, is read from the report.
    const int boltsAlone = KillWithRifles(NEVER_SWITCHES).boltHits;
    for (int boltsFirst = 0; boltsFirst < boltsAlone; ++boltsFirst)
    {
      const RifleKill kill = KillWithRifles(boltsFirst);
      Report(std::format("Switched after {} bolts", boltsFirst).c_str(), kill);
      Assert::AreEqual(boltsFirst, kill.boltsFired);
      Assert::IsTrue(kill.slugHits > 0);
    }
  }

  TEST_METHOD(AHitSaysWhetherItMetTheShield)
  {
    Game::Simulation simulation(LevelArena());
    const Game::SoldierId rifleman = simulation.Spawn(100.0f, 100.0f, 0.0f);
    (void)simulation.Spawn(100.0f, 130.0f, 0.0f);
    simulation.Command(rifleman, Firing(Game::WeaponKind::Autorifle));
    bool sawShield = false;
    bool sawPlating = false;
    bool platingBeforeBreak = false;
    bool broke = false;
    for (int step = 0; step < 400; ++step)
    {
      simulation.Step();
      for (const Game::CombatEvent& event : simulation.Events())
      {
        if (event.kind == Game::CombatEventKind::ShieldBroke)
        {
          broke = true;
        }
        else if (event.kind == Game::CombatEventKind::Hit)
        {
          sawShield = sawShield || event.onShield;
          sawPlating = sawPlating || !event.onShield;
          platingBeforeBreak = platingBeforeBreak || (!event.onShield && !broke);
        }
      }
    }
    Assert::IsTrue(sawShield && sawPlating && broke);
    Assert::IsFalse(platingBeforeBreak);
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

    // Thirty meters at 240 m/s is an eighth of a second: the bolt lands on the fourth step after the one it left on.
    Game::Simulation bolts(LevelArena());
    const Game::SoldierId pulser = bolts.Spawn(100.0f, 100.0f, 0.0f);
    (void)bolts.Spawn(100.0f, 130.0f, 0.0f);
    bolts.Command(pulser, Firing(Game::WeaponKind::PulseRifle));
    bolts.Step();
    Assert::AreEqual(1, CountEvents(bolts, Game::CombatEventKind::Fired));
    Assert::AreEqual(1, static_cast<int>(bolts.Bolts().size()));
    bolts.Command(pulser, {});
    for (int step = 0; step < 3; ++step)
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

  TEST_METHOD(WhoeverIsKilledInTheAirComesDown)
  {
    for (const Game::BodyKind kind : {Game::BodyKind::Runner, Game::BodyKind::Soldier})
    {
      // A wall a runner leaps onto, to have it in the air. A soldier jumps.
      Game::Simulation simulation(LevelArena({{.min = {90.0f, -0.5f, 120.0f}, .max = {110.0f, 2.0f, 124.0f}}}));
      const Game::SoldierId shooter = simulation.Spawn(100.0f, 90.0f, 0.0f);
      const Game::SoldierId target = simulation.Spawn(100.0f, 105.0f, 0.0f, kind);
      simulation.Restore(target, 0.01f);
      simulation.Command(target, {.move = {.forward = 1.0f, .buttons = Game::Button::JUMP}});
      int ticks = 0;
      while (simulation.Find(target)->motion.feet.y < 0.8f && ticks < 120)
      {
        simulation.Step();
        ++ticks;
      }
      const XMFLOAT3 feet = simulation.Find(target)->motion.feet;
      Assert::IsTrue(feet.y >= 0.8f && !simulation.Find(target)->motion.grounded);

      // At the middle of the body, from the shooter's shot origin.
      const float riseMeters = feet.y + 0.5f * Game::BodyHeightMeters(kind) - XMVectorGetY(Game::ShotOriginOf(*simulation.Find(shooter)));
      simulation.Command(shooter, Firing(Game::WeaponKind::Autorifle, std::atan2(riseMeters, feet.z - 90.0f)));
      simulation.Step();
      Assert::IsFalse(Game::IsAlive(simulation.Find(target)->vitals));
      Assert::IsTrue(simulation.Find(target)->motion.feet.y > 0.5f);

      simulation.Command(shooter, {});
      for (int step = 0; step < 90; ++step)
      {
        simulation.Step();
      }
      const Game::MotionState& landed = simulation.Find(target)->motion;
      Assert::IsTrue(landed.grounded);
      // On the ground, or on the wall if that is where its leap was going: never in between.
      Assert::AreEqual(landed.feet.z >= 120.0f ? 2.0f : 0.0f, landed.feet.y, 1.0e-4f);
    }
  }

  TEST_METHOD(ASlugAimedAtWhereTheTargetWasSeenLands)
  {
    // The target runs across the line of fire. The shooter aims at where it was six ticks ago, which is
    // what a player with 100 milliseconds of round trip and a drawing delay has on screen.
    constexpr float SEEN_TICKS_AGO = 6.5f;
    for (const bool rewound : {true, false})
    {
      Game::Simulation simulation(LevelArena());
      const Game::SoldierId shooter = simulation.Spawn(100.0f, 100.0f, 0.0f);
      const Game::SoldierId target = simulation.Spawn(90.0f, 130.0f, 0.0f);
      simulation.Command(target, {.move = {.right = 1.0f}});
      std::vector<XMFLOAT3> seen;
      for (int tick = 0; tick < 30; ++tick)
      {
        simulation.Step();
        seen.push_back(simulation.Find(target)->motion.feet);
      }
      // Where the target will have been, six and a half ticks before the step the shot is fired in.
      const XMVECTOR older = XMLoadFloat3(&seen[seen.size() - 7]);
      const XMVECTOR newer = XMLoadFloat3(&seen[seen.size() - 6]);
      const XMVECTOR aimAt = XMVectorAdd(XMVectorLerp(older, newer, 0.5f), XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f));
      const XMVECTOR from = Game::ShotOriginOf(*simulation.Find(shooter));
      const XMVECTOR toward = XMVector3Normalize(XMVectorSubtract(aimAt, from));
      Game::SoldierCommand command = Firing(Game::WeaponKind::Autorifle, std::asin(XMVectorGetY(toward)));
      command.move.yawRadians = std::atan2(XMVectorGetX(toward), XMVectorGetZ(toward));
      command.seenTicksAgo = rewound ? SEEN_TICKS_AGO : 0.0f;
      simulation.Command(shooter, command);
      simulation.Step();
      Assert::AreEqual(rewound ? 1 : 0, CountEvents(simulation, Game::CombatEventKind::Hit));
    }
  }

  TEST_METHOD(AShotLeavesAlongTheAimAndNotAlongTheFacing)
  {
    // The target stands half a meter aside of where the shooter faces, as it does for a camera at the shoulder.
    for (const bool aimed : {true, false})
    {
      Game::Simulation simulation(LevelArena());
      const Game::SoldierId shooter = simulation.Spawn(100.0f, 100.0f, 0.0f);
      simulation.Spawn(100.6f, 120.0f, 0.0f);
      Game::SoldierCommand command = Firing(Game::WeaponKind::Autorifle);
      command.aimYawOffsetRadians = aimed ? std::atan2(0.6f, 20.0f) : 0.0f;
      command.aimPitchOffsetRadians = aimed ? -0.02f : 0.0f;
      simulation.Command(shooter, command);
      simulation.Step();
      Assert::AreEqual(aimed ? 1 : 0, CountEvents(simulation, Game::CombatEventKind::Hit));
      for (const Game::CombatEvent& event : simulation.Events())
      {
        if (event.kind == Game::CombatEventKind::Fired)
        {
          // What the client is told is the way the shot went, for the tracer it draws.
          Assert::AreEqual(aimed ? 0.03f : 0.0f, event.direction.x, 1.0e-3f);
        }
      }
    }
  }

  TEST_METHOD(TheServerLooksBackNoFurtherThanItsLimit)
  {
    Game::Simulation simulation(LevelArena());
    const Game::SoldierId shooter = simulation.Spawn(100.0f, 100.0f, 0.0f);
    const Game::SoldierId target = simulation.Spawn(100.0f, 130.0f, 0.0f);
    for (int tick = 0; tick < 5; ++tick)
    {
      simulation.Step();
    }
    // The target stood in the line of fire a second ago, and has since run well out of it.
    simulation.Command(target, {.move = {.right = 1.0f}});
    for (int tick = 0; tick < 30; ++tick)
    {
      simulation.Step();
    }
    Game::SoldierCommand command = Firing(Game::WeaponKind::Autorifle);
    command.seenTicksAgo = 30.0f;
    simulation.Command(shooter, command);
    simulation.Step();
    Assert::AreEqual(0, CountEvents(simulation, Game::CombatEventKind::Hit));
  }

  TEST_METHOD(ABoltFliesThroughTheFightAsItsShooterSawIt)
  {
    // The target runs across the line of fire, 25 meters away. The shooter leads it by the bolt's flight
    // from where it sees the target, and what it sees is six ticks old. With the picture's age told to
    // the server the bolt lands; without it the target is a meter further on and the bolt passes behind.
    constexpr int SEEN_TICKS_AGO = 6;
    for (const bool rewound : {true, false})
    {
      Game::Simulation simulation(LevelArena());
      const Game::SoldierId shooter = simulation.Spawn(100.0f, 100.0f, 0.0f);
      const Game::SoldierId target = simulation.Spawn(90.0f, 125.0f, 0.0f);
      simulation.Command(target, {.move = {.right = 1.0f}});
      std::vector<XMFLOAT3> seen;
      for (int tick = 0; tick < 30; ++tick)
      {
        simulation.Step();
        seen.push_back(simulation.Find(target)->motion.feet);
      }
      // The shot is fired in the next step, so the picture six ticks before it is five entries back.
      const XMVECTOR seenFeet = XMLoadFloat3(&seen[seen.size() - SEEN_TICKS_AGO]);
      const XMVECTOR from = Game::ShotOriginOf(*simulation.Find(shooter));
      const float flightSeconds = XMVectorGetX(XMVector3Length(XMVectorSubtract(seenFeet, from))) / Game::PULSE_RIFLE.boltMetersPerSecond;
      const XMVECTOR aimAt = XMVectorAdd(seenFeet, XMVectorSet(Game::LIGHT_RUN_METERS_PER_SECOND * flightSeconds, 1.0f, 0.0f, 0.0f));
      const XMVECTOR toward = XMVector3Normalize(XMVectorSubtract(aimAt, from));
      Game::SoldierCommand command = Firing(Game::WeaponKind::PulseRifle, std::asin(XMVectorGetY(toward)));
      command.move.yawRadians = std::atan2(XMVectorGetX(toward), XMVectorGetZ(toward));
      command.seenTicksAgo = rewound ? static_cast<float>(SEEN_TICKS_AGO) : 0.0f;
      simulation.Command(shooter, command);
      simulation.Step();
      simulation.Command(shooter, {.move = command.move}); // one bolt
      int hits = CountEvents(simulation, Game::CombatEventKind::Hit);
      for (int tick = 0; tick < 20; ++tick)
      {
        simulation.Step();
        hits += CountEvents(simulation, Game::CombatEventKind::Hit);
      }
      Assert::AreEqual(rewound ? 1 : 0, hits);
    }
  }

  TEST_METHOD(ABoltDoesNotFindASoldierThatWasMovedAway)
  {
    Game::Simulation simulation(LevelArena());
    const Game::SoldierId shooter = simulation.Spawn(100.0f, 100.0f, 0.0f);
    const Game::SoldierId target = simulation.Spawn(100.0f, 103.0f, 0.0f);
    simulation.Step();
    // Out of the line of fire in one move. Nobody can be hit where it stood before it was placed, by a bolt either.
    simulation.Place(target, 110.0f, 103.0f);
    Game::SoldierCommand command = Firing(Game::WeaponKind::PulseRifle);
    command.seenTicksAgo = 1.0f;
    simulation.Command(shooter, command);
    int hits = 0;
    for (int tick = 0; tick < 20; ++tick)
    {
      simulation.Step();
      hits += CountEvents(simulation, Game::CombatEventKind::Hit);
    }
    Assert::AreEqual(0, hits);
  }

  TEST_METHOD(ARunnerIsOneLowBoxOfPlatingThatEitherWeaponFellsInEightHits)
  {
    for (const Game::WeaponKind weapon : {Game::WeaponKind::Autorifle, Game::WeaponKind::PulseRifle})
    {
      Game::Simulation simulation(LevelArena());
      const Game::SoldierId shooter = simulation.Spawn(100.0f, 100.0f, 0.0f);
      const Game::SoldierId runner = simulation.Spawn(100.0f, 110.0f, 0.0f, Game::BodyKind::Runner);
      Assert::AreEqual(0.0f, simulation.Find(runner)->vitals.shieldPoints, 0.0f);
      Assert::AreEqual(Game::RUNNER_PLATING_POINTS, simulation.Find(runner)->vitals.platingPoints, 0.0f);

      // A shot at the height a soldier's chest is at goes over it.
      simulation.Command(shooter, Firing(weapon));
      for (int tick = 0; tick < 30; ++tick)
      {
        simulation.Step();
        Assert::AreEqual(0, CountEvents(simulation, Game::CombatEventKind::Hit));
      }

      // Aimed down at the middle of it, 0.45 meters up: eight hits, none of them to a head, in the design's
      // 0.7 seconds for the autorifle and 1.2 for the pulse rifle.
      simulation.Command(shooter, Firing(weapon, std::atan2(0.45f - Game::SHOT_ORIGIN_HEIGHT_METERS, 10.0f)));
      int hits = 0;
      int ticks = 0;
      for (; ticks < 90 && Game::IsAlive(simulation.Find(runner)->vitals); ++ticks)
      {
        simulation.Step();
        for (const Game::CombatEvent& event : simulation.Events())
        {
          if (event.kind == Game::CombatEventKind::Hit)
          {
            ++hits;
            Assert::IsFalse(event.toHead);
            Assert::IsTrue(event.target == runner);
          }
          Assert::IsTrue(event.kind != Game::CombatEventKind::ShieldBroke);
        }
      }
      Assert::AreEqual(8, hits);
      Assert::AreEqual(weapon == Game::WeaponKind::Autorifle ? 0.7f : 1.2f, static_cast<float>(ticks) * Game::TICK_SECONDS, 0.12f);

      // It has no shield to come back, and it stands up with the part of its plating it is restored at.
      simulation.Restore(runner, 0.5f);
      for (int tick = 0; tick < 400; ++tick)
      {
        simulation.Step();
      }
      simulation.Command(shooter, {});
      Assert::AreEqual(0.0f, simulation.Find(runner)->vitals.shieldPoints, 0.0f);
    }
  }

  TEST_METHOD(ABlowReachesTwoMetersAndNoFurther)
  {
    for (const float apartMeters : {1.5f, 2.3f, 2.5f})
    {
      Game::Simulation simulation(LevelArena());
      const Game::SoldierId runner = simulation.Spawn(100.0f, 100.0f, 0.0f, Game::BodyKind::Runner);
      const Game::SoldierId target = simulation.Spawn(100.0f, 100.0f + apartMeters, 0.0f);
      simulation.Command(runner, Firing(Game::WeaponKind::Strike));
      simulation.Step();
      Assert::AreEqual(1, CountEvents(simulation, Game::CombatEventKind::Fired));
      // The reach is measured from the middle of the runner to the near side of the body it meets.
      const bool reaches = apartMeters - Game::CHARACTER_RADIUS_METERS <= Game::STRIKE.reachMeters;
      Assert::AreEqual(reaches ? 1 : 0, CountEvents(simulation, Game::CombatEventKind::Hit));
      Assert::AreEqual(Game::LIGHT_SHIELD_POINTS - (reaches ? 15.0f : 0.0f), simulation.Find(target)->vitals.shieldPoints, 1.0e-4f);
      // The blow leaves from the middle of the runner, and one follows another no sooner than a second later.
      Assert::AreEqual(Game::RUNNER_STRIKE_HEIGHT_METERS, simulation.Events().front().position.y, 1.0e-5f);
      int blows = 0;
      for (int tick = 0; tick < 60; ++tick)
      {
        simulation.Step();
        blows += CountEvents(simulation, Game::CombatEventKind::Fired);
      }
      Assert::AreEqual(2, blows);
    }
  }

  TEST_METHOD(APlacedSoldierStandsThereAndCannotBeShotWhereItWas)
  {
    Game::Simulation simulation(LevelArena());
    const Game::SoldierId shooter = simulation.Spawn(100.0f, 100.0f, 0.0f);
    const Game::SoldierId target = simulation.Spawn(100.0f, 120.0f, 0.0f);
    simulation.Command(target, {.move = {.forward = 1.0f, .buttons = Game::Button::JUMP}});
    for (int tick = 0; tick < 10; ++tick)
    {
      simulation.Step();
    }
    simulation.Command(target, {});
    simulation.Place(target, 140.0f, 100.0f);
    const Game::Soldier* placed = simulation.Find(target);
    Assert::AreEqual(140.0f, placed->motion.feet.x, 1.0e-4f);
    Assert::AreEqual(100.0f, placed->motion.feet.z, 1.0e-4f);
    Assert::AreEqual(0.0f, placed->motion.feet.y, 1.0e-4f); // on the floor, though it was in the air
    Assert::IsTrue(placed->motion.grounded);
    Assert::AreEqual(0.0f, XMVectorGetX(XMVector3Length(XMLoadFloat3(&placed->motion.velocity))), 0.0f);
    Assert::AreEqual(Game::LIGHT_SHIELD_POINTS, placed->vitals.shieldPoints, 0.0f);

    Game::SoldierCommand command = Firing(Game::WeaponKind::Autorifle);
    command.seenTicksAgo = 3.0f;
    simulation.Command(shooter, command);
    simulation.Step();
    Assert::AreEqual(0, CountEvents(simulation, Game::CombatEventKind::Hit));
    simulation.Place(999, 0.0f, 0.0f); // nobody: nothing happens
  }

  TEST_METHOD(TwoBodiesThatGiveWayAreShovedApartAtAPaceAndShareIt)
  {
    Game::Simulation simulation(LevelArena());
    const Game::SoldierId one = simulation.Spawn(100.0f, 100.0f, 0.0f, Game::BodyKind::Runner);
    const Game::SoldierId other = simulation.Spawn(100.4f, 100.0f, 0.0f, Game::BodyKind::Runner);
    simulation.SetGivesWay(one, true);
    simulation.SetGivesWay(other, true);

    simulation.Step();
    // Not at once: each has gone half of the most a tick allows.
    Assert::AreEqual(100.0f - 0.5f * Game::MOST_SHOVE_METERS_PER_TICK, simulation.Find(one)->motion.feet.x, 1.0e-4f);
    Assert::AreEqual(100.4f + 0.5f * Game::MOST_SHOVE_METERS_PER_TICK, simulation.Find(other)->motion.feet.x, 1.0e-4f);

    for (int tick = 0; tick < 10; ++tick)
    {
      simulation.Step();
    }
    // And then no further than the room the two take: two runners, 1.2 meters.
    Assert::AreEqual(2.0f * Game::RUNNER_HALF_WIDTH_METERS, ApartMeters(simulation, one, other), 1.0e-3f);
    Assert::AreEqual(100.2f, 0.5f * (simulation.Find(one)->motion.feet.x + simulation.Find(other)->motion.feet.x), 1.0e-3f);
  }

  TEST_METHOD(ABodyThatDoesNotGiveWayIsNeverMoved)
  {
    // A player's soldier is predicted by its owner from the ground alone: nobody shoves it, and two of them pass through each other.
    Game::Simulation simulation(LevelArena());
    const Game::SoldierId player = simulation.Spawn(100.0f, 100.0f, 0.0f);
    const Game::SoldierId second = simulation.Spawn(100.1f, 100.0f, 0.0f);
    const Game::SoldierId runner = simulation.Spawn(100.0f, 100.3f, 0.0f, Game::BodyKind::Runner);
    simulation.SetGivesWay(runner, true);
    for (int tick = 0; tick < 10; ++tick)
    {
      simulation.Step();
    }
    Assert::AreEqual(100.0f, simulation.Find(player)->motion.feet.x, 0.0f);
    Assert::AreEqual(100.0f, simulation.Find(player)->motion.feet.z, 0.0f);
    Assert::AreEqual(100.1f, simulation.Find(second)->motion.feet.x, 0.0f);
    // The runner went the whole way out of both.
    Assert::IsTrue(ApartMeters(simulation, player, runner) >= Game::CHARACTER_RADIUS_METERS + Game::RUNNER_HALF_WIDTH_METERS - 1.0e-3f);
    Assert::IsTrue(ApartMeters(simulation, second, runner) >= Game::CHARACTER_RADIUS_METERS + Game::RUNNER_HALF_WIDTH_METERS - 1.0e-3f);
  }

  TEST_METHOD(TwoOnOneSpotStillComeApart)
  {
    Game::Simulation simulation(LevelArena());
    const Game::SoldierId one = simulation.Spawn(100.0f, 100.0f, 0.0f);
    const Game::SoldierId other = simulation.Spawn(100.0f, 100.0f, 0.0f);
    simulation.SetGivesWay(one, true);
    simulation.SetGivesWay(other, true);
    for (int tick = 0; tick < 10; ++tick)
    {
      simulation.Step();
    }
    Assert::AreEqual(2.0f * Game::CHARACTER_RADIUS_METERS, ApartMeters(simulation, one, other), 1.0e-3f);
  }

  TEST_METHOD(TheFallenAreInNobodysWay)
  {
    Game::Simulation simulation(LevelArena());
    const Game::SoldierId fallen = simulation.Spawn(100.0f, 100.0f, 0.0f);
    const Game::SoldierId shooter = simulation.Spawn(100.0f, 80.0f, 0.0f);
    const Game::SoldierId walker = simulation.Spawn(120.0f, 100.0f, 0.0f);
    simulation.SetGivesWay(fallen, true);
    simulation.SetGivesWay(walker, true);
    simulation.Command(shooter, Firing(Game::WeaponKind::Autorifle));
    for (int tick = 0; tick < 600 && Game::IsAlive(simulation.Find(fallen)->vitals); ++tick)
    {
      simulation.Step();
    }
    Assert::IsFalse(Game::IsAlive(simulation.Find(fallen)->vitals));
    simulation.Command(shooter, {});

    simulation.Place(walker, 100.1f, 100.0f);
    for (int tick = 0; tick < 10; ++tick)
    {
      simulation.Step();
    }
    Assert::AreEqual(100.1f, simulation.Find(walker)->motion.feet.x, 1.0e-4f);
    Assert::AreEqual(100.0f, simulation.Find(fallen)->motion.feet.x, 1.0e-4f);
  }

  TEST_METHOD(OneAboveAnotherIsNotInItsWay)
  {
    // A runner goes up onto a block 2 meters high and stops near its far edge. A soldier then stands against that side, under it.
    Game::Simulation simulation(LevelArena({{.min = {98.0f, 0.0f, 98.0f}, .max = {102.0f, 2.0f, 102.0f}}}));
    const Game::SoldierId above = simulation.Spawn(90.0f, 100.0f, 0.0f, Game::BodyKind::Runner);
    const Game::SoldierId below = simulation.Spawn(120.0f, 100.0f, 0.0f);
    simulation.SetGivesWay(above, true);
    simulation.SetGivesWay(below, true);
    simulation.Command(above, {.move = {.forward = 0.3f, .yawRadians = XM_PIDIV2}});
    for (int tick = 0; tick < 600 && simulation.Find(above)->motion.feet.x < 101.7f; ++tick)
    {
      simulation.Step();
    }
    simulation.Command(above, {});
    for (int tick = 0; tick < 10; ++tick)
    {
      simulation.Step();
    }
    const XMFLOAT3 aboveFeet = simulation.Find(above)->motion.feet;
    Assert::AreEqual(2.0f, aboveFeet.y, 1.0e-3f);

    simulation.Place(below, 102.4f, 100.0f);
    const XMFLOAT3 belowFeet = simulation.Find(below)->motion.feet;
    Assert::IsTrue(ApartMeters(simulation, above, below) < Game::CHARACTER_RADIUS_METERS + Game::RUNNER_HALF_WIDTH_METERS);
    for (int tick = 0; tick < 10; ++tick)
    {
      simulation.Step();
    }
    Assert::AreEqual(belowFeet.x, simulation.Find(below)->motion.feet.x, 1.0e-4f);
    Assert::AreEqual(aboveFeet.x, simulation.Find(above)->motion.feet.x, 1.0e-4f);
  }

  TEST_METHOD(CoverStopsAShove)
  {
    // Two runners side by side against a block: the one beside it is not shoved onto it, and a soldier is not shoved into it.
    Game::Simulation simulation(LevelArena({{.min = {98.0f, 0.0f, 98.0f}, .max = {100.0f, 2.0f, 102.0f}}}));
    const Game::SoldierId atCover = simulation.Spawn(100.7f, 100.0f, 0.0f, Game::BodyKind::Runner);
    const Game::SoldierId beside = simulation.Spawn(101.0f, 100.0f, 0.0f, Game::BodyKind::Runner);
    const Game::SoldierId soldier = simulation.Spawn(100.4f, 110.0f, 0.0f);
    const Game::SoldierId pressing = simulation.Spawn(100.5f, 110.0f, 0.0f);
    simulation.Place(soldier, 100.4f, 101.0f);
    simulation.Place(pressing, 100.5f, 101.0f);
    for (const Game::SoldierId id : {atCover, beside, soldier, pressing})
    {
      simulation.SetGivesWay(id, true);
    }
    for (int tick = 0; tick < 20; ++tick)
    {
      simulation.Step();
    }
    Assert::AreEqual(0.0f, simulation.Find(atCover)->motion.feet.y, 1.0e-4f);
    Assert::IsTrue(simulation.Find(atCover)->motion.feet.x > 100.0f + Game::RUNNER_HALF_WIDTH_METERS);
    Assert::IsTrue(simulation.Find(soldier)->motion.feet.x >= 100.0f + Game::CHARACTER_RADIUS_METERS - 1.0e-3f);
    Assert::AreEqual(0.0f, simulation.Find(soldier)->motion.feet.y, 1.0e-4f);
  }

  TEST_METHOD(TheOverchargeFiresOnThePressForWhoeverOwnsOne)
  {
    Game::Simulation simulation(LevelArena());
    const Game::SoldierId rifleman = simulation.Spawn(100.0f, 100.0f, 0.0f);
    const Game::SoldierId owner = simulation.Spawn(100.0f, 130.0f, 0.0f);
    const Game::SoldierId other = simulation.Spawn(103.0f, 130.0f, 0.0f);
    simulation.SetModules(owner, Game::ModuleBit(Game::ModuleKind::Overcharge));
    // Both are shot at until the shield of each is well down.
    for (const Game::SoldierId target : {owner, other})
    {
      Game::SoldierCommand fire = Firing(Game::WeaponKind::Autorifle);
      fire.move.yawRadians = target == owner ? 0.0f : std::atan2(3.0f, 30.0f);
      simulation.Command(rifleman, fire);
      for (int step = 0; step < 600 && simulation.Find(target)->vitals.shieldPoints > 30.0f; ++step)
      {
        simulation.Step();
      }
      Assert::IsTrue(simulation.Find(target)->vitals.shieldPoints <= 30.0f);
    }
    simulation.Command(rifleman, {});
    for (int step = 0; step < 60; ++step)
    {
      simulation.Step(); // what is in flight lands
    }

    Game::SoldierCommand press;
    press.move.buttons = Game::Button::OVERCHARGE;
    const float ownerBefore = simulation.Find(owner)->vitals.shieldPoints;
    const float otherBefore = simulation.Find(other)->vitals.shieldPoints;
    simulation.Command(owner, press);
    simulation.Command(other, press);
    simulation.Step();
    Assert::AreEqual(ownerBefore + Game::LIGHT_SHIELD_POINTS * Game::OVERCHARGE_SHIELD_PART, simulation.Find(owner)->vitals.shieldPoints,
                     1.0e-3f);
    Assert::AreEqual(otherBefore, simulation.Find(other)->vitals.shieldPoints, 0.0f);
    Assert::IsTrue(simulation.Find(owner)->vitals.overchargeTicksLeft == Game::OVERCHARGE_COOLDOWN_TICKS - 1);
  }

  TEST_METHOD(ABodyKeepsItsModulesWhenItIsRestoredOrPlaced)
  {
    Game::Simulation simulation(LevelArena());
    const Game::SoldierId owner = simulation.Spawn(100.0f, 100.0f, 0.0f);
    simulation.SetModules(owner, 0xFF);
    Assert::IsTrue(simulation.Find(owner)->motion.modules == Game::EVERY_MODULE);
    simulation.Restore(owner);
    simulation.Place(owner, 120.0f, 120.0f);
    Assert::IsTrue(simulation.Find(owner)->motion.modules == Game::EVERY_MODULE);
  }

  TEST_METHOD(ABodyThatIsRemovedIsGoneAndTheRestStay)
  {
    Game::Simulation simulation(LevelArena());
    const Game::SoldierId first = simulation.Spawn(100.0f, 100.0f, 0.0f);
    const Game::SoldierId second = simulation.Spawn(110.0f, 100.0f, 0.0f);
    const Game::SoldierId third = simulation.Spawn(120.0f, 100.0f, 0.0f);
    simulation.Step();
    simulation.Remove(second);
    simulation.Remove(second); // and once more changes nothing
    simulation.Step();

    Assert::AreEqual(2, static_cast<int>(simulation.Soldiers().size()));
    Assert::IsNull(simulation.Find(second));
    Assert::AreEqual(100.0f, simulation.Find(first)->motion.feet.x, 1.0e-3f);
    Assert::AreEqual(120.0f, simulation.Find(third)->motion.feet.x, 1.0e-3f);
  }

  TEST_METHOD(ANumberIsNotGivenTwiceWhileItsBodyStands)
  {
    Game::Simulation simulation(LevelArena());
    const Game::SoldierId stays = simulation.Spawn(100.0f, 100.0f, 0.0f);
    // Bodies come and go until the numbers have come round once and more.
    for (int round = 0; round < 0x10010; ++round)
    {
      const Game::SoldierId comes = simulation.Spawn(110.0f, 100.0f, 0.0f);
      Assert::IsTrue(comes != 0 && comes != stays);
      simulation.Remove(comes);
    }
    Assert::AreEqual(1, static_cast<int>(simulation.Soldiers().size()));
    Assert::IsNotNull(simulation.Find(stays));
  }
};

} // namespace GameLogicTests
