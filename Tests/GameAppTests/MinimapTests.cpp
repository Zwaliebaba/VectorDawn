#include "pch.h"

#include "Minimap.h"

#include "GroundFile.h"
#include "HudIcon.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

using namespace DirectX;
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

namespace
{

// The middle of the map in a picture of 1920 by 1080.
constexpr float MAP_X_PIXELS = 1786.0f;
constexpr float MAP_Y_PIXELS = 126.0f;

Game::Arena OrderLand()
{
  return Game::MakeLandscapeArena(Game::Heightfield::Flat({.cellsX = 200, .cellsZ = 200, .spacingMeters = 2.0f}, 0.0f),
                                  Game::ParsePlaces("Hub 200 200 0\nPad.001 200 260 0\nPad.002 260 200 0\nPad.003 380 200 0\n"));
}

std::vector<Neuron::OverlayVertex> MapAt(const Game::Arena& _arena, const Game::OrderBoard& _board, const XMFLOAT3& _feet,
                                         float _yawRadians = 0.0f)
{
  std::vector<Neuron::OverlayVertex> vertices;
  Game::HudPainter painter(vertices, 1.0f, true);
  Game::AddMinimap(painter, Game::LayOutHud(1920, 1080), _arena, _board, _feet, _yawRadians);
  return vertices;
}

// Where the middle of an icon is from the middle of the map, or far away when it is not there.
XMFLOAT2 AwayOf(const std::vector<Neuron::OverlayVertex>& _vertices, Game::HudIcon _icon)
{
  XMFLOAT2 sum{};
  std::size_t count = 0;
  for (const Neuron::OverlayVertex& vertex : _vertices)
  {
    if (vertex.iconLayer == Game::LayerOf(_icon))
    {
      // The two corners the triangles share count twice, and lie across the middle from each other.
      sum.x += vertex.xPixels;
      sum.y += vertex.yPixels;
      ++count;
    }
  }
  if (count == 0)
  {
    return {9999.0f, 9999.0f};
  }
  return {sum.x / static_cast<float>(count) - MAP_X_PIXELS, sum.y / static_cast<float>(count) - MAP_Y_PIXELS};
}

} // namespace

TEST_CLASS(MinimapTests)
{
public:
  TEST_METHOD(NorthIsUpAndEastIsRight)
  {
    const Game::Arena arena = OrderLand();
    Game::OrderBoard board;
    board.stage = Game::OrderStage::Out;
    // 60 meters of the 100 the map reaches, which are 104 pixels.
    board.active.site = 0;
    XMFLOAT2 away = AwayOf(MapAt(arena, board, {200.0f, 0.0f, 200.0f}), Game::HudIcon::OrderClear);
    Assert::AreEqual(0.0f, away.x, 1.0f);
    Assert::AreEqual(-62.4f, away.y, 1.0f);
    board.active.site = 1;
    away = AwayOf(MapAt(arena, board, {200.0f, 0.0f, 200.0f}), Game::HudIcon::OrderClear);
    Assert::AreEqual(62.4f, away.x, 1.0f);
    Assert::AreEqual(0.0f, away.y, 1.0f);
  }

  TEST_METHOD(AMarkFartherThanTheMapReachesWaitsAtItsEdge)
  {
    const Game::Arena arena = OrderLand();
    Game::OrderBoard board;
    board.stage = Game::OrderStage::Out;
    board.active.site = 2;
    const std::vector<Neuron::OverlayVertex> vertices = MapAt(arena, board, {200.0f, 0.0f, 200.0f});
    const XMFLOAT2 away = AwayOf(vertices, Game::HudIcon::OrderClear);
    Assert::IsTrue(away.x > 75.0f && away.x < 104.0f);
    Assert::AreEqual(0.0f, away.y, 1.0f);
    // An arrow past it, which the hub in the middle has no need of.
    const auto arrows = std::ranges::count_if(vertices, [](const Neuron::OverlayVertex& _vertex)
                                              { return _vertex.colorSrgb == Game::HUD_LIME_COLOR && _vertex.iconLayer < 0.0f; });
    Assert::IsTrue(arrows == 3);
    // Nothing leaves the map.
    for (const Neuron::OverlayVertex& vertex : vertices)
    {
      Assert::IsTrue(std::fabs(vertex.xPixels - MAP_X_PIXELS) < 112.0f && std::fabs(vertex.yPixels - MAP_Y_PIXELS) < 112.0f);
    }
  }

  TEST_METHOD(TheOtherSitesArePaleSquaresAndOnlyTheOrdersIsMarked)
  {
    const Game::Arena arena = OrderLand();
    Game::OrderBoard board;
    const auto pale = [&](const Game::OrderBoard& _board)
    { return std::ranges::count(MapAt(arena, _board, {200.0f, 0.0f, 200.0f}), Game::HUD_PALE_COLOR, &Neuron::OverlayVertex::colorSrgb); };
    const auto none = pale(board);
    board.stage = Game::OrderStage::Out;
    board.active.site = 0;
    // Two sites are in reach. One becomes the order's mark.
    Assert::IsTrue(pale(board) == none - 6);
  }

  TEST_METHOD(TheGroundIsTheReliefAroundThePlayer)
  {
    const Game::Arena arena = OrderLand();
    float left = 1.0f;
    float right = 0.0f;
    float top = 1.0f;
    float bottom = 0.0f;
    for (const Neuron::OverlayVertex& vertex : MapAt(arena, {}, {100.0f, 0.0f, 200.0f}))
    {
      if (vertex.iconLayer == Neuron::OVERLAY_PICTURE_LAYER)
      {
        left = std::min(left, vertex.iconAcross);
        right = std::max(right, vertex.iconAcross);
        top = std::min(top, vertex.iconDown);
        bottom = std::max(bottom, vertex.iconDown);
      }
    }
    // 100 meters to each side of a point a quarter across land of 400 meters.
    Assert::AreEqual(0.0f, left, 0.01f);
    Assert::AreEqual(0.5f, right, 0.01f);
    Assert::AreEqual(0.25f, top, 0.01f);
    Assert::AreEqual(0.75f, bottom, 0.01f);
  }

  TEST_METHOD(TheArrowTurnsWithThePlayer)
  {
    const Game::Arena arena = OrderLand();
    const auto tipOf = [&](float _yawRadians)
    {
      // The arrow is the last thing before the letter: its tip is the first corner of its first triangle.
      const std::vector<Neuron::OverlayVertex> vertices = MapAt(arena, {}, {60.0f, 0.0f, 60.0f}, _yawRadians);
      XMFLOAT2 farthest{};
      for (const Neuron::OverlayVertex& vertex : vertices)
      {
        const float x = vertex.xPixels - MAP_X_PIXELS;
        const float y = vertex.yPixels - MAP_Y_PIXELS;
        if (vertex.colorSrgb == Game::HUD_PALE_COLOR && std::hypot(x, y) < 20.0f && std::hypot(x, y) > std::hypot(farthest.x, farthest.y))
        {
          farthest = {x, y};
        }
      }
      return farthest;
    };
    Assert::AreEqual(-13.0f, tipOf(0.0f).y, 0.01f);
    Assert::AreEqual(13.0f, tipOf(XM_PIDIV2).x, 0.01f);
  }
};

} // namespace GameAppTests
