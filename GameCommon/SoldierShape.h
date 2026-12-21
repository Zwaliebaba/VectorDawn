#pragma once

#include "Box.h"
#include "Tuning.h"
#include "Vec3.h"

namespace Game
{

// The shape of a soldier as shots meet it. The server tests hits against it and the client aims by it,
// so the two cannot disagree about what is under the crosshair.

inline constexpr float SHOT_ORIGIN_HEIGHT_METERS = 1.4f;
inline constexpr float HEAD_BASE_METERS = 1.5f;
inline constexpr float HEAD_HALF_WIDTH_METERS = 0.16f;

/// Where the shots of a soldier standing at a point start: at chest height.
[[nodiscard]] constexpr Neuron::Vec3 ShotOriginAt(const Neuron::Vec3& _feet) noexcept
{
  return _feet + Neuron::Vec3{0.0f, SHOT_ORIGIN_HEIGHT_METERS, 0.0f};
}

// The MVP starts with two hit volumes that do not turn with the soldier: a body and a head. The combat
// document proposes six that match the model; they arrive with the skinned soldier.
[[nodiscard]] constexpr Box BodyAt(const Neuron::Vec3& _feet) noexcept
{
  return {.min = {_feet.x - CHARACTER_RADIUS_METERS, _feet.y, _feet.z - CHARACTER_RADIUS_METERS},
          .max = {_feet.x + CHARACTER_RADIUS_METERS, _feet.y + HEAD_BASE_METERS, _feet.z + CHARACTER_RADIUS_METERS}};
}

[[nodiscard]] constexpr Box HeadAt(const Neuron::Vec3& _feet) noexcept
{
  return {.min = {_feet.x - HEAD_HALF_WIDTH_METERS, _feet.y + HEAD_BASE_METERS, _feet.z - HEAD_HALF_WIDTH_METERS},
          .max = {_feet.x + HEAD_HALF_WIDTH_METERS, _feet.y + CHARACTER_HEIGHT_METERS, _feet.z + HEAD_HALF_WIDTH_METERS}};
}

} // namespace Game
