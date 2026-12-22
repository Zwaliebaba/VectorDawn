#include "pch.h"

#include "RunnerMotion.h"

#include <DirectXMath.h>

#include "Tuning.h"

#include <algorithm>
#include <cmath>

using namespace DirectX;

namespace Game
{

namespace
{

constexpr float LOOK_STEP_METERS = 0.25f;
constexpr int LOOK_STEPS = static_cast<int>(RUNNER_LOOK_AHEAD_METERS / LOOK_STEP_METERS);
// Slower than this a runner is as good as standing, and leaps at nothing.
constexpr float SLOWEST_LEAP_METERS_PER_SECOND = 1.0f;

// The speed upward a runner on the ground must leave it with now, to pass over the cover ahead of it.
// Zero when nothing is in its way, or when it is not yet time: a leap starts where it tops out at the
// edge of the cover, so that the runner arrives over it and not against it.
[[nodiscard]] float XM_CALLCONV LeapMetersPerSecond(const Arena& _arena, FXMVECTOR _feet, FXMVECTOR _toward,
                                                    float _levelMetersPerSecond) noexcept
{
  const float feetMeters = XMVectorGetY(_feet);
  for (int step = 1; step <= LOOK_STEPS; ++step)
  {
    const float aheadMeters = static_cast<float>(step) * LOOK_STEP_METERS;
    const XMVECTOR point = XMVectorAdd(_feet, XMVectorScale(_toward, aheadMeters));
    const float xMeters = XMVectorGetX(point);
    const float zMeters = XMVectorGetZ(point);
    const float floorMeters = RunnerFloorMeters(_arena, xMeters, zMeters);
    // Cover is what stands above the ground it is on. Rising ground is run up, not leapt at.
    const bool isCover = floorMeters - _arena.Ground().HeightMeters(xMeters, zMeters) > STEP_HEIGHT_METERS;
    if (!isCover || floorMeters - feetMeters <= STEP_HEIGHT_METERS)
    {
      continue;
    }
    const float riseMeters = floorMeters - feetMeters + RUNNER_LEAP_CLEARANCE_METERS;
    const float topOutMetersPerSecond = std::sqrt(2.0f * RUNNER_LEAP_GRAVITY_METERS_PER_SECOND_SQUARED * riseMeters);
    const float startMeters = _levelMetersPerSecond * topOutMetersPerSecond / RUNNER_LEAP_GRAVITY_METERS_PER_SECOND_SQUARED;
    if (aheadMeters > startMeters)
    {
      return 0.0f;
    }
    // Nearer than that, because it turned toward the cover or started beside it: a steeper leap that is high enough in time.
    const float seconds = std::max(aheadMeters / _levelMetersPerSecond, TICK_SECONDS);
    return std::min(riseMeters / seconds + 0.5f * RUNNER_LEAP_GRAVITY_METERS_PER_SECOND_SQUARED * seconds,
                    RUNNER_MOST_LEAP_METERS_PER_SECOND);
  }
  return 0.0f;
}

} // namespace

float RunnerFloorMeters(const Arena& _arena, float _xMeters, float _zMeters) noexcept
{
  float floorMeters = _arena.Ground().HeightMeters(_xMeters, _zMeters);
  for (const Box& box : _arena.Cover())
  {
    const bool over = _xMeters >= box.min.x - RUNNER_HALF_WIDTH_METERS && _xMeters <= box.max.x + RUNNER_HALF_WIDTH_METERS &&
                      _zMeters >= box.min.z - RUNNER_HALF_WIDTH_METERS && _zMeters <= box.max.z + RUNNER_HALF_WIDTH_METERS;
    if (over)
    {
      floorMeters = std::max(floorMeters, box.max.y);
    }
  }
  return floorMeters;
}

void StepRunnerMotion(MotionState& _state, const MoveInput& _input, const Arena& _arena) noexcept
{
  XMVECTOR feet = XMLoadFloat3(&_state.feet);
  XMVECTOR velocity = XMLoadFloat3(&_state.velocity);

  if (_state.grounded)
  {
    // The direction the input asks for, level, and no longer than one.
    const XMVECTOR facing = FacingOf(_input.yawRadians);
    XMVECTOR wish = XMVectorAdd(XMVectorScale(facing, std::clamp(_input.forward, -1.0f, 1.0f)),
                                XMVectorScale(AcrossOf(facing), std::clamp(_input.right, -1.0f, 1.0f)));
    const float wishLength = XMVectorGetX(XMVector3Length(wish));
    if (wishLength > 1.0f)
    {
      wish = XMVectorScale(wish, 1.0f / wishLength);
    }
    const XMVECTOR target = XMVectorScale(wish, RUNNER_METERS_PER_SECOND);
    const XMVECTOR level = XMVectorSetY(velocity, 0.0f);
    const XMVECTOR change = XMVectorSubtract(target, level);
    const float changeLength = XMVectorGetX(XMVector3Length(change));
    const float mostChange = RUNNER_ACCELERATION_METERS_PER_SECOND_SQUARED * TICK_SECONDS;
    velocity = changeLength <= mostChange ? target : XMVectorAdd(level, XMVectorScale(change, mostChange / changeLength));

    const float levelMetersPerSecond = XMVectorGetX(XMVector3Length(velocity));
    if (levelMetersPerSecond > SLOWEST_LEAP_METERS_PER_SECOND)
    {
      const float leapMetersPerSecond =
        LeapMetersPerSecond(_arena, feet, XMVectorScale(velocity, 1.0f / levelMetersPerSecond), levelMetersPerSecond);
      if (leapMetersPerSecond > 0.0f)
      {
        velocity = XMVectorSetY(velocity, leapMetersPerSecond);
        _state.grounded = false;
      }
    }
  }
  else
  {
    // In the air a runner cannot change direction, which is what a sidestep or a dash under a leap is worth.
    velocity = XMVectorSetY(velocity, XMVectorGetY(velocity) - RUNNER_LEAP_GRAVITY_METERS_PER_SECOND_SQUARED * TICK_SECONDS);
  }

  feet = _arena.KeepInside(XMVectorAdd(feet, XMVectorScale(velocity, TICK_SECONDS)));

  // Land on what is under it, or stay on it while it falls away gently. Cover it did not get above in time
  // it is put on top of: a runner is never stopped, and never inside a box.
  const float floorMeters = RunnerFloorMeters(_arena, XMVectorGetX(feet), XMVectorGetZ(feet));
  const float feetMeters = XMVectorGetY(feet);
  const bool rising = XMVectorGetY(velocity) > 0.0f;
  const bool onIt = feetMeters <= floorMeters;
  const bool followsIt = _state.grounded && !rising && feetMeters - floorMeters <= RUNNER_DROP_METERS;
  if (onIt || followsIt)
  {
    feet = XMVectorSetY(feet, floorMeters);
    if (!rising)
    {
      velocity = XMVectorSetY(velocity, 0.0f);
      _state.grounded = true;
    }
  }
  else
  {
    _state.grounded = false;
  }

  XMStoreFloat3(&_state.feet, feet);
  XMStoreFloat3(&_state.velocity, velocity);
}

} // namespace Game
