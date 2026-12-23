#pragma once

#include "Heightfield.h"

#include <DirectXMath.h>

#include <cstdint>
#include <optional>

namespace Game
{

// A flight over ground on a set path, once for every way of drawing it (ADR-056): the ways are then
// compared on the same pictures, and whoever watches sees every part of the ground come near and go far.
// Where the camera is depends on the frame's number and not on the clock, so that every way draws the same pictures.

/// What a flight goes through.
struct GroundFlightDesc
{
  std::uint32_t ways = 0;
  // Frames drawn and not counted at the start of each way: the GPU's time for a frame arrives a frame or two later.
  std::uint32_t settleFrames = 0;
  std::uint32_t countedFrames = 0; // once around
};

/// One frame of a flight.
struct GroundFlightFrame
{
  std::uint32_t way = 0;
  float around = 0.0f; // how far around the path, from zero to one
  bool counted = false;
};

/// How many frames a flight is.
[[nodiscard]] constexpr std::uint32_t GroundFlightFrames(const GroundFlightDesc& _desc) noexcept
{
  return _desc.ways * (_desc.settleFrames + _desc.countedFrames);
}

/// Which way a frame of a flight is drawn in and where on the path, counted from zero, or nothing once the
/// flight is over. While a way settles the camera waits at the start of the path.
[[nodiscard]] constexpr std::optional<GroundFlightFrame> GroundFlightFrameOf(const GroundFlightDesc& _desc, std::uint32_t _frame) noexcept
{
  if (_frame >= GroundFlightFrames(_desc))
  {
    return std::nullopt;
  }
  const std::uint32_t stretch = _desc.settleFrames + _desc.countedFrames;
  const std::uint32_t within = _frame % stretch;
  const bool counted = within >= _desc.settleFrames;
  return GroundFlightFrame{.way = _frame / stretch,
                           .around =
                             counted ? static_cast<float>(within - _desc.settleFrames) / static_cast<float>(_desc.countedFrames) : 0.0f,
                           .counted = counted};
}

/// Where the camera of a flight is and where it looks.
struct GroundFlightEye
{
  DirectX::XMFLOAT3 positionMeters{};
  float yawRadians = 0.0f; // ADR-007
};

/// How high above the ground a flight keeps, measured from the mean of the ground along the stretch of path around it.
inline constexpr float FLIGHT_HEIGHT_METERS = 40.0f;
/// And never nearer than this to the ground right under it.
inline constexpr float FLIGHT_CLEAR_METERS = 15.0f;

/// The eye of a flight in a circle about the middle of `_ground`, at half the way to its nearest edge,
/// `_around` of the way around it, looking where it goes. Its height follows the ground evenly: over
/// the mean of the ground along a sixteenth of the circle, and clear of the ground under it.
[[nodiscard]] GroundFlightEye GroundFlightEyeAt(const Heightfield& _ground, float _around) noexcept;

} // namespace Game
