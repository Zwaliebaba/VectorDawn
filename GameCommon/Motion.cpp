#include "pch.h"

#include "Motion.h"

#include "Arena.h"

#include <algorithm>
#include <cmath>

namespace Game
{

Neuron::Vec3 FacingOf(float _yawRadians) noexcept
{
  return {std::sin(_yawRadians), 0.0f, std::cos(_yawRadians)};
}

Neuron::Vec3 AimOf(float _yawRadians, float _pitchRadians) noexcept
{
  const float level = std::cos(_pitchRadians);
  return {std::sin(_yawRadians) * level, std::sin(_pitchRadians), std::cos(_yawRadians) * level};
}

void StepMotion(MotionState& _state, const MoveInput& _input, const Arena& _arena) noexcept
{
  const std::uint8_t pressed = static_cast<std::uint8_t>(_input.buttons & ~_state.buttonsLastTick);
  _state.buttonsLastTick = _input.buttons;

  _state.energyPoints = std::min(_state.energyPoints + ENERGY_REFILL_POINTS_PER_SECOND * TICK_SECONDS, LIGHT_ENERGY_POINTS);

  // The direction the input asks for, level, and no longer than one.
  const Neuron::Vec3 facing = FacingOf(_input.yawRadians);
  const Neuron::Vec3 across{facing.z, 0.0f, -facing.x};
  Neuron::Vec3 wish = facing * std::clamp(_input.forward, -1.0f, 1.0f) + across * std::clamp(_input.right, -1.0f, 1.0f);
  const float wishLength = Neuron::Length(wish);
  if (wishLength > 1.0f)
  {
    wish = wish * (1.0f / wishLength);
  }

  if ((pressed & Button::DASH) != 0 && _state.dashTicksLeft == 0 && _state.energyPoints >= DASH_ENERGY_POINTS)
  {
    _state.energyPoints -= DASH_ENERGY_POINTS;
    _state.dashDirection = wishLength > 0.01f ? Neuron::Normalize(wish) : facing;
    _state.dashTicksLeft = DASH_TICKS;
  }

  const bool dashing = _state.dashTicksLeft > 0;
  if (dashing)
  {
    // A dash is level and ignores gravity while it lasts. It ends at sprint speed, not at a standstill.
    --_state.dashTicksLeft;
    _state.feet = _state.feet + _state.dashDirection * (DASH_METERS_PER_SECOND * TICK_SECONDS);
    _state.velocity = _state.dashDirection * (_state.dashTicksLeft > 0 ? DASH_METERS_PER_SECOND : LIGHT_SPRINT_METERS_PER_SECOND);
  }
  else
  {
    if (_state.grounded)
    {
      const float topSpeed = (_input.buttons & Button::SPRINT) != 0 ? LIGHT_SPRINT_METERS_PER_SECOND : LIGHT_RUN_METERS_PER_SECOND;
      const Neuron::Vec3 target = wish * topSpeed;
      const Neuron::Vec3 level{_state.velocity.x, 0.0f, _state.velocity.z};
      const Neuron::Vec3 change = target - level;
      const float changeLength = Neuron::Length(change);
      const float mostChange = GROUND_ACCELERATION_METERS_PER_SECOND_SQUARED * TICK_SECONDS;
      const Neuron::Vec3 next = changeLength <= mostChange ? target : level + change * (mostChange / changeLength);
      _state.velocity = {next.x, 0.0f, next.z};
      if ((pressed & Button::JUMP) != 0)
      {
        _state.velocity.y = JUMP_METERS_PER_SECOND;
        _state.grounded = false;
      }
    }
    else
    {
      // In the air a character cannot change direction: only gravity acts.
      _state.velocity.y -= GRAVITY_METERS_PER_SECOND_SQUARED * TICK_SECONDS;
    }
    _state.feet = _state.feet + _state.velocity * TICK_SECONDS;
  }

  _state.feet = _arena.KeepClear(_state.feet);

  // Land on the floor, or stay on it when it falls away by less than a step, so that running downhill is not a string of small falls.
  const float floorMeters = _arena.FloorMeters(_state.feet);
  const bool rising = _state.velocity.y > 0.0f;
  const bool onIt = _state.feet.y <= floorMeters;
  const bool followsIt = _state.grounded && !rising && _state.feet.y - floorMeters <= STEP_HEIGHT_METERS;
  if (onIt || followsIt)
  {
    _state.feet.y = floorMeters;
    if (!rising)
    {
      _state.velocity.y = 0.0f;
      _state.grounded = true;
    }
  }
  else
  {
    _state.grounded = false;
  }
}

} // namespace Game
