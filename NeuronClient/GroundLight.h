#pragma once

#include <DirectXMath.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace Neuron
{

/// The light that lamps throw on the ground (ADR-049), seen from above: a square grid of colors in linear
/// light, computed once, because neither the lamps nor the ground move. What stands on the ground is not lit by it.
struct GroundLight
{
  DirectX::XMFLOAT2 firstMeters{}; // the X and Z of the first sample
  float spacingMeters = 1.0f;
  std::uint32_t sideSamples = 0;      // along X and along Z; zero is no light anywhere
  std::vector<std::uint32_t> samples; // rows along +X, from PackGroundLight
};

/// The brightest a sample can be in one channel, in the unit the sun's color is in.
inline constexpr float BRIGHTEST_GROUND_LIGHT = 4.0f;

/// A color of light in one number: ten bits a channel, red lowest, finer where it is dark.
[[nodiscard]] inline std::uint32_t PackGroundLight(const DirectX::XMFLOAT3& _light) noexcept
{
  const auto pack = [](float _channel) noexcept
  { return static_cast<std::uint32_t>(std::lround(std::sqrt(std::clamp(_channel / BRIGHTEST_GROUND_LIGHT, 0.0f, 1.0f)) * 1023.0f)); };
  return pack(_light.x) | (pack(_light.y) << 10U) | (pack(_light.z) << 20U);
}

/// The color again, as FlatPS.hlsl unpacks it.
[[nodiscard]] inline DirectX::XMFLOAT3 UnpackGroundLight(std::uint32_t _packed) noexcept
{
  const auto unpack = [](std::uint32_t _bits) noexcept
  {
    const float root = static_cast<float>(_bits & 1023U) / 1023.0f;
    return root * root * BRIGHTEST_GROUND_LIGHT;
  };
  return {unpack(_packed), unpack(_packed >> 10U), unpack(_packed >> 20U)};
}

} // namespace Neuron
