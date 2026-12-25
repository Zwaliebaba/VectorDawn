#include "pch.h"

#include "Motion.h"

#include "Arena.h"

#include <algorithm>
#include <cmath>

using namespace DirectX;

namespace Game
{

namespace
{

// Ground too steep to climb in the way of a step from `_from`: the part of the step that goes up it is
// taken out, and the same part of the speed, so that a character slides along the foot of a ridge and never
// up it, straight, in turns or in hops. Going down or across steep ground is free, and so is flying over it.
void XM_CALLCONV HoldOffSteepGround(const Arena& _arena, FXMVECTOR _from, XMVECTOR& _to, XMVECTOR& _velocity) noexcept
{
  constexpr float STEEPEST_SQUARED = STEEPEST_CLIMB_RISE_PER_METER * STEEPEST_CLIMB_RISE_PER_METER;
  const float fromX = XMVectorGetX(_from);
  const float fromZ = XMVectorGetZ(_from);
  // Without its climb the step can end on another steep face: that climb is taken out too, and after that it stays.
  for (int attempt = 0; attempt < 3; ++attempt)
  {
    const float toX = XMVectorGetX(_to);
    const float toZ = XMVectorGetZ(_to);
    if (XMVectorGetY(_to) > _arena.GroundMeters(toX, toZ) + STEP_HEIGHT_METERS)
    {
      return; // in the air over it
    }
    const XMFLOAT2 slope = _arena.GroundSlopeAt(toX, toZ);
    const float steepSquared = slope.x * slope.x + slope.y * slope.y;
    const float climb = (toX - fromX) * slope.x + (toZ - fromZ) * slope.y;
    if (steepSquared <= STEEPEST_SQUARED || climb <= 0.0f)
    {
      return;
    }
    const XMVECTOR uphill = XMVectorSet(slope.x, 0.0f, slope.y, 0.0f);
    const float speedUp = XMVectorGetX(XMVector3Dot(_velocity, uphill));
    if (speedUp > 0.0f)
    {
      _velocity = XMVectorSubtract(_velocity, XMVectorScale(uphill, speedUp / steepSquared));
    }
    _to =
      attempt < 2 ? XMVectorSubtract(_to, XMVectorScale(uphill, climb / steepSquared)) : XMVectorSet(fromX, XMVectorGetY(_to), fromZ, 0.0f);
  }
}

} // namespace

XMVECTOR XM_CALLCONV FacingOf(float _yawRadians) noexcept
{
  return XMVectorSet(std::sin(_yawRadians), 0.0f, std::cos(_yawRadians), 0.0f);
}

XMVECTOR XM_CALLCONV AimOf(float _yawRadians, float _pitchRadians) noexcept
{
  const float level = std::cos(_pitchRadians);
  return XMVectorSet(std::sin(_yawRadians) * level, std::sin(_pitchRadians), std::cos(_yawRadians) * level, 0.0f);
}

void StepMotion(MotionState& _state, const MoveInput& _input, const Arena& _arena) noexcept
{
  const std::uint8_t pressed = static_cast<std::uint8_t>(_input.buttons & ~_state.buttonsLastTick);
  _state.buttonsLastTick = _input.buttons;

  _state.energyPoints = std::min(_state.energyPoints + ENERGY_REFILL_POINTS_PER_SECOND * TICK_SECONDS, LIGHT_ENERGY_POINTS);

  const XMVECTOR feetBefore = XMLoadFloat3(&_state.feet);
  XMVECTOR feet = feetBefore;
  XMVECTOR velocity = XMLoadFloat3(&_state.velocity);

  // The direction the input asks for, level, and no longer than one.
  const XMVECTOR facing = FacingOf(_input.yawRadians);
  XMVECTOR wish = XMVectorAdd(XMVectorScale(facing, std::clamp(_input.forward, -1.0f, 1.0f)),
                              XMVectorScale(AcrossOf(facing), std::clamp(_input.right, -1.0f, 1.0f)));
  const float wishLength = XMVectorGetX(XMVector3Length(wish));
  if (wishLength > 1.0f)
  {
    wish = XMVectorScale(wish, 1.0f / wishLength);
  }

  if ((pressed & Button::DASH) != 0 && _state.dashTicksLeft == 0 && _state.energyPoints >= DASH_ENERGY_POINTS)
  {
    _state.energyPoints -= DASH_ENERGY_POINTS;
    XMStoreFloat3(&_state.dashDirection, wishLength > 0.01f ? XMVector3Normalize(wish) : facing);
    _state.dashTicksLeft = DASH_TICKS;
  }

  const bool dashing = _state.dashTicksLeft > 0;
  if (dashing)
  {
    // A dash is level and ignores gravity while it lasts. It ends at sprint speed, not at a standstill.
    --_state.dashTicksLeft;
    const XMVECTOR dashDirection = XMLoadFloat3(&_state.dashDirection);
    feet = XMVectorAdd(feet, XMVectorScale(dashDirection, DASH_METERS_PER_SECOND * TICK_SECONDS));
    velocity = XMVectorScale(dashDirection, _state.dashTicksLeft > 0 ? DASH_METERS_PER_SECOND : LIGHT_SPRINT_METERS_PER_SECOND);
  }
  else
  {
    if (_state.grounded)
    {
      // Whoever carries a case does not sprint (ADR-097).
      const bool sprints = (_input.buttons & Button::SPRINT) != 0 && !_state.carries;
      const float topSpeed = sprints ? LIGHT_SPRINT_METERS_PER_SECOND : LIGHT_RUN_METERS_PER_SECOND;
      const XMVECTOR target = XMVectorScale(wish, topSpeed);
      const XMVECTOR level = XMVectorSetY(velocity, 0.0f);
      const XMVECTOR change = XMVectorSubtract(target, level);
      const float changeLength = XMVectorGetX(XMVector3Length(change));
      const float mostChange = GROUND_ACCELERATION_METERS_PER_SECOND_SQUARED * TICK_SECONDS;
      const XMVECTOR next = changeLength <= mostChange ? target : XMVectorAdd(level, XMVectorScale(change, mostChange / changeLength));
      const bool jumps = (pressed & Button::JUMP) != 0;
      velocity = XMVectorSetY(next, jumps ? JUMP_METERS_PER_SECOND : 0.0f);
      if (jumps)
      {
        _state.grounded = false;
      }
    }
    else
    {
      // In the air a character cannot change direction: only gravity acts.
      velocity = XMVectorSetY(velocity, XMVectorGetY(velocity) - GRAVITY_METERS_PER_SECOND_SQUARED * TICK_SECONDS);
    }
    // The jump jet: a burst straight up, from the ground or in the air, that keeps the level speed it
    // is fired at. It is what gets a character onto a ridge or a roof, since flying over steep ground is free.
    if ((pressed & Button::JET) != 0 && Owns(_state.modules, ModuleKind::JumpJet) && _state.energyPoints >= JUMP_JET_ENERGY_POINTS)
    {
      _state.energyPoints -= JUMP_JET_ENERGY_POINTS;
      velocity = XMVectorSetY(velocity, JUMP_JET_METERS_PER_SECOND);
      _state.grounded = false;
    }
    feet = XMVectorAdd(feet, XMVectorScale(velocity, TICK_SECONDS));
  }

  HoldOffSteepGround(_arena, feetBefore, feet, velocity);
  feet = _arena.KeepClear(_arena.KeepOutOfTheDeep(feetBefore, feet));

  // Land on the floor, or stay on it when it falls away by less than a step, so that running downhill is not a string of small falls.
  const float floorMeters = _arena.FloorMeters(feet);
  const float feetMeters = XMVectorGetY(feet);
  const bool rising = XMVectorGetY(velocity) > 0.0f;
  const bool onIt = feetMeters <= floorMeters;
  const bool followsIt = _state.grounded && !rising && feetMeters - floorMeters <= STEP_HEIGHT_METERS;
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

void StepFallen(MotionState& _state, float _gravityMetersPerSecondSquared, const Arena& _arena) noexcept
{
  // Nearer the floor than this is on it.
  constexpr float ON_FLOOR_METERS = 1.0e-3f;

  const XMVECTOR feetBefore = XMLoadFloat3(&_state.feet);
  if (_state.grounded)
  {
    // It drops where it stood, and does not slide.
    _state.velocity = {};
    _state.dashTicksLeft = 0;
    if (XMVectorGetY(feetBefore) <= _arena.FloorMeters(feetBefore) + ON_FLOOR_METERS)
    {
      return;
    }
    _state.grounded = false;
  }

  XMVECTOR velocity = XMLoadFloat3(&_state.velocity);
  if (_state.dashTicksLeft > 0)
  {
    // A dash is over with whoever made it, and it ends at sprint speed.
    velocity = XMVectorScale(XMLoadFloat3(&_state.dashDirection), LIGHT_SPRINT_METERS_PER_SECOND);
    _state.dashTicksLeft = 0;
  }
  velocity = XMVectorSetY(velocity, XMVectorGetY(velocity) - _gravityMetersPerSecondSquared * TICK_SECONDS);

  XMVECTOR feet = XMVectorAdd(feetBefore, XMVectorScale(velocity, TICK_SECONDS));
  HoldOffSteepGround(_arena, feetBefore, feet, velocity);
  feet = _arena.KeepClear(_arena.KeepOutOfTheDeep(feetBefore, feet));

  const float floorMeters = _arena.FloorMeters(feet);
  if (XMVectorGetY(feet) <= floorMeters)
  {
    feet = XMVectorSetY(feet, floorMeters);
    if (XMVectorGetY(velocity) <= 0.0f)
    {
      velocity = XMVectorZero();
      _state.grounded = true;
    }
  }

  XMStoreFloat3(&_state.feet, feet);
  XMStoreFloat3(&_state.velocity, velocity);
}

} // namespace Game
