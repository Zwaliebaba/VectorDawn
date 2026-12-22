#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace Neuron
{

/// One corner of a triangle drawn flat over the picture (ADR-022). An overlay is a list of these,
/// three to a triangle, either way round.
struct OverlayVertex
{
  float xPixels = 0.0f;        // from the left edge of the picture
  float yPixels = 0.0f;        // from the top edge, downward
  std::uint32_t colorSrgb = 0; // from PackColor, with how opaque it is in the highest byte
};

// The pipeline's input layout names these offsets, so the layout of this struct is load-bearing.
static_assert(sizeof(OverlayVertex) == 12);

/// An sRGB color that lets what is behind it show through: `_alpha` of 0 is invisible and 255 is solid.
/// Red is in the lowest byte, as in a mesh's color.
[[nodiscard]] constexpr std::uint32_t PackColor(std::uint8_t _red, std::uint8_t _green, std::uint8_t _blue, std::uint8_t _alpha) noexcept
{
  return static_cast<std::uint32_t>(_red) | (static_cast<std::uint32_t>(_green) << 8U) | (static_cast<std::uint32_t>(_blue) << 16U) |
         (static_cast<std::uint32_t>(_alpha) << 24U);
}

/// The most vertices one frame's overlay holds. Text is triangles too, at about sixty vertices a letter
/// (ADR-037), so this is the HUD and some four hundred letters.
inline constexpr std::size_t MAX_OVERLAY_VERTICES = 24576;

/// How many of `_vertexCount` vertices are drawn: no more than the most, and no part of a triangle.
[[nodiscard]] constexpr std::size_t DrawnOverlayVertices(std::size_t _vertexCount) noexcept
{
  return std::min(_vertexCount, MAX_OVERLAY_VERTICES) / 3 * 3;
}

} // namespace Neuron
