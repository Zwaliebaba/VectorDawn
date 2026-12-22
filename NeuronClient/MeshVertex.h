#pragma once

#include <DirectXMath.h>

#include <cstdint>

namespace Neuron
{

/// One corner of a triangle as the GPU reads it (ADR-012). A mesh is a list of these, three to a triangle,
/// and all three carry the normal of their own face: that is what makes the shading faceted.
struct MeshVertex
{
  DirectX::XMFLOAT3 position{}; // in meters, in the mesh's own space
  DirectX::XMFLOAT3 normal{};   // length one
  std::uint32_t colorSrgb = 0;  // from PackColor
};

// The pipeline's input layout names these offsets, so the layout of this struct is load-bearing.
static_assert(sizeof(MeshVertex) == 28);

/// An opaque sRGB color in the byte order the pipeline reads: red in the lowest byte.
[[nodiscard]] constexpr std::uint32_t PackColor(std::uint8_t _red, std::uint8_t _green, std::uint8_t _blue) noexcept
{
  return static_cast<std::uint32_t>(_red) | (static_cast<std::uint32_t>(_green) << 8U) | (static_cast<std::uint32_t>(_blue) << 16U) |
         0xFF000000U;
}

} // namespace Neuron
