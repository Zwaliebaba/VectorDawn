#pragma once

#include <DirectXMath.h>

#include <cstddef>

namespace Neuron
{

/// A light that shines every way and only near itself (ADR-102). It throws no shadow. The shaders read it field for field.
struct PointLight
{
  DirectX::XMFLOAT3 placeMeters{};
  float reachMeters = 1.0f;  // nothing further off gets any of it
  DirectX::XMFLOAT3 color{}; // linear, in the unit the sun's color is in: what a face right beside it gets
  float unused = 0.0f;
};

static_assert(sizeof(PointLight) == 8 * sizeof(float));

/// The most a frame has. The shaders ask each of them about every pixel, so this bounds what they cost.
inline constexpr std::size_t MAX_POINT_LIGHTS = 12;

} // namespace Neuron
