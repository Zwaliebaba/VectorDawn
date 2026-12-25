#pragma once

#include <DirectXMath.h>

#include "Module.h"
#include "Tuning.h"

#include <cstdint>

namespace Game
{

class Arena;

/// The buttons of one tick, as bits of `MoveInput::buttons`.
namespace Button
{
inline constexpr std::uint8_t SPRINT = 1U << 0U;
inline constexpr std::uint8_t JUMP = 1U << 1U;
inline constexpr std::uint8_t DASH = 1U << 2U;
inline constexpr std::uint8_t FIRE = 1U << 3U;
inline constexpr std::uint8_t JET = 1U << 4U;        // the jump jet, for whoever owns one
inline constexpr std::uint8_t OVERCHARGE = 1U << 5U; // the overcharge, likewise
} // namespace Button

/// What a player or an AI soldier asks of its body for one tick.
struct MoveInput
{
  float forward = 0.0f;      // -1 to 1 along the facing
  float right = 0.0f;        // -1 to 1 across it
  float yawRadians = 0.0f;   // 0 faces +Z; a positive yaw turns right, toward +X
  float pitchRadians = 0.0f; // positive looks up
  std::uint8_t buttons = 0;
};

/// The moving state of one character. The client predicts it and the server owns it, through the same `StepMotion`.
struct MotionState
{
  DirectX::XMFLOAT3 feet{};
  DirectX::XMFLOAT3 velocity{};
  DirectX::XMFLOAT3 dashDirection{};
  float energyPoints = LIGHT_ENERGY_POINTS;
  std::uint8_t dashTicksLeft = 0;
  std::uint8_t buttonsLastTick = 0;
  // What the body is fitted with. It is here because the jump jet is part of how a body moves, which
  // the client predicts: the server sets it and a snapshot carries it.
  ModuleSet modules = 0;
  // Whether the body carries the case of a Recover order (ADR-097). Whoever does cannot sprint. It is here for
  // the reason the modules are: the client predicts how fast its body goes.
  bool carries = false;
  bool grounded = false;
};

/// The level direction a yaw faces.
[[nodiscard]] DirectX::XMVECTOR XM_CALLCONV FacingOf(float _yawRadians) noexcept;

/// The level direction to the right of a level one.
[[nodiscard]] inline DirectX::XMVECTOR XM_CALLCONV AcrossOf(DirectX::FXMVECTOR _facing) noexcept
{
  return DirectX::XMVector3Cross(DirectX::g_XMIdentityR1, _facing);
}

/// The direction a yaw and a pitch aim along.
[[nodiscard]] DirectX::XMVECTOR XM_CALLCONV AimOf(float _yawRadians, float _pitchRadians) noexcept;

/// Advance one character by one tick. It reads nothing but its arguments, so the same input on the same
/// state gives the same result on the server and in the client's prediction.
void StepMotion(MotionState& _state, const MoveInput& _input, const Arena& _arena) noexcept;

/// Advance the body of someone who was killed by one tick (ADR-060). In the air it keeps the way it was
/// going and falls until it lands, and there it stays. It lies on what is really under its middle, so one
/// that was killed over an edge comes down too. The player's body is predicted with it, as `StepMotion` is.
void StepFallen(MotionState& _state, float _gravityMetersPerSecondSquared, const Arena& _arena) noexcept;

} // namespace Game
