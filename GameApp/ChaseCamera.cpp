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

constexpr float PI = 3.14159265358979f;
constexpr float TWO_PI = 2.0f * PI;
// Closer than this to where the shots start, a point gives no direction worth having.
constexpr float NEAREST_AIM_METERS = 1.0f;

} // namespace

ChaseView PlaceChaseCamera(const Arena& _arena, const Neuron::Vec3& _feet, float _yawRadians, float _pitchRadians) noexcept
{
  const Neuron::Vec3 forward = FacingOf(_yawRadians);
  const Neuron::Vec3 right{forward.z, 0.0f, -forward.x};
  const Neuron::Vec3 look = AimOf(_yawRadians, _pitchRadians);

  ChaseView view;
  view.yawRadians = _yawRadians;
  view.pitchRadians = _pitchRadians;
  view.pivotMeters = _feet + Neuron::Vec3{0.0f, CHASE_PIVOT_HEIGHT_METERS, 0.0f} + right * CHASE_SHOULDER_METERS;

  const Neuron::Vec3 back = look * -1.0f;
  float distanceMeters = CHASE_DISTANCE_METERS;
  const std::optional<float> blocked = _arena.RayMeters(view.pivotMeters, back, CHASE_DISTANCE_METERS + CHASE_CLEARANCE_METERS);
  if (blocked.has_value())
  {
    distanceMeters = std::clamp(blocked.value_or(0.0f) - CHASE_CLEARANCE_METERS, CHASE_NEAREST_METERS, CHASE_DISTANCE_METERS);
  }
  view.eyeMeters = view.pivotMeters + back * distanceMeters;
  return view;
}

CrosshairAim AimThroughCrosshair(const Arena& _arena, const ChaseView& _view, const Neuron::Vec3& _feet,
                                 std::span<const SoldierView> _others) noexcept
{
  const Neuron::Vec3 look = AimOf(_view.yawRadians, _view.pitchRadians);
  // The line starts beside the soldier's head, so that what stands between the camera and the soldier is not aimed at.
  const Neuron::Vec3 from = _view.pivotMeters;

  CrosshairAim aim;
  float meters = _arena.RayMeters(from, look, AIM_FAR_METERS).value_or(AIM_FAR_METERS);
  for (const SoldierView& other : _others)
  {
    if (other.platingPoints <= 0.0f)
    {
      continue;
    }
    for (const Box& box : {HeadAt(other.feet), BodyAt(other.feet)})
    {
      const std::optional<float> hit = RayBoxMeters(from, look, meters, box);
      if (hit.has_value())
      {
        meters = hit.value_or(meters);
        aim.onSoldier = true;
      }
    }
  }
  aim.pointMeters = from + look * meters;

  const Neuron::Vec3 toPoint = aim.pointMeters - ShotOriginAt(_feet);
  if (Neuron::Length(toPoint) < NEAREST_AIM_METERS)
  {
    return aim;
  }
  const Neuron::Vec3 toward = Neuron::Normalize(toPoint);
  float yawOffsetRadians = std::fmod(std::atan2(toward.x, toward.z) - _view.yawRadians, TWO_PI);
  if (yawOffsetRadians > PI)
  {
    yawOffsetRadians -= TWO_PI;
  }
  else if (yawOffsetRadians < -PI)
  {
    yawOffsetRadians += TWO_PI;
  }
  aim.yawOffsetRadians = std::clamp(yawOffsetRadians, -MAX_AIM_OFFSET_RADIANS, MAX_AIM_OFFSET_RADIANS);
  aim.pitchOffsetRadians =
    std::clamp(std::asin(std::clamp(toward.y, -1.0f, 1.0f)) - _view.pitchRadians, -MAX_AIM_OFFSET_RADIANS, MAX_AIM_OFFSET_RADIANS);
  return aim;
}

} // namespace Game
