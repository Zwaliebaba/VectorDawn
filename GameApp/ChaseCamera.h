#pragma once

#include <DirectXMath.h>

#include "Arena.h"
#include "Protocol.h"

#include <span>

namespace Game
{

// The third-person camera: behind the soldier and over its right shoulder (Design/02-combat-and-arena.md, section 7).
inline constexpr float CHASE_PIVOT_HEIGHT_METERS = 1.65f;
inline constexpr float CHASE_SHOULDER_METERS = 0.45f;
inline constexpr float CHASE_DISTANCE_METERS = 3.2f;
// The camera stays this far in front of whatever is behind it, and never comes closer to its pivot than the second.
inline constexpr float CHASE_CLEARANCE_METERS = 0.2f;
inline constexpr float CHASE_NEAREST_METERS = 0.3f;
// Where the crosshair points when nothing is under it.
inline constexpr float AIM_FAR_METERS = 150.0f;

/// Where the chase camera is and where it looks. The angles are the player's own: the camera looks the way the soldier faces.
struct ChaseView
{
  DirectX::XMFLOAT3 eyeMeters{};
  DirectX::XMFLOAT3 pivotMeters{}; // the point beside the soldier's head that the camera swings around
  float yawRadians = 0.0f;
  float pitchRadians = 0.0f;
};

/// Put the camera behind a soldier that stands at `_feet` and looks along a yaw and a pitch. The ground
/// and the cover push it in toward the soldier, so that it never looks through them from behind.
[[nodiscard]] ChaseView XM_CALLCONV PlaceChaseCamera(const Arena& _arena, DirectX::FXMVECTOR _feet, float _yawRadians,
                                                     float _pitchRadians) noexcept;

/// What the crosshair is on, and how a shot gets there.
struct CrosshairAim
{
  DirectX::XMFLOAT3 pointMeters{}; // the first thing on the line from the camera through the middle of the screen
  float yawOffsetRadians = 0.0f;   // from where the soldier faces to that point, seen from where its shots start
  float pitchOffsetRadians = 0.0f;
  bool onSoldier = false;
};

/// Find what is under the crosshair and the aim that sends a shot to it. The camera is not where the
/// weapon is, so a shot along the camera's own direction would pass the target by the camera's offset;
/// shots leave from the soldier toward the point the player is looking at instead (ADR-017).
/// Nothing between the camera and the soldier counts as under the crosshair.
[[nodiscard]] CrosshairAim XM_CALLCONV AimThroughCrosshair(const Arena& _arena, const ChaseView& _view, DirectX::FXMVECTOR _feet,
                                                           std::span<const SoldierView> _others) noexcept;

} // namespace Game
