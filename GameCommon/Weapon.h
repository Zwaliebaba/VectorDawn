#pragma once

#include "Vitals.h"

#include <cstdint>

namespace Game
{

enum class WeaponKind : std::uint8_t
{
  PulseRifle,
  Autorifle,
  Strike // what a runner hits with. No player carries it, and the server takes it from no client
};

/// What a weapon does when its trigger is held. Both of the MVP's weapons deal 60 points a second before
/// the layer scales it, which is the reference the times to kill in the combat document are worked out from.
struct WeaponSpec
{
  DamageType type;
  float damagePoints;             // per shot, before the layer scales it
  std::uint8_t ticksBetweenShots; // the fire rate
  float boltMetersPerSecond;      // zero for a weapon that hits instantly
  float fullDamageMeters;         // an instant hit loses damage past this range
  float reachMeters;              // a bolt dies and a slug stops here
  float damageScaleAtReach;       // what is left of an instant hit at `reachMeters`
};

// The bolt's speed is a tunable of its own: it sets how far a runner has to be led and how well a bolt
// can be dodged. The combat document proposed 120 m/s; play showed that too slow to land on a soldier
// running across at 25 meters, and 240 halves the lead to about half a meter there.
inline constexpr WeaponSpec PULSE_RIFLE{.type = DamageType::Energy,
                                        .damagePoints = 10.0f,
                                        .ticksBetweenShots = 5,
                                        .boltMetersPerSecond = 240.0f,
                                        .fullDamageMeters = 60.0f,
                                        .reachMeters = 60.0f,
                                        .damageScaleAtReach = 1.0f};

inline constexpr WeaponSpec AUTORIFLE{.type = DamageType::Kinetic,
                                      .damagePoints = 6.0f,
                                      .ticksBetweenShots = 3,
                                      .boltMetersPerSecond = 0.0f,
                                      .fullDamageMeters = 40.0f,
                                      .reachMeters = 120.0f,
                                      .damageScaleAtReach = 0.4f};

// A runner's blow: an instant weapon with a reach of two meters, through the same test as every shot
// (Design/04-first-outing.md, section 3). The wind-up before it is the runner's own doing and not the weapon's.
inline constexpr WeaponSpec STRIKE{.type = DamageType::Kinetic,
                                   .damagePoints = 20.0f,
                                   .ticksBetweenShots = 30,
                                   .boltMetersPerSecond = 0.0f,
                                   .fullDamageMeters = 2.0f,
                                   .reachMeters = 2.0f,
                                   .damageScaleAtReach = 1.0f};

[[nodiscard]] constexpr const WeaponSpec& SpecOf(WeaponKind _kind) noexcept
{
  switch (_kind)
  {
  case WeaponKind::PulseRifle:
    return PULSE_RIFLE;
  case WeaponKind::Strike:
    return STRIKE;
  case WeaponKind::Autorifle:
    break;
  }
  return AUTORIFLE;
}

/// The damage of one shot that lands after traveling `_meters`.
[[nodiscard]] constexpr float DamageAt(const WeaponSpec& _spec, float _meters) noexcept
{
  if (_meters <= _spec.fullDamageMeters || _spec.reachMeters <= _spec.fullDamageMeters)
  {
    return _spec.damagePoints;
  }
  const float along = (_meters - _spec.fullDamageMeters) / (_spec.reachMeters - _spec.fullDamageMeters);
  const float scale = 1.0f + (_spec.damageScaleAtReach - 1.0f) * (along < 1.0f ? along : 1.0f);
  return _spec.damagePoints * scale;
}

} // namespace Game
