#include "pch.h"

#include "ChaseCamera.h"

#include "Box.h"
#include "Motion.h"
#include "SoldierShape.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <optional>

namespace Game
{

namespace
{

// Closer than this to where the shots start, a point gives no direction worth having.
constexpr float NEAREST_AIM_METERS = 1.0f;
constexpr DirectX::XMVECTORF32 PIVOT_FROM_FEET = {{{0.0f, CHASE_PIVOT_HEIGHT_METERS, 0.0f, 0.0f}}};

} // namespace

ChaseView XM_CALLCONV PlaceChaseCamera(const Arena& _arena, DirectX::FXMVECTOR _feet, float _yawRadians, float _pitchRadians) noexcept
{
  const DirectX::XMVECTOR right = AcrossOf(FacingOf(_yawRadians));
  const DirectX::XMVECTOR pivot =
    DirectX::XMVectorAdd(DirectX::XMVectorAdd(_feet, PIVOT_FROM_FEET), DirectX::XMVectorScale(right, CHASE_SHOULDER_METERS));

  const DirectX::XMVECTOR back = DirectX::XMVectorNegate(AimOf(_yawRadians, _pitchRadians));
  float distanceMeters = CHASE_DISTANCE_METERS;
  const std::optional<float> blocked = _arena.RayMeters(pivot, back, CHASE_DISTANCE_METERS + CHASE_CLEARANCE_METERS);
  if (blocked.has_value())
  {
    distanceMeters = std::clamp(blocked.value_or(0.0f) - CHASE_CLEARANCE_METERS, CHASE_NEAREST_METERS, CHASE_DISTANCE_METERS);
  }

  ChaseView view;
  view.yawRadians = _yawRadians;
  view.pitchRadians = _pitchRadians;
  DirectX::XMStoreFloat3(&view.pivotMeters, pivot);
  DirectX::XMStoreFloat3(&view.eyeMeters, DirectX::XMVectorAdd(pivot, DirectX::XMVectorScale(back, distanceMeters)));
  return view;
}

CrosshairAim XM_CALLCONV AimThroughCrosshair(const Arena& _arena, const ChaseView& _view, DirectX::FXMVECTOR _feet,
                                             std::span<const SoldierView> _others) noexcept
{
  const DirectX::XMVECTOR look = AimOf(_view.yawRadians, _view.pitchRadians);
  // The line starts beside the soldier's head, so that what stands between the camera and the soldier is not aimed at.
  const DirectX::XMVECTOR from = DirectX::XMLoadFloat3(&_view.pivotMeters);

  CrosshairAim aim;
  float meters = _arena.RayMeters(from, look, AIM_FAR_METERS).value_or(AIM_FAR_METERS);
  for (const SoldierView& other : _others)
  {
    if (other.platingPoints <= 0.0f)
    {
      continue;
    }
    const DirectX::XMVECTOR otherFeet = DirectX::XMLoadFloat3(&other.feet);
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
  const DirectX::XMVECTOR point = DirectX::XMVectorAdd(from, DirectX::XMVectorScale(look, meters));
  DirectX::XMStoreFloat3(&aim.pointMeters, point);

  const DirectX::XMVECTOR toPoint = DirectX::XMVectorSubtract(point, ShotOriginAt(_feet));
  if (DirectX::XMVectorGetX(DirectX::XMVector3Length(toPoint)) < NEAREST_AIM_METERS)
  {
    return aim;
  }
  const DirectX::XMVECTOR toward = DirectX::XMVector3Normalize(toPoint);
  float yawOffsetRadians =
    std::fmod(std::atan2(DirectX::XMVectorGetX(toward), DirectX::XMVectorGetZ(toward)) - _view.yawRadians, DirectX::XM_2PI);
  if (yawOffsetRadians > DirectX::XM_PI)
  {
    yawOffsetRadians -= DirectX::XM_2PI;
  }
  else if (yawOffsetRadians < -DirectX::XM_PI)
  {
    yawOffsetRadians += DirectX::XM_2PI;
  }
  aim.yawOffsetRadians = std::clamp(yawOffsetRadians, -MAX_AIM_OFFSET_RADIANS, MAX_AIM_OFFSET_RADIANS);
  aim.pitchOffsetRadians = std::clamp(std::asin(std::clamp(DirectX::XMVectorGetY(toward), -1.0f, 1.0f)) - _view.pitchRadians,
                                      -MAX_AIM_OFFSET_RADIANS, MAX_AIM_OFFSET_RADIANS);
  return aim;
}

} // namespace Game
