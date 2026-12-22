#include "pch.h"

#include "Motion.h"

#include "Arena.h"

#include <algorithm>
#include <cmath>

namespace Game
{

DirectX::XMVECTOR XM_CALLCONV FacingOf(float _yawRadians) noexcept
{
  return DirectX::XMVectorSet(std::sin(_yawRadians), 0.0f, std::cos(_yawRadians), 0.0f);
}

DirectX::XMVECTOR XM_CALLCONV AimOf(float _yawRadians, float _pitchRadians) noexcept
{
  const float level = std::cos(_pitchRadians);
  return DirectX::XMVectorSet(std::sin(_yawRadians) * level, std::sin(_pitchRadians), std::cos(_yawRadians) * level, 0.0f);
}

void StepMotion(MotionState& _state, const MoveInput& _input, const Arena& _arena) noexcept
{
  const std::uint8_t pressed = static_cast<std::uint8_t>(_input.buttons & ~_state.buttonsLastTick);
  _state.buttonsLastTick = _input.buttons;

  _state.energyPoints = std::min(_state.energyPoints + ENERGY_REFILL_POINTS_PER_SECOND * TICK_SECONDS, LIGHT_ENERGY_POINTS);

  DirectX::XMVECTOR feet = DirectX::XMLoadFloat3(&_state.feet);
  DirectX::XMVECTOR velocity = DirectX::XMLoadFloat3(&_state.velocity);

  // The direction the input asks for, level, and no longer than one.
  const DirectX::XMVECTOR facing = FacingOf(_input.yawRadians);
  DirectX::XMVECTOR wish = DirectX::XMVectorAdd(DirectX::XMVectorScale(facing, std::clamp(_input.forward, -1.0f, 1.0f)),
                                                DirectX::XMVectorScale(AcrossOf(facing), std::clamp(_input.right, -1.0f, 1.0f)));
  const float wishLength = DirectX::XMVectorGetX(DirectX::XMVector3Length(wish));
  if (wishLength > 1.0f)
  {
    wish = DirectX::XMVectorScale(wish, 1.0f / wishLength);
  }

  if ((pressed & Button::DASH) != 0 && _state.dashTicksLeft == 0 && _state.energyPoints >= DASH_ENERGY_POINTS)
  {
    _state.energyPoints -= DASH_ENERGY_POINTS;
    DirectX::XMStoreFloat3(&_state.dashDirection, wishLength > 0.01f ? DirectX::XMVector3Normalize(wish) : facing);
    _state.dashTicksLeft = DASH_TICKS;
  }

  const bool dashing = _state.dashTicksLeft > 0;
  if (dashing)
  {
    // A dash is level and ignores gravity while it lasts. It ends at sprint speed, not at a standstill.
    --_state.dashTicksLeft;
    const DirectX::XMVECTOR dashDirection = DirectX::XMLoadFloat3(&_state.dashDirection);
    feet = DirectX::XMVectorAdd(feet, DirectX::XMVectorScale(dashDirection, DASH_METERS_PER_SECOND * TICK_SECONDS));
    velocity = DirectX::XMVectorScale(dashDirection, _state.dashTicksLeft > 0 ? DASH_METERS_PER_SECOND : LIGHT_SPRINT_METERS_PER_SECOND);
  }
  else
  {
    if (_state.grounded)
    {
      const float topSpeed = (_input.buttons & Button::SPRINT) != 0 ? LIGHT_SPRINT_METERS_PER_SECOND : LIGHT_RUN_METERS_PER_SECOND;
      const DirectX::XMVECTOR target = DirectX::XMVectorScale(wish, topSpeed);
      const DirectX::XMVECTOR level = DirectX::XMVectorSetY(velocity, 0.0f);
      const DirectX::XMVECTOR change = DirectX::XMVectorSubtract(target, level);
      const float changeLength = DirectX::XMVectorGetX(DirectX::XMVector3Length(change));
      const float mostChange = GROUND_ACCELERATION_METERS_PER_SECOND_SQUARED * TICK_SECONDS;
      const DirectX::XMVECTOR next =
        changeLength <= mostChange ? target : DirectX::XMVectorAdd(level, DirectX::XMVectorScale(change, mostChange / changeLength));
      const bool jumps = (pressed & Button::JUMP) != 0;
      velocity = DirectX::XMVectorSetY(next, jumps ? JUMP_METERS_PER_SECOND : 0.0f);
      if (jumps)
      {
        _state.grounded = false;
      }
    }
    else
    {
      // In the air a character cannot change direction: only gravity acts.
      velocity = DirectX::XMVectorSetY(velocity, DirectX::XMVectorGetY(velocity) - GRAVITY_METERS_PER_SECOND_SQUARED * TICK_SECONDS);
    }
    feet = DirectX::XMVectorAdd(feet, DirectX::XMVectorScale(velocity, TICK_SECONDS));
  }

  feet = _arena.KeepClear(feet);

  // Land on the floor, or stay on it when it falls away by less than a step, so that running downhill is not a string of small falls.
  const float floorMeters = _arena.FloorMeters(feet);
  const float feetMeters = DirectX::XMVectorGetY(feet);
  const bool rising = DirectX::XMVectorGetY(velocity) > 0.0f;
  const bool onIt = feetMeters <= floorMeters;
  const bool followsIt = _state.grounded && !rising && feetMeters - floorMeters <= STEP_HEIGHT_METERS;
  if (onIt || followsIt)
  {
    feet = DirectX::XMVectorSetY(feet, floorMeters);
    if (!rising)
    {
      velocity = DirectX::XMVectorSetY(velocity, 0.0f);
      _state.grounded = true;
    }
  }
  else
  {
    _state.grounded = false;
  }

  DirectX::XMStoreFloat3(&_state.feet, feet);
  DirectX::XMStoreFloat3(&_state.velocity, velocity);
}

} // namespace Game
