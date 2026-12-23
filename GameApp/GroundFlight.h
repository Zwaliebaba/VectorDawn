#pragma once

#include "Heightfield.h"

#include <DirectXMath.h>

#include <algorithm>
#include <cstdint>
#include <optional>

namespace Game
{

// A flight over ground on a set path, once for every way of drawing it (ADR-056): the ways are then
// compared along the same path, and whoever watches sees every part of the ground come near and go far.
// Where the camera is depends on the clock, so that the flight is as fast on every machine and can be
// watched: a way draws as many pictures of the path as the machine has time for.

/// What a flight goes through.
struct GroundFlightDesc
{
  std::uint32_t ways = 0;
  // Time at the start of each way that is drawn and not counted: the GPU's time for a frame arrives a frame or two later.
  float settleSeconds = 0.0f;
  float countedSeconds = 0.0f; // once around
};

/// One moment of a flight.
struct GroundFlightFrame
{
  std::uint32_t way = 0;
  float around = 0.0f; // how far around the path, from zero to one
  bool counted = false;
};

/// How long a flight is.
[[nodiscard]] constexpr float GroundFlightSeconds(const GroundFlightDesc& _desc) noexcept
{
  return static_cast<float>(_desc.ways) * (_desc.settleSeconds + _desc.countedSeconds);
}

/// Which way a flight is drawn in and where on the path it is, `_seconds` after it began, or nothing once
/// the flight is over. While a way settles the camera waits at the start of the path.
[[nodiscard]] constexpr std::optional<GroundFlightFrame> GroundFlightAt(const GroundFlightDesc& _desc, float _seconds) noexcept
{
  const float stretch = _desc.settleSeconds + _desc.countedSeconds;
  if (_desc.ways == 0 || _desc.countedSeconds <= 0.0f || _seconds < 0.0f || _seconds >= GroundFlightSeconds(_desc))
  {
    return std::nullopt;
  }
  // The last way is the one the end falls in, whatever rounding says.
  const std::uint32_t way = std::min(static_cast<std::uint32_t>(_seconds / stretch), _desc.ways - 1);
  const float within = _seconds - static_cast<float>(way) * stretch;
  const bool counted = within >= _desc.settleSeconds;
  return GroundFlightFrame{
    .way = way, .around = counted ? std::min((within - _desc.settleSeconds) / _desc.countedSeconds, 0.999999f) : 0.0f, .counted = counted};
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
