#pragma once

#include <DirectXMath.h>

#include "Box.h"
#include "Tuning.h"

namespace Game
{

// The shape of a soldier as shots meet it. The server tests hits against it and the client aims by it,
// so the two cannot disagree about what is under the crosshair.

inline constexpr float SHOT_ORIGIN_HEIGHT_METERS = 1.4f;
inline constexpr float HEAD_BASE_METERS = 1.5f;
inline constexpr float HEAD_HALF_WIDTH_METERS = 0.16f;

// Each corner of a hit volume, from the soldier's feet.
inline constexpr DirectX::XMVECTORF32 SHOT_ORIGIN_FROM_FEET = {{{0.0f, SHOT_ORIGIN_HEIGHT_METERS, 0.0f, 0.0f}}};
inline constexpr DirectX::XMVECTORF32 BODY_MIN_FROM_FEET = {{{-CHARACTER_RADIUS_METERS, 0.0f, -CHARACTER_RADIUS_METERS, 0.0f}}};
inline constexpr DirectX::XMVECTORF32 BODY_MAX_FROM_FEET = {{{CHARACTER_RADIUS_METERS, HEAD_BASE_METERS, CHARACTER_RADIUS_METERS, 0.0f}}};
inline constexpr DirectX::XMVECTORF32 HEAD_MIN_FROM_FEET = {{{-HEAD_HALF_WIDTH_METERS, HEAD_BASE_METERS, -HEAD_HALF_WIDTH_METERS, 0.0f}}};
inline constexpr DirectX::XMVECTORF32 HEAD_MAX_FROM_FEET = {
  {{HEAD_HALF_WIDTH_METERS, CHARACTER_HEIGHT_METERS, HEAD_HALF_WIDTH_METERS, 0.0f}}};

/// Where the shots of a soldier standing at a point start: at chest height.
[[nodiscard]] inline DirectX::XMVECTOR XM_CALLCONV ShotOriginAt(DirectX::FXMVECTOR _feet) noexcept
{
  return DirectX::XMVectorAdd(_feet, SHOT_ORIGIN_FROM_FEET);
}

// The MVP starts with two hit volumes that do not turn with the soldier: a body and a head. The combat
// document proposes six that match the model; they arrive with the skinned soldier.
[[nodiscard]] inline Box XM_CALLCONV BodyAt(DirectX::FXMVECTOR _feet) noexcept
{
  Box box;
  DirectX::XMStoreFloat3(&box.min, DirectX::XMVectorAdd(_feet, BODY_MIN_FROM_FEET));
  DirectX::XMStoreFloat3(&box.max, DirectX::XMVectorAdd(_feet, BODY_MAX_FROM_FEET));
  return box;
}

[[nodiscard]] inline Box XM_CALLCONV HeadAt(DirectX::FXMVECTOR _feet) noexcept
{
  Box box;
  DirectX::XMStoreFloat3(&box.min, DirectX::XMVectorAdd(_feet, HEAD_MIN_FROM_FEET));
  DirectX::XMStoreFloat3(&box.max, DirectX::XMVectorAdd(_feet, HEAD_MAX_FROM_FEET));
  return box;
}

} // namespace Game
