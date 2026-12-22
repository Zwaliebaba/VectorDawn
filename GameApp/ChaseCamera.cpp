#include "pch.h"

#include "ChaseCamera.h"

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
constexpr XMVECTORF32 PIVOT_FROM_FEET = {{{0.0f, CHASE_PIVOT_HEIGHT_METERS, 0.0f, 0.0f}}};

} // namespace

ChaseView XM_CALLCONV PlaceChaseCamera(const Arena& _arena, FXMVECTOR _feet, float _yawRadians, float _pitchRadians) noexcept
{
  const XMVECTOR right = AcrossOf(FacingOf(_yawRadians));
  const XMVECTOR pivot = XMVectorAdd(XMVectorAdd(_feet, PIVOT_FROM_FEET), XMVectorScale(right, CHASE_SHOULDER_METERS));

  const XMVECTOR back = XMVectorNegate(AimOf(_yawRadians, _pitchRadians));
  float distanceMeters = CHASE_DISTANCE_METERS;
  const std::optional<float> blocked = _arena.RayMeters(pivot, back, CHASE_DISTANCE_METERS + CHASE_CLEARANCE_METERS);
  if (blocked.has_value())
  {
    distanceMeters = std::clamp(blocked.value_or(0.0f) - CHASE_CLEARANCE_METERS, CHASE_NEAREST_METERS, CHASE_DISTANCE_METERS);
  }

  ChaseView view;
  view.yawRadians = _yawRadians;
  view.pitchRadians = _pitchRadians;
  XMStoreFloat3(&view.pivotMeters, pivot);
  XMStoreFloat3(&view.eyeMeters, XMVectorAdd(pivot, XMVectorScale(back, distanceMeters)));
  return view;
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
    for (const Box& box : {HeadAt(otherFeet), BodyAt(otherFeet)})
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

  const XMVECTOR toPoint = XMVectorSubtract(point, ShotOriginAt(_feet));
  if (XMVectorGetX(XMVector3Length(toPoint)) < NEAREST_AIM_METERS)
  {
    return aim;
  }
  const XMVECTOR toward = XMVector3Normalize(toPoint);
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
