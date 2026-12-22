#pragma once

#include <DirectXMath.h>

#include "Box.h"
#include "SoldierShape.h"
#include "Tuning.h"
#include "Vitals.h"

#include <cstdint>
#include <optional>

namespace Game
{

/// What kind of body a combatant has (ADR-031). A kind is its hit volume, where its shots start, and
/// what it stands up with; how it moves and what it decides are the server's alone. The player and the
/// AI soldiers are `Soldier`.
enum class BodyKind : std::uint8_t
{
  Soldier,
  Runner // the first misprint: low, fast, and it fights at arm's length (Design/04-first-outing.md, section 3)
};

inline constexpr BodyKind LAST_BODY_KIND = BodyKind::Runner;

// The runner as shots meet it: one box, as wide as it is long, that does not turn. Its blow starts in the middle of it.
inline constexpr float RUNNER_STRIKE_HEIGHT_METERS = 0.6f;
inline constexpr DirectX::XMVECTORF32 RUNNER_MIN_FROM_FEET = {{{-RUNNER_HALF_WIDTH_METERS, 0.0f, -RUNNER_HALF_WIDTH_METERS, 0.0f}}};
inline constexpr DirectX::XMVECTORF32 RUNNER_MAX_FROM_FEET = {
  {{RUNNER_HALF_WIDTH_METERS, RUNNER_HEIGHT_METERS, RUNNER_HALF_WIDTH_METERS, 0.0f}}};
inline constexpr DirectX::XMVECTORF32 RUNNER_STRIKE_FROM_FEET = {{{0.0f, RUNNER_STRIKE_HEIGHT_METERS, 0.0f, 0.0f}}};

/// How much room a body of this kind takes among other bodies: a circle of this radius around its feet,
/// as high as `BodyHeightMeters`. Two bodies whose circles meet are in each other's way (ADR-035).
[[nodiscard]] constexpr float BodyRadiusMeters(BodyKind _kind) noexcept
{
  return _kind == BodyKind::Soldier ? CHARACTER_RADIUS_METERS : RUNNER_HALF_WIDTH_METERS;
}

[[nodiscard]] constexpr float BodyHeightMeters(BodyKind _kind) noexcept
{
  return _kind == BodyKind::Soldier ? CHARACTER_HEIGHT_METERS : RUNNER_HEIGHT_METERS;
}

/// The volume a hit on the body of this kind lands in, standing at a point.
[[nodiscard]] inline Box XM_CALLCONV BodyOf(BodyKind _kind, DirectX::FXMVECTOR _feet) noexcept
{
  if (_kind == BodyKind::Soldier)
  {
    return BodyAt(_feet);
  }
  Box box;
  DirectX::XMStoreFloat3(&box.min, DirectX::XMVectorAdd(_feet, RUNNER_MIN_FROM_FEET));
  DirectX::XMStoreFloat3(&box.max, DirectX::XMVectorAdd(_feet, RUNNER_MAX_FROM_FEET));
  return box;
}

/// The volume a hit to the head lands in, for a kind that has a head worth more than the rest of it.
[[nodiscard]] inline std::optional<Box> XM_CALLCONV HeadOf(BodyKind _kind, DirectX::FXMVECTOR _feet) noexcept
{
  if (_kind == BodyKind::Soldier)
  {
    return HeadAt(_feet);
  }
  return std::nullopt;
}

/// Where the shots, or the blows, of a body of this kind start.
[[nodiscard]] inline DirectX::XMVECTOR XM_CALLCONV ShotOriginOf(BodyKind _kind, DirectX::FXMVECTOR _feet) noexcept
{
  return _kind == BodyKind::Soldier ? ShotOriginAt(_feet) : DirectX::XMVectorAdd(_feet, RUNNER_STRIKE_FROM_FEET);
}

/// A body of this kind at `_strength` of what the kind is built with: 1 is the kind itself.
[[nodiscard]] constexpr Vitals VitalsOf(BodyKind _kind, float _strength) noexcept
{
  if (_kind == BodyKind::Soldier)
  {
    return VitalsOf(_strength);
  }
  return {.shieldPoints = 0.0f, .platingPoints = RUNNER_PLATING_POINTS * _strength, .fullShieldPoints = 0.0f};
}

} // namespace Game
