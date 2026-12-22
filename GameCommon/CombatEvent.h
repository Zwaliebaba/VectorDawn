#pragma once

#include <DirectXMath.h>

#include "Weapon.h"

#include <cstdint>

namespace Game
{

using SoldierId = std::uint16_t;

enum class CombatEventKind : std::uint8_t
{
  Fired,
  Hit,
  ShieldBroke,
  Killed
};

/// Something that happened in one step of the fight and that a client has to see or hear. The server
/// produces them and the client plays them; bolts in flight are never sent, only that a weapon fired.
struct CombatEvent
{
  CombatEventKind kind = CombatEventKind::Fired;
  SoldierId source = 0; // who fired
  SoldierId target = 0; // who was hit; the source again for `Fired`
  WeaponKind weapon = WeaponKind::PulseRifle;
  DirectX::XMFLOAT3 position{};  // where the shot left from for `Fired`, the point of impact otherwise
  DirectX::XMFLOAT3 direction{}; // the way the shot travels
  bool toHead = false;
  bool onShield = false; // the shot met the shield before anything else; a client hears which layer it was
};

} // namespace Game
