#include "pch.h"

#include "FightTally.h"

#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

namespace
{

constexpr Game::SoldierId PLAYER = 1;
constexpr Game::SoldierId FOE = 2;
constexpr Game::SoldierId OTHER_FOE = 3;

Game::CombatEvent EventOf(Game::CombatEventKind _kind, Game::SoldierId _source, Game::SoldierId _target)
{
  Game::CombatEvent event;
  event.kind = _kind;
  event.source = _source;
  event.target = _target;
  return event;
}

} // namespace

TEST_CLASS(FightTallyTests)
{
public:
  TEST_METHOD(EachSidesShotsAndHitsAreCountedApart)
  {
    const std::vector<Game::CombatEvent> events{EventOf(Game::CombatEventKind::Fired, PLAYER, PLAYER),
                                                EventOf(Game::CombatEventKind::Fired, PLAYER, PLAYER),
                                                EventOf(Game::CombatEventKind::Hit, PLAYER, FOE),
                                                EventOf(Game::CombatEventKind::ShieldBroke, PLAYER, FOE),
                                                EventOf(Game::CombatEventKind::Killed, PLAYER, OTHER_FOE),
                                                EventOf(Game::CombatEventKind::Fired, FOE, FOE),
                                                EventOf(Game::CombatEventKind::Fired, OTHER_FOE, OTHER_FOE),
                                                EventOf(Game::CombatEventKind::Fired, FOE, FOE),
                                                EventOf(Game::CombatEventKind::Hit, FOE, PLAYER),
                                                EventOf(Game::CombatEventKind::Killed, FOE, PLAYER)};
    Game::FightTally tally;
    tally.Count(events, PLAYER);
    Assert::IsTrue(tally.playerShots == 2U && tally.playerHits == 1U && tally.playerKills == 1U);
    Assert::IsTrue(tally.enemyShots == 3U && tally.enemyHits == 1U);

    // It adds up over the steps of a run.
    tally.Count(events, PLAYER);
    Assert::IsTrue(tally.playerShots == 4U && tally.enemyHits == 2U);
  }

  TEST_METHOD(ThePlayersBoltsAreCountedApartFromItsSlugs)
  {
    std::vector<Game::CombatEvent> events{
      EventOf(Game::CombatEventKind::Fired, PLAYER, PLAYER), EventOf(Game::CombatEventKind::Fired, PLAYER, PLAYER),
      EventOf(Game::CombatEventKind::Fired, PLAYER, PLAYER), EventOf(Game::CombatEventKind::Hit, PLAYER, FOE),
      EventOf(Game::CombatEventKind::Hit, PLAYER, FOE),      EventOf(Game::CombatEventKind::Fired, FOE, FOE),
      EventOf(Game::CombatEventKind::Hit, FOE, PLAYER)};
    // Two bolts fired and one landed; the rest are slugs. The soldiers' bolts are not the player's.
    events[0].weapon = Game::WeaponKind::PulseRifle;
    events[1].weapon = Game::WeaponKind::PulseRifle;
    events[2].weapon = Game::WeaponKind::Autorifle;
    events[3].weapon = Game::WeaponKind::PulseRifle;
    events[4].weapon = Game::WeaponKind::Autorifle;
    Game::FightTally tally;
    tally.Count(events, PLAYER);
    Assert::IsTrue(tally.playerShots == 3U && tally.playerHits == 2U);
    Assert::IsTrue(tally.playerBoltShots == 2U && tally.playerBoltHits == 1U);
  }

  TEST_METHOD(ARunnersBlowsAreCountedApartFromTheSoldiersShots)
  {
    std::vector<Game::CombatEvent> events{
      EventOf(Game::CombatEventKind::Fired, FOE, FOE), EventOf(Game::CombatEventKind::Fired, OTHER_FOE, OTHER_FOE),
      EventOf(Game::CombatEventKind::Fired, OTHER_FOE, OTHER_FOE), EventOf(Game::CombatEventKind::Hit, OTHER_FOE, PLAYER),
      EventOf(Game::CombatEventKind::Hit, FOE, PLAYER)};
    // The other foe is a runner: two blows, one of which landed.
    events[1].weapon = Game::WeaponKind::Strike;
    events[2].weapon = Game::WeaponKind::Strike;
    events[3].weapon = Game::WeaponKind::Strike;
    Game::FightTally tally;
    tally.Count(events, PLAYER);
    Assert::IsTrue(tally.enemyShots == 1U && tally.enemyHits == 1U);
    Assert::IsTrue(tally.enemyBlows == 2U && tally.enemyBlowsLanded == 1U);
  }

  TEST_METHOD(ASoldierHitByAnotherSoldierIsNobodysHit)
  {
    // Friendly fire among the soldiers says nothing of how they shoot at the player.
    const std::vector<Game::CombatEvent> events{EventOf(Game::CombatEventKind::Hit, FOE, OTHER_FOE),
                                                EventOf(Game::CombatEventKind::Killed, FOE, OTHER_FOE)};
    Game::FightTally tally;
    tally.Count(events, PLAYER);
    Assert::IsTrue(tally.playerHits == 0U && tally.enemyHits == 0U && tally.playerKills == 0U);
  }
};

} // namespace GameAppTests
