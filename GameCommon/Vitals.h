#pragma once

#include "Tuning.h"

#include <cstdint>

namespace Game
{

/// Bolts break shields and slugs break plating.
enum class DamageType : std::uint8_t
{
  Energy,
  Kinetic
};

/// What keeps a character alive: a shield that regenerates over plating that does not.
struct Vitals
{
  float shieldPoints = LIGHT_SHIELD_POINTS;
  float platingPoints = LIGHT_PLATING_POINTS;
  std::uint32_t ticksSinceHit = SHIELD_REFILL_DELAY_TICKS;
  // What the shield refills to. The light frame's, but for an AI soldier of the MVP that is built weaker (ADR-014).
  float fullShieldPoints = LIGHT_SHIELD_POINTS;
};

/// A character at full strength that has `_strength` of the light frame's shield and plating: 1 is the frame itself.
[[nodiscard]] constexpr Vitals VitalsOf(float _strength) noexcept
{
  return {.shieldPoints = LIGHT_SHIELD_POINTS * _strength,
          .platingPoints = LIGHT_PLATING_POINTS * _strength,
          .fullShieldPoints = LIGHT_SHIELD_POINTS * _strength};
}

/// What one hit did.
struct DamageResult
{
  float shieldPoints = 0.0f;
  float platingPoints = 0.0f;
  bool shieldBroke = false;
  bool killed = false;
};

[[nodiscard]] inline bool IsAlive(const Vitals& _vitals) noexcept
{
  return _vitals.platingPoints > 0.0f;
}

/// Take one hit. `_points` is the weapon's damage before the layer it lands on scales it. What the shield
/// does not absorb carries through to the plating, and only there does a hit to the head count for more.
DamageResult ApplyDamage(Vitals& _vitals, DamageType _type, float _points, bool _toHead) noexcept;

/// One tick without regard to hits: the shield refills once it has been left alone for long enough.
void StepVitals(Vitals& _vitals) noexcept;

} // namespace Game
