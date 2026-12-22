#include "pch.h"

#include "BlockText.h"

#include <algorithm>
#include <cmath>

namespace Game
{

namespace
{

struct Glyph
{
  char character;
  GlyphRows rows;
};

constexpr Glyph GLYPHS[] = {
  Glyph{'A', {0b01110, 0b10001, 0b10001, 0b11111, 0b10001, 0b10001, 0b10001}},
  Glyph{'B', {0b11110, 0b10001, 0b10001, 0b11110, 0b10001, 0b10001, 0b11110}},
  Glyph{'C', {0b01110, 0b10001, 0b10000, 0b10000, 0b10000, 0b10001, 0b01110}},
  Glyph{'D', {0b11110, 0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b11110}},
  Glyph{'E', {0b11111, 0b10000, 0b10000, 0b11110, 0b10000, 0b10000, 0b11111}},
  Glyph{'F', {0b11111, 0b10000, 0b10000, 0b11110, 0b10000, 0b10000, 0b10000}},
  Glyph{'G', {0b01110, 0b10001, 0b10000, 0b10111, 0b10001, 0b10001, 0b01110}},
  Glyph{'H', {0b10001, 0b10001, 0b10001, 0b11111, 0b10001, 0b10001, 0b10001}},
  Glyph{'I', {0b01110, 0b00100, 0b00100, 0b00100, 0b00100, 0b00100, 0b01110}},
  Glyph{'J', {0b00111, 0b00010, 0b00010, 0b00010, 0b00010, 0b10010, 0b01100}},
  Glyph{'K', {0b10001, 0b10010, 0b10100, 0b11000, 0b10100, 0b10010, 0b10001}},
  Glyph{'L', {0b10000, 0b10000, 0b10000, 0b10000, 0b10000, 0b10000, 0b11111}},
  Glyph{'M', {0b10001, 0b11011, 0b10101, 0b10101, 0b10001, 0b10001, 0b10001}},
  Glyph{'N', {0b10001, 0b11001, 0b10101, 0b10011, 0b10001, 0b10001, 0b10001}},
  Glyph{'O', {0b01110, 0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b01110}},
  Glyph{'P', {0b11110, 0b10001, 0b10001, 0b11110, 0b10000, 0b10000, 0b10000}},
  Glyph{'Q', {0b01110, 0b10001, 0b10001, 0b10001, 0b10101, 0b10010, 0b01101}},
  Glyph{'R', {0b11110, 0b10001, 0b10001, 0b11110, 0b10100, 0b10010, 0b10001}},
  Glyph{'S', {0b01111, 0b10000, 0b10000, 0b01110, 0b00001, 0b00001, 0b11110}},
  Glyph{'T', {0b11111, 0b00100, 0b00100, 0b00100, 0b00100, 0b00100, 0b00100}},
  Glyph{'U', {0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b01110}},
  Glyph{'V', {0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b01010, 0b00100}},
  Glyph{'W', {0b10001, 0b10001, 0b10001, 0b10101, 0b10101, 0b11011, 0b10001}},
  Glyph{'X', {0b10001, 0b10001, 0b01010, 0b00100, 0b01010, 0b10001, 0b10001}},
  Glyph{'Y', {0b10001, 0b10001, 0b01010, 0b00100, 0b00100, 0b00100, 0b00100}},
  Glyph{'Z', {0b11111, 0b00001, 0b00010, 0b00100, 0b01000, 0b10000, 0b11111}},
  Glyph{'0', {0b01110, 0b10001, 0b10011, 0b10101, 0b11001, 0b10001, 0b01110}},
  Glyph{'1', {0b00100, 0b01100, 0b00100, 0b00100, 0b00100, 0b00100, 0b01110}},
  Glyph{'2', {0b01110, 0b10001, 0b00001, 0b00010, 0b00100, 0b01000, 0b11111}},
  Glyph{'3', {0b11110, 0b00001, 0b00001, 0b01110, 0b00001, 0b00001, 0b11110}},
  Glyph{'4', {0b00010, 0b00110, 0b01010, 0b10010, 0b11111, 0b00010, 0b00010}},
  Glyph{'5', {0b11111, 0b10000, 0b11110, 0b00001, 0b00001, 0b10001, 0b01110}},
  Glyph{'6', {0b01110, 0b10000, 0b10000, 0b11110, 0b10001, 0b10001, 0b01110}},
  Glyph{'7', {0b11111, 0b00001, 0b00010, 0b00100, 0b01000, 0b01000, 0b01000}},
  Glyph{'8', {0b01110, 0b10001, 0b10001, 0b01110, 0b10001, 0b10001, 0b01110}},
  Glyph{'9', {0b01110, 0b10001, 0b10001, 0b01111, 0b00001, 0b00001, 0b01110}},
  Glyph{'.', {0b00000, 0b00000, 0b00000, 0b00000, 0b00000, 0b01100, 0b01100}},
  Glyph{':', {0b00000, 0b01100, 0b01100, 0b00000, 0b01100, 0b01100, 0b00000}},
  Glyph{'-', {0b00000, 0b00000, 0b00000, 0b11111, 0b00000, 0b00000, 0b00000}},
  Glyph{'/', {0b00001, 0b00001, 0b00010, 0b00100, 0b01000, 0b10000, 0b10000}},
  Glyph{'+', {0b00000, 0b00100, 0b00100, 0b11111, 0b00100, 0b00100, 0b00000}},
};

constexpr GlyphRows SPACE{};
constexpr GlyphRows UNKNOWN{0b11111, 0b11111, 0b11111, 0b11111, 0b11111, 0b11111, 0b11111};
constexpr std::uint8_t LEFTMOST = 1U << (GLYPH_COLUMNS - 1);

} // namespace

const GlyphRows& GlyphOf(char _character) noexcept
{
  if (_character == ' ')
  {
    return SPACE;
  }
  const char capital = _character >= 'a' && _character <= 'z' ? static_cast<char>(_character - 'a' + 'A') : _character;
  const auto found = std::ranges::find(GLYPHS, capital, &Glyph::character);
  return found != std::end(GLYPHS) ? found->rows : UNKNOWN;
}

float TextCellPixels(float _cellPixels, float _scale) noexcept
{
  return std::max(std::round(_cellPixels * _scale), 1.0f);
}

float TextWidthPixels(std::string_view _text, float _cellPixels) noexcept
{
  if (_text.empty())
  {
    return 0.0f;
  }
  return static_cast<float>(_text.size() * GLYPH_ADVANCE_CELLS - (GLYPH_ADVANCE_CELLS - GLYPH_COLUMNS)) * _cellPixels;
}

void AddText(std::vector<Neuron::OverlayVertex>& _vertices, std::string_view _text, float _leftPixels, float _topPixels, float _cellPixels,
             std::uint32_t _color)
{
  float left = _leftPixels;
  for (const char character : _text)
  {
    const GlyphRows& rows = GlyphOf(character);
    for (int row = 0; row < GLYPH_ROWS; ++row)
    {
      // Cells that lie side by side are one rectangle, which keeps a line of text to a few triangles a letter.
      int column = 0;
      while (column < GLYPH_COLUMNS)
      {
        if ((rows[static_cast<std::size_t>(row)] & (LEFTMOST >> column)) == 0)
        {
          ++column;
          continue;
        }
        int end = column;
        while (end < GLYPH_COLUMNS && (rows[static_cast<std::size_t>(row)] & (LEFTMOST >> end)) != 0)
        {
          ++end;
        }
        const float x0 = left + static_cast<float>(column) * _cellPixels;
        const float x1 = left + static_cast<float>(end) * _cellPixels;
        const float y0 = _topPixels + static_cast<float>(row) * _cellPixels;
        const float y1 = y0 + _cellPixels;
        _vertices.push_back({x0, y0, _color});
        _vertices.push_back({x1, y0, _color});
        _vertices.push_back({x1, y1, _color});
        _vertices.push_back({x0, y0, _color});
        _vertices.push_back({x1, y1, _color});
        _vertices.push_back({x0, y1, _color});
        column = end;
      }
    }
    left += static_cast<float>(GLYPH_ADVANCE_CELLS) * _cellPixels;
  }
}

void AddCenteredText(std::vector<Neuron::OverlayVertex>& _vertices, std::string_view _text, float _centerPixels, float _topPixels,
                     float _cellPixels, std::uint32_t _color)
{
  AddText(_vertices, _text, std::floor(_centerPixels - TextWidthPixels(_text, _cellPixels) * 0.5f), _topPixels, _cellPixels, _color);
}

} // namespace Game
