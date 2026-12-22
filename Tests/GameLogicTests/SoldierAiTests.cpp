#include "pch.h"

#include "SoldierAi.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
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

// A soldier that never misses by more than its own delay, and never lets go of the trigger: what it can
// do at its best, which the tests of its aim and its weapons measure.
Game::SoldierAiTuning SteadyHands()
{
  // From a hard soldier, which walks to its place and falls back when its shield breaks.
  Game::SoldierAiTuning tuning = Game::SoldierTuningFor(4);
  tuning.aimErrorRadians = 0.0f;
  tuning.reactionTicks = 9;
  tuning.restTicks = 0;
  return tuning;
}

// One AI soldier and the soldier it fights, which the test plays.
struct Duel
{
  explicit Duel(const Game::SoldierAiTuning& _tuning, float _apartMeters = 25.0f, std::vector<Game::Box> _cover = {})
    : simulation(LevelArena(std::move(_cover))),
      mind(_tuning),
      player(simulation.Spawn(100.0f, 100.0f, 0.0f)),
      soldier(simulation.Spawn(100.0f, 100.0f + _apartMeters, 3.14159265f))
  {
  }

  void Step()
  {
    simulation.Command(soldier, mind.Think(simulation.World(), Soldier(), simulation.Find(player), random));
    simulation.Step();
    for (const Game::CombatEvent& event : simulation.Events())
    {
      shotsFired += event.kind == Game::CombatEventKind::Fired && event.source == soldier ? 1 : 0;
      shotsLanded += event.kind == Game::CombatEventKind::Hit && event.source == soldier ? 1 : 0;
    }
  }

  // The player holds the trigger of the autorifle on the middle of the soldier, or lets go of it.
  void PlayerShoots(bool _fire)
  {
    const float lineX = Soldier().motion.feet.x - Player().motion.feet.x;
    const float lineZ = Soldier().motion.feet.z - Player().motion.feet.z;
    Game::SoldierCommand command = Player().command;
    command.weapon = Game::WeaponKind::Autorifle;
    command.move.yawRadians = std::atan2(lineX, lineZ);
    command.move.pitchRadians = std::atan2(-0.4f, std::hypot(lineX, lineZ));
    command.move.buttons = _fire ? Game::Button::FIRE : std::uint8_t{0};
    simulation.Command(player, command);
  }

  [[nodiscard]] const Game::Soldier& Player() const
  {
    return *simulation.Find(player);
  }
  [[nodiscard]] const Game::Soldier& Soldier() const
  {
    return *simulation.Find(soldier);
  }
  [[nodiscard]] float ApartMeters() const
  {
    return std::hypot(Soldier().motion.feet.x - Player().motion.feet.x, Soldier().motion.feet.z - Player().motion.feet.z);
  }

  Game::Simulation simulation;
  Game::SoldierAi mind;
  Game::Random random{7};
  Game::SoldierId player;
  Game::SoldierId soldier;
  int shotsFired = 0;
  int shotsLanded = 0;
};

// What part of the soldier's shots land in ten seconds on a player that runs across its line of fire,
// turning round every `_ticksPerLeg` ticks. The player comes back each time it is killed.
float PartLandedOnARunner(int _ticksPerLeg)
{
  Duel duel(SteadyHands());
  for (int tick = 0; tick < 300; ++tick)
  {
    const float side = (tick / _ticksPerLeg) % 2 == 0 ? 1.0f : -1.0f;
    duel.simulation.Command(duel.player, {.move = {.right = side}});
    if (!Game::IsAlive(duel.Player().vitals))
    {
      duel.simulation.Restore(duel.player);
    }
    duel.Step();
  }
  return static_cast<float>(duel.shotsLanded) / static_cast<float>(duel.shotsFired);
}

} // namespace

TEST_CLASS(SoldierAiTests)
{
public:
  TEST_METHOD(ItStandsStillWithNobodyToFight)
  {
    Game::Simulation simulation(LevelArena());
    const Game::SoldierId soldier = simulation.Spawn(100.0f, 100.0f, 1.0f);
    Game::SoldierAi mind;
    Game::Random random(1);
    const Game::SoldierCommand command = mind.Think(simulation.World(), *simulation.Find(soldier), nullptr, random);
    Assert::IsTrue(mind.Mode() == Game::SoldierAiMode::Idle);
    Assert::AreEqual(0, static_cast<int>(command.move.buttons));
    Assert::AreEqual(0.0f, command.move.forward, 1.0e-6f);
    Assert::AreEqual(0.0f, command.move.right, 1.0e-6f);
    Assert::AreEqual(1.0f, command.move.yawRadians, 1.0e-6f);
  }

  TEST_METHOD(ItMovesToItsPlaceAtFightingDistance)
  {
    // It starts 55 meters out and closes to its ring of 25, give or take the meter that counts as there.
    Duel duel(SteadyHands(), 55.0f);
    for (int tick = 0; tick < 300; ++tick)
    {
      duel.simulation.Restore(duel.player); // the player is kept alive: this is about the walking
      duel.Step();
    }
    Assert::AreEqual(25.0f, duel.ApartMeters(), 2.0f);
    Assert::IsTrue(duel.mind.Mode() == Game::SoldierAiMode::Engage);
  }

  TEST_METHOD(ItHoldsItsFirstShotForItsReactionDelay)
  {
    Game::SoldierAiTuning tuning = SteadyHands();
    tuning.reactionTicks = 12;
    Duel duel(tuning);
    for (int tick = 1; tick < 12; ++tick)
    {
      duel.Step();
      Assert::AreEqual(0, duel.shotsFired);
    }
    duel.Step();
    Assert::AreEqual(1, duel.shotsFired);
  }

  TEST_METHOD(ItHitsAStandingTargetWithEveryShotWhenItsAimIsTrue)
  {
    Duel duel(SteadyHands());
    for (int tick = 0; tick < 90; ++tick)
    {
      duel.Step();
    }
    // The last bolts are still in the air.
    Assert::IsTrue(duel.shotsFired >= 15);
    Assert::IsTrue(duel.shotsLanded >= duel.shotsFired - 2);
  }

  TEST_METHOD(ItFiresInBurstsAndRestsBetweenThem)
  {
    // Ten seconds of a soldier that sees its target all the while. A second on the trigger and half a
    // second to a second and a half off it: about half the shots of one that never lets go.
    Game::SoldierAiTuning tuning = SteadyHands();
    Duel always(tuning);
    tuning.burstTicks = 30;
    tuning.restTicks = 30;
    Duel bursts(tuning);
    int ticksWithoutAShot = 0;
    int longestGapTicks = 0;
    for (int tick = 0; tick < 300; ++tick)
    {
      always.simulation.Restore(always.player);
      always.Step();
      bursts.simulation.Restore(bursts.player);
      const int before = bursts.shotsFired;
      bursts.Step();
      ticksWithoutAShot = bursts.shotsFired > before ? 0 : ticksWithoutAShot + 1;
      longestGapTicks = tick > 30 ? std::max(longestGapTicks, ticksWithoutAShot) : 0;
    }
    Assert::IsTrue(bursts.shotsFired * 10 > always.shotsFired * 3);
    Assert::IsTrue(bursts.shotsFired * 10 < always.shotsFired * 7);
    // No rest is longer than one and a half times the tuning's, give or take the gap between two shots.
    Assert::IsTrue(longestGapTicks >= 15 && longestGapTicks <= 51);
  }

  TEST_METHOD(AimErrorMakesItMiss)
  {
    Game::SoldierAiTuning tuning;
    tuning.aimErrorRadians = 0.1f; // two and a half meters at this distance
    tuning.restTicks = 0;
    Duel duel(tuning);
    for (int tick = 0; tick < 300; ++tick)
    {
      duel.simulation.Restore(duel.player);
      duel.Step();
    }
    Assert::IsTrue(duel.shotsFired >= 40);
    Assert::IsTrue(duel.shotsLanded > 0);
    Assert::IsTrue(duel.shotsLanded * 2 < duel.shotsFired);
  }

  TEST_METHOD(ItLeadsARunnerAndIsDodgedByOneThatTurns)
  {
    // A player that runs one way is led and hit by nearly every shot. One that turns round every two thirds of
    // a second is not where the shots were sent, and that is what makes the fight a thing of movement. It
    // shakes off about half and not all of them, because a turn takes a third of a second at the light
    // frame's acceleration. 54 of 56 and 20 of 69 when this was written.
    const float onSteadyRunner = PartLandedOnARunner(1000);
    const float onTurningRunner = PartLandedOnARunner(20);
    Assert::IsTrue(onSteadyRunner > 0.9f);
    Assert::IsTrue(onTurningRunner < 0.7f);
    Assert::IsTrue(onTurningRunner > 0.2f);
  }

  TEST_METHOD(ItBreaksTheShieldWithBoltsAndThePlatingWithSlugs)
  {
    Duel duel(SteadyHands());
    bool shieldWasDown = false;
    int ticksWithoutAShot = 0;
    int longestGapTicks = 0;
    int tick = 0;
    for (; tick < 400 && Game::IsAlive(duel.Player().vitals); ++tick)
    {
      const int firedBefore = duel.shotsFired;
      duel.Step();
      ticksWithoutAShot = duel.shotsFired == firedBefore ? ticksWithoutAShot + 1 : 0;
      longestGapTicks = shieldWasDown ? std::max(longestGapTicks, ticksWithoutAShot) : 0;
      for (const Game::CombatEvent& event : duel.simulation.Events())
      {
        if (event.kind == Game::CombatEventKind::Fired && event.source == duel.soldier)
        {
          // A bolt still in the air may be what breaks the shield, so only a shot fired after it is down must be a slug.
          Assert::IsTrue(shieldWasDown ? event.weapon == Game::WeaponKind::Autorifle : event.weapon == Game::WeaponKind::PulseRifle);
        }
      }
      shieldWasDown = duel.Player().vitals.shieldPoints <= 0.0f;
    }
    Assert::IsFalse(Game::IsAlive(duel.Player().vitals));
    // A player that stands still and does nothing lasts three to five seconds against one soldier, the band
    // Design/03-mvp.md gives a duel. 3.8 s when this was written.
    Assert::IsTrue(tick >= 90 && tick <= 150);
    // Changing weapons cost it half a second.
    Assert::IsTrue(longestGapTicks >= 15);
  }

  TEST_METHOD(ItFallsBackWhenItsShieldBreaksAndThenFightsOn)
  {
    Duel duel(SteadyHands());
    int tick = 0;
    for (; tick < 300 && duel.Soldier().vitals.shieldPoints > 0.0f; ++tick)
    {
      duel.simulation.Restore(duel.player);
      duel.PlayerShoots(true);
      duel.Step();
    }
    Assert::IsTrue(duel.Soldier().vitals.shieldPoints <= 0.0f);
    duel.PlayerShoots(false);

    const float brokeAtMeters = duel.ApartMeters();
    duel.Step();
    Assert::IsTrue(duel.mind.Mode() == Game::SoldierAiMode::FallBack);
    // It dashes away first.
    Assert::IsTrue(duel.Soldier().motion.dashTicksLeft > 0);

    int ticksFallingBack = 1;
    while (duel.mind.Mode() == Game::SoldierAiMode::FallBack && ticksFallingBack < 300)
    {
      const int firedBefore = duel.shotsFired;
      duel.simulation.Restore(duel.player);
      duel.Step();
      ++ticksFallingBack;
      if (duel.mind.Mode() == Game::SoldierAiMode::FallBack)
      {
        Assert::AreEqual(firedBefore, duel.shotsFired);
      }
    }
    // Fifteen meters with a dash and a sprint is well inside the five seconds it allows itself.
    Assert::IsTrue(ticksFallingBack < 100);
    Assert::IsTrue(duel.ApartMeters() > brokeAtMeters + 10.0f);
    Assert::AreEqual(40.0f, duel.ApartMeters(), 2.0f);

    // From there it shoots again, and it does not run a second time for the same broken shield.
    const int firedBefore = duel.shotsFired;
    for (int more = 0; more < 60; ++more)
    {
      duel.simulation.Restore(duel.player);
      duel.Step();
      Assert::IsTrue(duel.mind.Mode() == Game::SoldierAiMode::Engage);
    }
    Assert::IsTrue(duel.shotsFired > firedBefore);
  }

  TEST_METHOD(ItGivesUpFallingBackWhenItTakesTooLong)
  {
    Game::SoldierAiTuning tuning = SteadyHands();
    tuning.fallBackMeters = 200.0f; // further than it can get
    tuning.fallBackMaxTicks = 20;
    Duel duel(tuning);
    for (int tick = 0; tick < 300 && duel.Soldier().vitals.shieldPoints > 0.0f; ++tick)
    {
      duel.simulation.Restore(duel.player);
      duel.PlayerShoots(true);
      duel.Step();
    }
    duel.PlayerShoots(false);
    for (int tick = 0; tick < 20; ++tick)
    {
      duel.Step();
      Assert::IsTrue(duel.mind.Mode() == Game::SoldierAiMode::FallBack);
    }
    duel.Step();
    Assert::IsTrue(duel.mind.Mode() == Game::SoldierAiMode::Engage);
  }

  TEST_METHOD(ItDoesNotShootAtWhatItCannotSeeAndWalksRoundCover)
  {
    // A wall four meters wide and taller than a soldier, square across the line between the two.
    Duel duel(SteadyHands(), 25.0f, {Game::Box{.min = {98.0f, -1.0f, 111.0f}, .max = {102.0f, 3.0f, 112.0f}}});
    duel.Step();
    Assert::IsTrue(duel.mind.Mode() == Game::SoldierAiMode::Advance);
    int ticksUntilSeen = 1;
    while (duel.mind.Mode() == Game::SoldierAiMode::Advance && ticksUntilSeen < 600)
    {
      duel.Step();
      ++ticksUntilSeen;
      if (duel.mind.Mode() == Game::SoldierAiMode::Advance)
      {
        Assert::AreEqual(0, duel.shotsFired);
      }
    }
    // It walked into the wall, stepped aside until it was clear of it, and saw the player. Two seconds to the
    // wall and under one along it: without the step aside it stands there.
    Assert::IsTrue(ticksUntilSeen < 120);
    Assert::IsTrue(duel.mind.Mode() == Game::SoldierAiMode::Engage);
    for (int tick = 0; tick < 60; ++tick)
    {
      duel.simulation.Restore(duel.player);
      duel.Step();
    }
    Assert::IsTrue(duel.shotsLanded > 0);
  }

  TEST_METHOD(TheSameSeedGivesTheSameFight)
  {
    Duel first{Game::SoldierAiTuning{}};
    Duel second{Game::SoldierAiTuning{}};
    for (int tick = 0; tick < 300; ++tick)
    {
      first.Step();
      second.Step();
    }
    Assert::IsTrue(first.Soldier().motion.feet.x == second.Soldier().motion.feet.x);
    Assert::IsTrue(first.Soldier().motion.feet.z == second.Soldier().motion.feet.z);
    Assert::AreEqual(first.shotsFired, second.shotsFired);
    Assert::AreEqual(first.shotsLanded, second.shotsLanded);
    Assert::IsTrue(first.shotsFired > 0);
  }

  TEST_METHOD(EachDifficultyIsHarderThanTheOneBelowIt)
  {
    // The tuning's own values are the default difficulty's, so that the two cannot drift apart.
    Assert::IsTrue(Game::SoldierTuningFor(Game::DEFAULT_DIFFICULTY) == Game::SoldierAiTuning{});
    for (std::uint8_t difficulty = Game::EASIEST_DIFFICULTY; difficulty < Game::HARDEST_DIFFICULTY; ++difficulty)
    {
      const Game::SoldierAiTuning easier = Game::SoldierTuningFor(difficulty);
      const Game::SoldierAiTuning harder = Game::SoldierTuningFor(static_cast<std::uint8_t>(difficulty + 1));
      Assert::IsTrue(harder.aimErrorRadians < easier.aimErrorRadians);
      Assert::IsTrue(harder.reactionTicks < easier.reactionTicks);
      Assert::IsTrue(harder.restTicks < easier.restTicks);
      Assert::IsTrue(harder.strength >= easier.strength);
      Assert::IsTrue(harder.repositionTicks <= easier.repositionTicks);
    }
    // A difficulty that does not exist is the nearest one that does.
    Assert::IsTrue(Game::SoldierTuningFor(0) == Game::SoldierTuningFor(Game::EASIEST_DIFFICULTY));
    Assert::IsTrue(Game::SoldierTuningFor(200) == Game::SoldierTuningFor(Game::HARDEST_DIFFICULTY));
    // The delay must fit the picture a soldier keeps, and the longest rest must fit its counter.
    Assert::IsTrue(Game::SoldierTuningFor(Game::EASIEST_DIFFICULTY).reactionTicks <= Game::SoldierAi::MAX_REACTION_TICKS);
    Assert::IsTrue(Game::SoldierTuningFor(Game::EASIEST_DIFFICULTY).restTicks <= 170);
  }

  TEST_METHOD(TheDefaultSoldierLandsFarFewerShotsThanAHardOne)
  {
    // On a player that stands still at fighting distance for twenty seconds. One shot in nine against
    // one in two when this was written.
    float partLanded[2] = {0.0f, 0.0f};
    int index = 0;
    for (const std::uint8_t difficulty : {Game::DEFAULT_DIFFICULTY, std::uint8_t{4}})
    {
      Duel duel(Game::SoldierTuningFor(difficulty));
      for (int tick = 0; tick < 600; ++tick)
      {
        duel.simulation.Restore(duel.player);
        duel.Step();
      }
      Assert::IsTrue(duel.shotsFired > 20);
      partLanded[index++] = static_cast<float>(duel.shotsLanded) / static_cast<float>(duel.shotsFired);
    }
    Assert::IsTrue(partLanded[0] < 0.25f);
    Assert::IsTrue(partLanded[1] > 0.35f);
  }

  TEST_METHOD(RetuningKeepsWhatItHasSeen)
  {
    // A soldier that is already shooting goes on shooting when its numbers change: it does not start its reaction delay again.
    Duel duel(SteadyHands());
    for (int tick = 0; tick < 30; ++tick)
    {
      duel.simulation.Restore(duel.player);
      duel.Step();
    }
    Assert::IsTrue(duel.shotsFired > 0);
    Game::SoldierAiTuning wild = SteadyHands();
    wild.aimErrorRadians = 1.5f;
    duel.mind.Retune(wild);
    const int firedBefore = duel.shotsFired;
    const int landedBefore = duel.shotsLanded;
    for (int tick = 0; tick < 60; ++tick)
    {
      duel.simulation.Restore(duel.player);
      duel.Step();
    }
    Assert::IsTrue(duel.shotsFired >= firedBefore + 8);
    // And it shoots by the new numbers: nearly all of these go wide.
    Assert::IsTrue(duel.shotsLanded - landedBefore < (duel.shotsFired - firedBefore) / 2);
  }

  TEST_METHOD(ItShootsAtWhatShowsOverALowWall)
  {
    // The player stands behind a wall that hides it to the chest. The soldier has a line to the head
    // and shoulders, so it fights: it does not walk up to the wall and stand there.
    Duel duel(SteadyHands(), 25.0f, {Game::Box{.min = {97.0f, 0.0f, 101.0f}, .max = {103.0f, 1.3f, 102.2f}}});
    for (int tick = 0; tick < 150; ++tick)
    {
      duel.simulation.Restore(duel.player);
      duel.Step();
      Assert::IsTrue(duel.mind.Mode() == Game::SoldierAiMode::Engage);
    }
    Assert::IsTrue(duel.shotsFired >= 20);
    Assert::IsTrue(duel.shotsLanded >= 10);
    // And it is on its way around the wall while it shoots, not holding its place.
    Assert::IsTrue(std::abs(duel.Soldier().motion.feet.x - 100.0f) > 5.0f);
    Assert::IsTrue(duel.ApartMeters() > 10.0f);
  }

  TEST_METHOD(ALowWallStillMakesThePlayerHarderToHit)
  {
    // The same soldier with the default aim, on a player in the open and on one behind the wall, which
    // it is kept from going around. One shot in eight against one in twenty-five when this was written.
    int landed[2] = {0, 0};
    for (const bool covered : {false, true})
    {
      std::vector<Game::Box> cover;
      if (covered)
      {
        cover.push_back({.min = {40.0f, 0.0f, 101.0f}, .max = {160.0f, 1.3f, 102.2f}});
      }
      Game::SoldierAiTuning tuning;
      tuning.restTicks = 0;
      Duel duel(tuning, 25.0f, std::move(cover));
      for (int tick = 0; tick < 900; ++tick)
      {
        duel.simulation.Restore(duel.player);
        duel.Step();
      }
      Assert::IsTrue(duel.shotsFired > 60);
      landed[covered ? 1 : 0] = duel.shotsLanded * 1000 / duel.shotsFired;
    }
    Assert::IsTrue(landed[1] > 0);
    Assert::IsTrue(landed[1] * 2 < landed[0]);
  }

  TEST_METHOD(ItGoesAroundCoverItCannotSeeOverOnTheSideItWasGiven)
  {
    // A wall taller than a soldier, twelve meters wide, right in front of the player. Walking straight
    // at the player ends against it. Each soldier goes around on its own side and comes to see the player.
    float cameRoundAtX[2] = {0.0f, 0.0f};
    int index = 0;
    for (const float flank : {1.0f, -1.0f})
    {
      Duel duel(SteadyHands(), 30.0f, {Game::Box{.min = {94.0f, 0.0f, 103.0f}, .max = {106.0f, 2.6f, 104.2f}}});
      duel.mind.SetFlank(flank);
      duel.Step();
      Assert::IsTrue(duel.mind.Mode() == Game::SoldierAiMode::Advance);
      int tick = 0;
      for (; tick < 600 && duel.mind.Mode() != Game::SoldierAiMode::Engage; ++tick)
      {
        duel.simulation.Restore(duel.player);
        duel.Step();
      }
      Assert::IsTrue(duel.mind.Mode() == Game::SoldierAiMode::Engage);
      Assert::IsTrue(tick < 300);
      cameRoundAtX[index++] = duel.Soldier().motion.feet.x - 100.0f;
    }
    Assert::IsTrue(cameRoundAtX[0] * cameRoundAtX[1] < 0.0f);
  }

  TEST_METHOD(ASoldierThatHoldsALowWallGoesBehindItAndFightsFromThere)
  {
    // A wall a meter high across the line to the player, five meters in front of the soldier.
    const Game::Box wall{.min = {97.0f, -0.5f, 119.0f}, .max = {103.0f, 1.0f, 120.2f}};
    Duel duel(Game::SoldierTuningFor(2), 25.0f, {wall});
    duel.mind.HoldCover(wall);
    for (int tick = 0; tick < 600; ++tick)
    {
      duel.Step();
      duel.simulation.Restore(duel.player);
    }
    // It is behind the wall as the player sees it, within a step of its back, and has not gone round it.
    Assert::IsTrue(duel.mind.HoldsCover());
    Assert::IsTrue(duel.Soldier().motion.feet.z > 120.2f + 0.5f && duel.Soldier().motion.feet.z < 120.2f + 2.0f);
    Assert::IsTrue(duel.Soldier().motion.feet.x > 96.5f && duel.Soldier().motion.feet.x < 103.5f);
    // And it fought from there: over a wall that low it sees the player.
    Assert::IsTrue(duel.shotsFired > 0);
  }

  TEST_METHOD(ASoldierThatHoldsABuildingStepsOutToShootAndBackToRest)
  {
    const Game::Box building{.min = {98.0f, -0.5f, 116.0f}, .max = {102.0f, 3.0f, 120.0f}};
    Duel duel(Game::SoldierTuningFor(2), 25.0f, {building});
    duel.mind.HoldCover(building);
    int ticksResting = 0;
    int ticksRestingOutOfSight = 0;
    float furthestMeters = 0.0f;
    for (int tick = 0; tick < 900; ++tick)
    {
      duel.Step();
      duel.simulation.Restore(duel.player);
      const float x = duel.Soldier().motion.feet.x;
      const float z = duel.Soldier().motion.feet.z;
      // Once it has walked to the building from where it started.
      furthestMeters = tick < 60 ? 0.0f : std::max(furthestMeters, std::hypot(x - 100.0f, z - 118.0f));
      if (duel.mind.IsResting())
      {
        ++ticksResting;
        // In the shadow of the building: straight behind it as the player at (100, 100) sees it.
        ticksRestingOutOfSight += x > 98.3f && x < 101.7f && z > 120.0f ? 1 : 0;
      }
    }
    Assert::IsTrue(duel.mind.HoldsCover());
    Assert::IsTrue(duel.shotsFired > 0);
    // It never left the building: its middle is never more than its half diagonal and two steps away.
    Assert::IsTrue(furthestMeters < 6.5f);
    // It rested between bursts, and spent most of that time where the player has no line to it.
    Assert::IsTrue(ticksResting > 60);
    Assert::IsTrue(ticksRestingOutOfSight * 2 > ticksResting);
  }

  TEST_METHOD(ASoldierGivesItsCoverUpWhenANearTargetStaysOutOfSight)
  {
    // The soldier's own building, and a long wall that hides the player from every side of it.
    const Game::Box building{.min = {98.0f, -0.5f, 116.0f}, .max = {102.0f, 3.0f, 120.0f}};
    const Game::Box screen{.min = {80.0f, -0.5f, 104.0f}, .max = {120.0f, 4.0f, 105.0f}};
    Duel duel(Game::SoldierTuningFor(2), 25.0f, {building, screen});
    duel.mind.HoldCover(building);
    for (int tick = 0; tick < 150; ++tick)
    {
      duel.Step();
    }
    Assert::IsTrue(duel.mind.HoldsCover());
    for (int tick = 0; tick < 300; ++tick)
    {
      duel.Step();
    }
    // After that it goes looking, as a soldier without a post does.
    Assert::IsFalse(duel.mind.HoldsCover());
  }
};

} // namespace GameLogicTests
