#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace Neuron
{

/// The layer a corner names when its triangle shows no icon and is its own color all over.
inline constexpr float NO_OVERLAY_LAYER = -1.0f;
/// The layer a corner names when its triangle shows the pipeline's one picture and not an icon (ADR-051).
inline constexpr float OVERLAY_PICTURE_LAYER = -2.0f;

/// One corner of a triangle drawn flat over the picture (ADR-022). An overlay is a list of these,
/// three to a triangle, either way round.
///
/// A triangle may show one layer of the pipeline's icons (ADR-050). A texel is how much of the triangle's
/// color there is at that point, from none to all of it. The three corners of a triangle name the same layer.
struct OverlayVertex
{
  float xPixels = 0.0f;               // from the left edge of the picture
  float yPixels = 0.0f;               // from the top edge, downward
  std::uint32_t colorSrgb = 0;        // from PackColor, with how opaque it is in the highest byte
  float iconAcross = 0.0f;            // where in the icon this corner is, from 0 at its left edge to 1
  float iconDown = 0.0f;              // and from 0 at its top edge to 1
  float iconLayer = NO_OVERLAY_LAYER; // which icon, or one of the two values above
};

// The pipeline's input layout names these offsets, so the layout of this struct is load-bearing.
static_assert(sizeof(OverlayVertex) == 24);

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
