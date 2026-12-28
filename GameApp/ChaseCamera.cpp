#include "pch.h"

#include "ChaseCamera.h"

#include "BodyKind.h"
#include "Box.h"
#include "Motion.h"
#include "SoldierShape.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <optional>

using namespace DirectX;

namespace Game
{

namespace
{

// Closer than this to where the shots start, a point gives no direction worth having.
constexpr float NEAREST_AIM_METERS = 1.0f;
// How fast a held key moves the rig.
constexpr float RIG_METERS_PER_SECOND = 1.0f;
// A shot that ends this close to the point under the crosshair has reached it.
constexpr float REACHED_METERS = 0.1f;

} // namespace

ChaseRig Adjusted(const ChaseRig& _rig, float _higher, float _wider, float _farther, float _seconds) noexcept
{
  const float stepMeters = RIG_METERS_PER_SECOND * _seconds;
  return {
    .pivotHeightMeters = std::clamp(_rig.pivotHeightMeters + _higher * stepMeters, CHASE_LOWEST_PIVOT_METERS, CHASE_HIGHEST_PIVOT_METERS),
    .shoulderMeters = std::clamp(_rig.shoulderMeters + _wider * stepMeters, -CHASE_WIDEST_SHOULDER_METERS, CHASE_WIDEST_SHOULDER_METERS),
    .distanceMeters =
      std::clamp(_rig.distanceMeters + _farther * stepMeters, CHASE_SHORTEST_DISTANCE_METERS, CHASE_LONGEST_DISTANCE_METERS)};
}

ChaseView XM_CALLCONV PlaceChaseCamera(const Arena& _arena, FXMVECTOR _feet, float _yawRadians, float _pitchRadians,
                                       const ChaseRig& _rig) noexcept
{
  // Out from above the soldier's head to the side, as far as cover lets it.
  const XMVECTOR overHead = XMVectorAdd(_feet, XMVectorSet(0.0f, _rig.pivotHeightMeters, 0.0f, 0.0f));
  const XMVECTOR aside = XMVectorScale(AcrossOf(FacingOf(_yawRadians)), _rig.shoulderMeters < 0.0f ? -1.0f : 1.0f);
  float shoulderMeters = std::abs(_rig.shoulderMeters);
  const std::optional<float> besideIt = _arena.RayMeters(overHead, aside, shoulderMeters + CHASE_CLEARANCE_METERS);
  if (besideIt.has_value())
  {
    shoulderMeters = std::clamp(besideIt.value_or(0.0f) - CHASE_CLEARANCE_METERS, 0.0f, shoulderMeters);
  }
  const XMVECTOR pivot = XMVectorAdd(overHead, XMVectorScale(aside, shoulderMeters));

  const XMVECTOR back = XMVectorNegate(AimOf(_yawRadians, _pitchRadians));
  float distanceMeters = _rig.distanceMeters;
  const std::optional<float> blocked = _arena.RayMeters(pivot, back, _rig.distanceMeters + CHASE_CLEARANCE_METERS);
  if (blocked.has_value())
  {
    distanceMeters = std::clamp(blocked.value_or(0.0f) - CHASE_CLEARANCE_METERS, CHASE_NEAREST_METERS, _rig.distanceMeters);
  }

  ChaseView view;
  view.yawRadians = _yawRadians;
  view.pitchRadians = _pitchRadians;
  XMStoreFloat3(&view.pivotMeters, pivot);
  XMStoreFloat3(&view.eyeMeters, XMVectorAdd(pivot, XMVectorScale(back, distanceMeters)));
  return view;
}

XMVECTOR XM_CALLCONV KickedEye(const ChaseView& _view, float _kickMeters) noexcept
{
  const XMVECTOR look = AimOf(_view.yawRadians, _view.pitchRadians);
  return XMVectorSubtract(XMLoadFloat3(&_view.eyeMeters), XMVectorScale(look, _kickMeters));
}

CrosshairAim XM_CALLCONV AimThroughCrosshair(const Arena& _arena, const ChaseView& _view, FXMVECTOR _feet,
                                             std::span<const SoldierView> _others) noexcept
{
  const XMVECTOR look = AimOf(_view.yawRadians, _view.pitchRadians);
  // The line starts beside the soldier's head, so that what stands between the camera and the soldier is not aimed at.
  const XMVECTOR from = XMLoadFloat3(&_view.pivotMeters);

  CrosshairAim aim;
  float meters = _arena.RayMeters(from, look, AIM_FAR_METERS).value_or(AIM_FAR_METERS);
  for (const SoldierView& other : _others)
  {
    if (other.platingPoints <= 0.0f)
    {
      continue;
    }
    const XMVECTOR otherFeet = XMLoadFloat3(&other.feet);
    // The volumes the server tests a shot against, for whatever kind of body this is: a head if it has one, and a body.
    const Box body = BodyOf(other.kind, otherFeet);
    const Box head = HeadOf(other.kind, otherFeet).value_or(body);
    for (const Box& box : {head, body})
    {
      const std::optional<float> hit = RayBoxMeters(from, look, meters, box);
      if (hit.has_value())
      {
        meters = hit.value_or(meters);
        aim.onSoldier = true;
      }
    }
  }
  const XMVECTOR point = XMVectorAdd(from, XMVectorScale(look, meters));
  XMStoreFloat3(&aim.pointMeters, point);

  const XMVECTOR shotFrom = ShotOriginAt(_feet);
  const XMVECTOR toPoint = XMVectorSubtract(point, shotFrom);
  const float shotMeters = XMVectorGetX(XMVector3Length(toPoint));
  if (shotMeters < NEAREST_AIM_METERS)
  {
    return aim;
  }
  const XMVECTOR toward = XMVector3Normalize(toPoint);
  aim.shotBlocked = _arena.RayMeters(shotFrom, toward, shotMeters - REACHED_METERS).has_value();
  float yawOffsetRadians = std::fmod(std::atan2(XMVectorGetX(toward), XMVectorGetZ(toward)) - _view.yawRadians, XM_2PI);
  if (yawOffsetRadians > XM_PI)
  {
    yawOffsetRadians -= XM_2PI;
  }
  else if (yawOffsetRadians < -XM_PI)
  {
    yawOffsetRadians += XM_2PI;
  }
  aim.yawOffsetRadians = std::clamp(yawOffsetRadians, -MAX_AIM_OFFSET_RADIANS, MAX_AIM_OFFSET_RADIANS);
  aim.pitchOffsetRadians = std::clamp(std::asin(std::clamp(XMVectorGetY(toward), -1.0f, 1.0f)) - _view.pitchRadians,
                                      -MAX_AIM_OFFSET_RADIANS, MAX_AIM_OFFSET_RADIANS);
  return aim;
}

} // namespace Game
