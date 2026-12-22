#include "pch.h"

#include "BlockText.h"

#include <cstddef>
#include <cstdint>
#include <set>
#include <string>
#include <string_view>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

namespace
{

constexpr std::uint32_t COLOR = Neuron::PackColor(1, 2, 3, 255);
constexpr std::string_view LETTERS = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.:-/+";

// The area of an overlay's triangles, in square pixels.
float AreaOf(const std::vector<Neuron::OverlayVertex>& _vertices)
{
  float area = 0.0f;
  for (std::size_t first = 0; first + 2 < _vertices.size(); first += 3)
  {
    const Neuron::OverlayVertex& a = _vertices[first];
    const Neuron::OverlayVertex& b = _vertices[first + 1];
    const Neuron::OverlayVertex& c = _vertices[first + 2];
    const float doubled = (b.xPixels - a.xPixels) * (c.yPixels - a.yPixels) - (c.xPixels - a.xPixels) * (b.yPixels - a.yPixels);
    area += (doubled < 0.0f ? -doubled : doubled) * 0.5f;
  }
  return area;
}

int CellsOf(const Game::GlyphRows& _rows)
{
  int cells = 0;
  for (const std::uint8_t row : _rows)
  {
    for (int column = 0; column < Game::GLYPH_COLUMNS; ++column)
    {
      cells += (row >> column) & 1;
    }
  }
  return cells;
}

} // namespace

TEST_CLASS(BlockTextTests)
{
public:
  TEST_METHOD(EveryLetterHasAShapeOfItsOwnInsideItsBox)
  {
    std::set<Game::GlyphRows> shapes;
    for (const char letter : LETTERS)
    {
      const Game::GlyphRows& rows = Game::GlyphOf(letter);
      Assert::IsTrue(CellsOf(rows) > 0);
      for (const std::uint8_t row : rows)
      {
        Assert::IsTrue(row < (1U << Game::GLYPH_COLUMNS));
      }
      shapes.insert(rows);
    }
    Assert::IsTrue(shapes.size() == LETTERS.size());
  }

  TEST_METHOD(SmallLettersAreCapitalsASpaceIsEmptyAndAnUnknownSignIsABlock)
  {
    Assert::IsTrue(Game::GlyphOf('q') == Game::GlyphOf('Q'));
    Assert::IsTrue(CellsOf(Game::GlyphOf(' ')) == 0);
    Assert::IsTrue(CellsOf(Game::GlyphOf('~')) == Game::GLYPH_COLUMNS * Game::GLYPH_ROWS);
    // Each of them only once: no letter was drawn as a block by mistake.
    for (const char letter : LETTERS)
    {
      Assert::IsTrue(CellsOf(Game::GlyphOf(letter)) < Game::GLYPH_COLUMNS * Game::GLYPH_ROWS);
    }
  }

  TEST_METHOD(ALineIsAsWideAsItsLettersAndTheGapsBetweenThem)
  {
    Assert::AreEqual(0.0f, Game::TextWidthPixels("", 3.0f), 0.0f);
    Assert::AreEqual(15.0f, Game::TextWidthPixels("A", 3.0f), 0.0f);
    Assert::AreEqual(33.0f, Game::TextWidthPixels("AB", 3.0f), 0.0f);
    Assert::AreEqual(21.0f, Game::TextHeightPixels(3.0f), 0.0f);
  }

  TEST_METHOD(ACellIsAWholeNumberOfPixelsAndNeverNone)
  {
    Assert::AreEqual(3.0f, Game::TextCellPixels(3.0f, 1.0f), 0.0f);
    Assert::AreEqual(4.0f, Game::TextCellPixels(3.0f, 1.3333f), 0.0f);
    Assert::AreEqual(1.0f, Game::TextCellPixels(2.0f, 0.1f), 0.0f);
  }

  TEST_METHOD(TextCoversItsCellsAndStaysInItsBox)
  {
    for (const char letter : LETTERS)
    {
      std::vector<Neuron::OverlayVertex> vertices;
      const std::string text(1, letter);
      Game::AddText(vertices, text, 100.0f, 40.0f, 3.0f, COLOR);
      Assert::IsTrue(vertices.size() % 3 == 0);
      // Every cell is drawn once: the triangles cover as much as the letter has cells, nine square pixels each.
      Assert::AreEqual(static_cast<float>(CellsOf(Game::GlyphOf(letter))) * 9.0f, AreaOf(vertices), 1.0e-3f);
      for (const Neuron::OverlayVertex& vertex : vertices)
      {
        Assert::IsTrue(vertex.colorSrgb == COLOR);
        Assert::IsTrue(vertex.xPixels >= 100.0f && vertex.xPixels <= 115.0f);
        Assert::IsTrue(vertex.yPixels >= 40.0f && vertex.yPixels <= 61.0f);
      }
    }
  }

  TEST_METHOD(TextIsAddedToWhatIsThereAndASpaceAddsNothing)
  {
    std::vector<Neuron::OverlayVertex> vertices(3);
    Game::AddText(vertices, "   ", 0.0f, 0.0f, 2.0f, COLOR);
    Assert::IsTrue(vertices.size() == 3);
    Game::AddText(vertices, "E", 0.0f, 0.0f, 2.0f, COLOR);
    Assert::IsTrue(vertices.size() > 3);
  }

  TEST_METHOD(TheSecondLetterStartsOneAdvanceAfterTheFirst)
  {
    std::vector<Neuron::OverlayVertex> one;
    std::vector<Neuron::OverlayVertex> two;
    Game::AddText(one, "L", 0.0f, 0.0f, 2.0f, COLOR);
    Game::AddText(two, " L", 0.0f, 0.0f, 2.0f, COLOR);
    Assert::IsTrue(one.size() == two.size());
    for (std::size_t index = 0; index < one.size(); ++index)
    {
      Assert::AreEqual(one[index].xPixels + 12.0f, two[index].xPixels, 0.0f);
      Assert::AreEqual(one[index].yPixels, two[index].yPixels, 0.0f);
    }
  }

  TEST_METHOD(CenteredTextHasItsMiddleWhereItWasAsked)
  {
    std::vector<Neuron::OverlayVertex> vertices;
    Game::AddCenteredText(vertices, "HUB", 500.0f, 10.0f, 2.0f, COLOR);
    float left = 1.0e9f;
    float right = -1.0e9f;
    for (const Neuron::OverlayVertex& vertex : vertices)
    {
      left = vertex.xPixels < left ? vertex.xPixels : left;
      right = vertex.xPixels > right ? vertex.xPixels : right;
    }
    Assert::AreEqual(500.0f, (left + right) * 0.5f, 1.0f);
  }
};

} // namespace GameAppTests
