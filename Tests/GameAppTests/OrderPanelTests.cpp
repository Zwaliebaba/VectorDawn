#include "pch.h"

#include "OrderPanel.h"

#include "GroundFile.h"
#include "OrderGuide.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

namespace
{

constexpr std::uint32_t WIDTH_PIXELS = 1920;
constexpr std::uint32_t HEIGHT_PIXELS = 1080;

Game::Arena OrderLand()
{
  return Game::MakeLandscapeArena(Game::Heightfield::Flat({.cellsX = 200, .cellsZ = 200, .spacingMeters = 2.0f}, 0.0f),
                                  Game::ParsePlaces("Hub 60 60 0\nPad.001 300 60 0\nPad.002 60 300 0\nPad.003 300 300 0\n"));
}

Game::OrderBoard FullBoard()
{
  Game::OrderBoard board;
  board.offers = {Game::OrderOffer{.site = 0, .strength = 2, .reward = 200}, Game::OrderOffer{.site = 1, .strength = 5, .reward = 500},
                  Game::OrderOffer{.site = 2, .strength = 1, .reward = 100}};
  board.offerCount = 3;
  return board;
}

// Put the pointer of an open panel on a point of the picture.
void PointAt(Game::OrderPanel& _panel, float _x, float _y)
{
  _panel.MovePointer(_x - _panel.PointerX(), _y - _panel.PointerY(), WIDTH_PIXELS, HEIGHT_PIXELS);
}

std::size_t CountOf(const std::vector<Neuron::OverlayVertex>& _vertices, std::uint32_t _color)
{
  std::size_t count = 0;
  for (const Neuron::OverlayVertex& vertex : _vertices)
  {
    count += vertex.colorSrgb == _color ? 1U : 0U;
  }
  return count;
}

} // namespace

TEST_CLASS(OrderPanelTests)
{
public:
  TEST_METHOD(ThePanelIsInTheMiddleWithARowForEachOfferInside)
  {
    for (const auto& [width, height] : {std::pair{1920U, 1080U}, std::pair{2560U, 1440U}, std::pair{1280U, 720U}, std::pair{800U, 600U},
                                        std::pair{640U, 480U}, std::pair{3440U, 1440U}})
    {
      const Game::OrderPanelLayout layout = Game::LayOutOrderPanel(width, height);
      Assert::IsTrue(layout.panel.left >= 0.0f && layout.panel.right <= static_cast<float>(width));
      Assert::IsTrue(layout.panel.top >= 0.0f && layout.panel.bottom <= static_cast<float>(height));
      Assert::AreEqual(static_cast<float>(width) * 0.5f, (layout.panel.left + layout.panel.right) * 0.5f, 1.0f);
      Assert::AreEqual(static_cast<float>(height) * 0.5f, (layout.panel.top + layout.panel.bottom) * 0.5f, 1.0f);
      float above = layout.panel.top;
      for (const Game::HudRect& row : layout.rows)
      {
        Assert::IsTrue(row.left > layout.panel.left && row.right < layout.panel.right);
        Assert::IsTrue(row.top > above && row.bottom > row.top && row.bottom < layout.panel.bottom);
        above = row.bottom;
      }
    }
  }

  TEST_METHOD(ItOpensWithThePointerInTheMiddleAndKeepsItInThePicture)
  {
    Game::OrderPanel panel;
    Assert::IsFalse(panel.IsOpen());
    panel.Open(WIDTH_PIXELS, HEIGHT_PIXELS);
    Assert::IsTrue(panel.IsOpen());
    Assert::AreEqual(960.0f, panel.PointerX(), 0.0f);
    Assert::AreEqual(540.0f, panel.PointerY(), 0.0f);
    panel.MovePointer(25.0f, -40.0f, WIDTH_PIXELS, HEIGHT_PIXELS);
    Assert::AreEqual(985.0f, panel.PointerX(), 0.0f);
    Assert::AreEqual(500.0f, panel.PointerY(), 0.0f);
    panel.MovePointer(1.0e6f, 1.0e6f, WIDTH_PIXELS, HEIGHT_PIXELS);
    Assert::AreEqual(1919.0f, panel.PointerX(), 0.0f);
    Assert::AreEqual(1079.0f, panel.PointerY(), 0.0f);
    panel.MovePointer(-1.0e6f, -1.0e6f, WIDTH_PIXELS, HEIGHT_PIXELS);
    Assert::AreEqual(0.0f, panel.PointerX(), 0.0f);
    Assert::AreEqual(0.0f, panel.PointerY(), 0.0f);
    panel.Close();
    Assert::IsFalse(panel.IsOpen());
  }

  TEST_METHOD(ThePointerPicksTheOfferItIsOn)
  {
    const Game::OrderPanelLayout layout = Game::LayOutOrderPanel(WIDTH_PIXELS, HEIGHT_PIXELS);
    const Game::OrderBoard board = FullBoard();
    Game::OrderPanel panel;
    panel.Open(WIDTH_PIXELS, HEIGHT_PIXELS);
    for (std::size_t index = 0; index < Game::BOARD_OFFERS; ++index)
    {
      const Game::HudRect& row = layout.rows[index];
      PointAt(panel, (row.left + row.right) * 0.5f, (row.top + row.bottom) * 0.5f);
      Assert::IsTrue(panel.Pointed(WIDTH_PIXELS, HEIGHT_PIXELS, board) == index);
    }
    // Between two rows, on the title and off the panel there is nothing to take.
    PointAt(panel, layout.rows[0].left + 10.0f, (layout.rows[0].bottom + layout.rows[1].top) * 0.5f);
    Assert::IsFalse(panel.Pointed(WIDTH_PIXELS, HEIGHT_PIXELS, board).has_value());
    PointAt(panel, layout.panel.left + 40.0f, layout.panel.top + 30.0f);
    Assert::IsFalse(panel.Pointed(WIDTH_PIXELS, HEIGHT_PIXELS, board).has_value());
    PointAt(panel, 5.0f, 5.0f);
    Assert::IsFalse(panel.Pointed(WIDTH_PIXELS, HEIGHT_PIXELS, board).has_value());
  }

  TEST_METHOD(NothingCanBeTakenWhileAnOrderIsOutOrThePanelIsClosedOrTheRowIsEmpty)
  {
    const Game::OrderPanelLayout layout = Game::LayOutOrderPanel(WIDTH_PIXELS, HEIGHT_PIXELS);
    Game::OrderBoard board = FullBoard();
    Game::OrderPanel panel;
    panel.Open(WIDTH_PIXELS, HEIGHT_PIXELS);
    PointAt(panel, layout.rows[2].left + 20.0f, layout.rows[2].top + 20.0f);
    Assert::IsTrue(panel.Pointed(WIDTH_PIXELS, HEIGHT_PIXELS, board) == std::size_t{2});

    board.offerCount = 2;
    Assert::IsFalse(panel.Pointed(WIDTH_PIXELS, HEIGHT_PIXELS, board).has_value());
    board.offerCount = 3;
    board.stage = Game::OrderStage::Out;
    Assert::IsFalse(panel.Pointed(WIDTH_PIXELS, HEIGHT_PIXELS, board).has_value());
    board.stage = Game::OrderStage::None;
    panel.Close();
    Assert::IsFalse(panel.Pointed(WIDTH_PIXELS, HEIGHT_PIXELS, board).has_value());
  }

  TEST_METHOD(AClosedPanelDrawsNothingAndAnOpenOneFitsTheOverlay)
  {
    const Game::Arena arena = OrderLand();
    Game::OrderBoard board = FullBoard();
    board.completed = 12;
    board.failed = 34;
    Game::OrderPanel panel;
    std::vector<Neuron::OverlayVertex> vertices(3);
    panel.Build(WIDTH_PIXELS, HEIGHT_PIXELS, board, arena, vertices);
    Assert::IsTrue(vertices.size() == 3);

    for (const auto& [width, height] : {std::pair{1920U, 1080U}, std::pair{3840U, 2160U}, std::pair{640U, 480U}})
    {
      panel.Open(width, height);
      for (const Game::OrderStage stage : {Game::OrderStage::None, Game::OrderStage::Out})
      {
        board.stage = stage;
        board.active = board.offers[1];
        vertices.assign(3, {});
        panel.Build(width, height, board, arena, vertices);
        Assert::IsTrue(vertices.size() > 3 && vertices.size() % 3 == 0);
        // With the fight's HUD beside it, which is a few hundred vertices, it stays under what an overlay holds.
        Assert::IsTrue(vertices.size() < Neuron::MAX_OVERLAY_VERTICES * 3 / 4);
        // Everything but the pointer is inside the panel.
        const Game::OrderPanelLayout layout = Game::LayOutOrderPanel(width, height);
        for (std::size_t index = 3; index + 6 < vertices.size(); ++index)
        {
          Assert::IsTrue(vertices[index].xPixels >= layout.panel.left && vertices[index].xPixels <= layout.panel.right);
          Assert::IsTrue(vertices[index].yPixels >= layout.panel.top && vertices[index].yPixels <= layout.panel.bottom);
        }
      }
    }
  }

  TEST_METHOD(ThePointedRowIsLitAndAnOrderThatIsOutDimsTheOffers)
  {
    const Game::Arena arena = OrderLand();
    const Game::OrderPanelLayout layout = Game::LayOutOrderPanel(WIDTH_PIXELS, HEIGHT_PIXELS);
    Game::OrderBoard board = FullBoard();
    Game::OrderPanel panel;
    panel.Open(WIDTH_PIXELS, HEIGHT_PIXELS);
    PointAt(panel, 5.0f, 5.0f);
    std::vector<Neuron::OverlayVertex> away;
    panel.Build(WIDTH_PIXELS, HEIGHT_PIXELS, board, arena, away);
    PointAt(panel, layout.rows[1].left + 30.0f, layout.rows[1].top + 30.0f);
    std::vector<Neuron::OverlayVertex> pointed;
    panel.Build(WIDTH_PIXELS, HEIGHT_PIXELS, board, arena, pointed);
    // The row under the pointer gets an edge in the terminal's color.
    Assert::IsTrue(CountOf(pointed, Game::ORDER_COLOR) > CountOf(away, Game::ORDER_COLOR));

    // The strength of each offer is as many lit pips: 2, 5 and 1 of them, a rectangle each, with the title and the edge of the panel besides.
    board.stage = Game::OrderStage::Out;
    board.active = board.offers[0];
    std::vector<Neuron::OverlayVertex> out;
    panel.Build(WIDTH_PIXELS, HEIGHT_PIXELS, board, arena, out);
    // The names of the offers are no longer in the bright color.
    Assert::IsTrue(CountOf(out, Game::ORDER_TEXT_COLOR) < CountOf(away, Game::ORDER_TEXT_COLOR));
    Assert::IsTrue(CountOf(out, Game::ORDER_DIM_COLOR) > CountOf(away, Game::ORDER_DIM_COLOR));
  }
};

} // namespace GameAppTests
