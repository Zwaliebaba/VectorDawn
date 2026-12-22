#pragma once

#include <DirectXMath.h>

#include <algorithm>
#include <cstddef>

namespace Neuron
{

/// The layer a corner names when its triangle shows no texture and is its own light all over.
inline constexpr float NO_EFFECT_LAYER = -1.0f;

/// One corner of a triangle of light (ADR-025). An effect is a list of these, three to a triangle,
/// either way round. A triangle adds its light to what is behind it, after hiding as much of that as
/// its cover says: with no cover it is a glow, and with full cover it keeps its own color against a bright sky.
///
/// A triangle may show one layer of the pipeline's textures (ADR-027). A texel is how much of the
/// triangle's light and cover there is at that point, from none to all of it. The three corners of a
/// triangle name the same layer.
struct EffectVertex
{
  DirectX::XMFLOAT3 position{}; // in meters, in the world
  DirectX::XMFLOAT4 light{};    // red, green and blue in linear light, then the cover, from 0 to 1; more than one is brighter than white
  // Where in the texture this corner is, from 0 to 1 across and from 0 to 1 down, and then which layer; a layer below zero is none.
  DirectX::XMFLOAT3 texture{0.0f, 0.0f, NO_EFFECT_LAYER};
};

// The pipeline's input layout names these offsets, so the layout of this struct is load-bearing.
static_assert(sizeof(EffectVertex) == 40);

/// The most vertices one frame's effects hold.
inline constexpr std::size_t MAX_EFFECT_VERTICES = 18000;

/// How many of `_vertexCount` vertices are drawn: no more than the most, and no part of a triangle.
[[nodiscard]] constexpr std::size_t DrawnEffectVertices(std::size_t _vertexCount) noexcept
{
  return std::min(_vertexCount, MAX_EFFECT_VERTICES) / 3 * 3;
}

} // namespace Neuron
