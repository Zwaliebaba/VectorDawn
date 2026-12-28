#pragma once

#include <DirectXMath.h>

#include "Arena.h"
#include "Protocol.h"
#include "Weapon.h"

#include <span>

namespace Game
{

// The third-person camera: behind the soldier and over its right shoulder (Design/02-combat-and-arena.md, section 7).
// The pivot is well above the soldier's head, so that looking level the camera looks over it: the head
// is some nine degrees below the crosshair, and what is aimed at stands above it and not behind it.
inline constexpr float CHASE_PIVOT_HEIGHT_METERS = 2.5f;
inline constexpr float CHASE_SHOULDER_METERS = 0.5f;
inline constexpr float CHASE_DISTANCE_METERS = 4.0f;
// What the rig may be set to while the game runs.
inline constexpr float CHASE_LOWEST_PIVOT_METERS = 1.2f;
inline constexpr float CHASE_HIGHEST_PIVOT_METERS = 3.0f;
inline constexpr float CHASE_WIDEST_SHOULDER_METERS = 1.5f;
inline constexpr float CHASE_SHORTEST_DISTANCE_METERS = 1.5f;
inline constexpr float CHASE_LONGEST_DISTANCE_METERS = 8.0f;
// The camera stays this far in front of whatever is behind it, and never comes closer to its pivot than the second.
inline constexpr float CHASE_CLEARANCE_METERS = 0.2f;
inline constexpr float CHASE_NEAREST_METERS = 0.3f;
// Where the crosshair points when nothing is under it.
inline constexpr float AIM_FAR_METERS = 150.0f;

/// Where the camera hangs with nothing in its way. The values are for tuning by eye while the game runs.
struct ChaseRig
{
  float pivotHeightMeters = CHASE_PIVOT_HEIGHT_METERS;
  float shoulderMeters = CHASE_SHOULDER_METERS; // to the soldier's right; negative is over the left shoulder
  float distanceMeters = CHASE_DISTANCE_METERS;
};

/// `_rig` moved by what the player asks for, each from -1 to 1, over `_seconds`, and kept within what is sensible.
[[nodiscard]] ChaseRig Adjusted(const ChaseRig& _rig, float _higher, float _wider, float _farther, float _seconds) noexcept;

/// Where the chase camera is and where it looks. The angles are the player's own: the camera looks the way the soldier faces.
struct ChaseView
{
  DirectX::XMFLOAT3 eyeMeters{};
  DirectX::XMFLOAT3 pivotMeters{}; // the point beside the soldier's head that the camera swings around
  float yawRadians = 0.0f;
  float pitchRadians = 0.0f;
};

/// Put the camera behind a soldier that stands at `_feet` and looks along a yaw and a pitch. The ground
/// and the cover push it in toward the soldier, so that it never looks through them from behind, and cover
/// beside the soldier pushes the pivot in toward its head, so that the camera is never inside it.
[[nodiscard]] ChaseView XM_CALLCONV PlaceChaseCamera(const Arena& _arena, DirectX::FXMVECTOR _feet, float _yawRadians, float _pitchRadians,
                                                     const ChaseRig& _rig = {}) noexcept;

// How far a shot kicks the camera back, and how soon it is furthest (ADR-098). The camera goes straight back
// along the way it looks, so the crosshair stays on its point and the aim is the player's own.
inline constexpr float PULSE_RIFLE_KICK_METERS = 0.06f;
inline constexpr float AUTORIFLE_KICK_METERS = 0.03f;
inline constexpr float CAMERA_KICK_PEAK_SECONDS = 0.035f;
inline constexpr float MOST_CAMERA_KICK_METERS = 0.10f; // half of `CHASE_CLEARANCE_METERS`, so never into what is behind

[[nodiscard]] constexpr float CameraKickMeters(WeaponKind _weapon) noexcept
{
  return _weapon == WeaponKind::PulseRifle ? PULSE_RIFLE_KICK_METERS : AUTORIFLE_KICK_METERS;
}

/// Where the camera is drawn from while it is kicked back by `_kickMeters`.
[[nodiscard]] DirectX::XMVECTOR XM_CALLCONV KickedEye(const ChaseView& _view, float _kickMeters) noexcept;

/// What the crosshair is on, and how a shot gets there.
struct CrosshairAim
{
  DirectX::XMFLOAT3 pointMeters{}; // the first thing on the line from the camera through the middle of the screen
  float yawOffsetRadians = 0.0f;   // from where the soldier faces to that point, seen from where its shots start
  float pitchOffsetRadians = 0.0f;
  bool onSoldier = false;
  // The camera sees the point and the weapon does not: cover or ground stands between where the shots
  // start and the point, and that is where a shot will land.
  bool shotBlocked = false;
};

/// Find what is under the crosshair and the aim that sends a shot to it. The camera is not where the
/// weapon is, so a shot along the camera's own direction would pass the target by the camera's offset;
/// shots leave from the soldier toward the point the player is looking at instead (ADR-017).
/// Nothing between the camera and the soldier counts as under the crosshair.
[[nodiscard]] CrosshairAim XM_CALLCONV AimThroughCrosshair(const Arena& _arena, const ChaseView& _view, DirectX::FXMVECTOR _feet,
                                                           std::span<const SoldierView> _others) noexcept;

} // namespace Game
