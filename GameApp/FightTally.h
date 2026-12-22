#pragma once

#include "CombatEvent.h"

#include <cstdint>
#include <span>

namespace Game
{

/// What was fired and what landed in a run, counted from the events the server reported (ADR-023). It
/// says how well each side shot, which the wave reached and the deaths alone do not.
struct FightTally
{
  std::uint32_t playerShots = 0;
  std::uint32_t playerHits = 0; // of the player's shots, on any soldier
  // The same again for bolts alone. The rest are slugs: a bolt has to be led and a slug does not, so the
  // two say different things about the player's aim.
  std::uint32_t playerBoltShots = 0;
  std::uint32_t playerBoltHits = 0;
  std::uint32_t playerKills = 0; // soldiers the player felled
  std::uint32_t enemyShots = 0;
  std::uint32_t enemyHits = 0; // of the soldiers' shots, on the player
  // The runners' blows are counted apart from the soldiers' shots: how many of them land says whether
  // the player got out of the way, which is another thing than how well a soldier aims.
  std::uint32_t enemyBlows = 0;
  std::uint32_t enemyBlowsLanded = 0; // on the player

  /// Count one step's events. `_events` is `GameClient::Events()`, and `_own` is the player's soldier.
  constexpr void Count(std::span<const CombatEvent> _events, SoldierId _own) noexcept
  {
    for (const CombatEvent& event : _events)
    {
      const bool byPlayer = event.source == _own;
      const std::uint32_t bolt = byPlayer && event.weapon == WeaponKind::PulseRifle ? 1U : 0U;
      const bool blow = event.weapon == WeaponKind::Strike;
      switch (event.kind)
      {
      case CombatEventKind::Fired:
        ++(byPlayer ? playerShots : (blow ? enemyBlows : enemyShots));
        playerBoltShots += bolt;
        break;
      case CombatEventKind::Hit:
        if (byPlayer)
        {
          ++playerHits;
          playerBoltHits += bolt;
        }
        else if (event.target == _own)
        {
          ++(blow ? enemyBlowsLanded : enemyHits);
        }
        break;
      case CombatEventKind::Killed:
        playerKills += byPlayer && event.target != _own ? 1U : 0U;
        break;
      case CombatEventKind::ShieldBroke:
        break;
      }
    }
  }
};

} // namespace Game
