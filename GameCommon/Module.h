#pragma once

#include "Tuning.h"

#include <array>
#include <cstdint>

namespace Game
{

// The modules a player buys at the hub's terminal (ADR-045; Design/04-first-outing.md, section 6, and
// Design/02-combat-and-arena.md, section 5). The dash is a module too, and is owned from the start.

/// A module that is bought.
enum class ModuleKind : std::uint8_t
{
  Overcharge, // restores part of the shield at once, and then is not ready for a while
  JumpJet     // a burst straight up, paid for in energy
};

inline constexpr std::array<ModuleKind, 2> MODULES_FOR_SALE = {ModuleKind::Overcharge, ModuleKind::JumpJet};

/// The modules somebody owns, as bits: `ModuleBit` of each.
using ModuleSet = std::uint8_t;

[[nodiscard]] constexpr ModuleSet ModuleBit(ModuleKind _kind) noexcept
{
  return static_cast<ModuleSet>(1U << static_cast<unsigned>(_kind));
}
[[nodiscard]] constexpr bool Owns(ModuleSet _modules, ModuleKind _kind) noexcept
{
  return (_modules & ModuleBit(_kind)) != 0;
}
/// Every module there is to own. Bits beyond these mean nothing and are dropped wherever a set is read.
inline constexpr ModuleSet EVERY_MODULE = static_cast<ModuleSet>(ModuleBit(ModuleKind::Overcharge) | ModuleBit(ModuleKind::JumpJet));

/// What a module costs. An order pays 100 for each point of its strength, so the first is two or three
/// orders away and both are about six (Design/04-first-outing.md, section 6).
inline constexpr std::uint32_t OVERCHARGE_PRICE = 400;
inline constexpr std::uint32_t JUMP_JET_PRICE = 800;
[[nodiscard]] constexpr std::uint32_t PriceOf(ModuleKind _kind) noexcept
{
  return _kind == ModuleKind::Overcharge ? OVERCHARGE_PRICE : JUMP_JET_PRICE;
}

// A jump jet lifts about five meters for 50 energy (Design/02-combat-and-arena.md, section 3): the
// speed upward that tops out five meters up under the world's gravity.
inline constexpr float JUMP_JET_ENERGY_POINTS = 50.0f;
inline constexpr float JUMP_JET_LIFT_METERS = 5.0f;
inline constexpr float JUMP_JET_METERS_PER_SECOND = 9.9045f; // the square root of 2 x 9.81 x 5

// An overcharge gives back half of a full shield at once, and is ready again after twenty seconds.
// The design says "part of the shield" and "a long cooldown"; both numbers are starting values.
inline constexpr float OVERCHARGE_SHIELD_PART = 0.5f;
inline constexpr std::uint16_t OVERCHARGE_COOLDOWN_TICKS = 20 * TICKS_PER_SECOND;

} // namespace Game
