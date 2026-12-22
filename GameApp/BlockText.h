#pragma once

#include "OverlayVertex.h"

#include <array>
#include <cstdint>
#include <string_view>
#include <vector>

namespace Game
{

// Text for the overlay, as triangles like the rest of it (ADR-037): capitals, digits and a few signs,
// each five cells wide and seven high. It needs no texture, no font file and nothing of the system's.

inline constexpr int GLYPH_COLUMNS = 5;
inline constexpr int GLYPH_ROWS = 7;
/// From the left edge of one letter to the left edge of the next, in cells.
inline constexpr int GLYPH_ADVANCE_CELLS = 6;

/// The cells of a letter, a row to a byte from the top down, the leftmost column in bit 4.
using GlyphRows = std::array<std::uint8_t, GLYPH_ROWS>;

/// The letter for a character. A small letter is drawn as its capital, a space is empty, and a
/// character there is no letter for is a full block, so that a missing letter shows.
[[nodiscard]] const GlyphRows& GlyphOf(char _character) noexcept;

/// The size of a cell for a picture: `_cellPixels` at a picture 1080 high, on whole pixels so that
/// every cell is as wide as the next, and never under one.
[[nodiscard]] float TextCellPixels(float _cellPixels, float _scale) noexcept;

/// How wide a line of text is, without the gap after its last letter.
[[nodiscard]] float TextWidthPixels(std::string_view _text, float _cellPixels) noexcept;
/// How high a line of text is.
[[nodiscard]] constexpr float TextHeightPixels(float _cellPixels) noexcept
{
  return static_cast<float>(GLYPH_ROWS) * _cellPixels;
}

/// Add a line of text to an overlay, its top left corner at a point.
void AddText(std::vector<Neuron::OverlayVertex>& _vertices, std::string_view _text, float _leftPixels, float _topPixels, float _cellPixels,
             std::uint32_t _color);

/// The same with its middle at `_centerPixels`, on a whole pixel.
void AddCenteredText(std::vector<Neuron::OverlayVertex>& _vertices, std::string_view _text, float _centerPixels, float _topPixels,
                     float _cellPixels, std::uint32_t _color);

} // namespace Game
