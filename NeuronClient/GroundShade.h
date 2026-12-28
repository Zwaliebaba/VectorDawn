#pragma once

#include <DirectXMath.h>

#include <cstddef>

namespace Neuron
{

/// Something that stands close over the ground and keeps the sky's light from it (ADR-103), as a ball.
/// The shaders read it field for field.
struct GroundShade
{
  DirectX::XMFLOAT3 middleMeters{};
  float radiusMeters = 0.0f;
};

static_assert(sizeof(GroundShade) == 4 * sizeof(float));

/// The most a frame has.
inline constexpr std::size_t MAX_GROUND_SHADES = 12;

} // namespace Neuron
