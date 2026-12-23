#include "pch.h"

#include "FacetGround.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

using namespace DirectX;
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameCommonTests
{

namespace
{

// A roof of two facets over a square of 20 m from (10, 30): level at 5 m along its west edge, and rising east of
// the diagonal to 15 m in the south-east corner.
[[nodiscard]] std::vector<Game::SolidTriangle> Roof()
{
  const XMFLOAT3 southWest{10.0f, 5.0f, 30.0f};
  const XMFLOAT3 southEast{30.0f, 15.0f, 30.0f};
  const XMFLOAT3 northWest{10.0f, 5.0f, 50.0f};
  const XMFLOAT3 northEast{30.0f, 5.0f, 50.0f};
  return {{.first = southWest, .second = northWest, .third = northEast}, {.first = southWest, .second = northEast, .third = southEast}};
}

// A slope of facets that rises one meter for every two toward +X, cut into strips of uneven width.
[[nodiscard]] std::vector<Game::SolidTriangle> Slope()
{
  constexpr std::array<float, 6> EDGES{-40.0f, -31.0f, -9.5f, 3.0f, 22.0f, 40.0f};
  std::vector<Game::SolidTriangle> facets;
  facets.reserve((EDGES.size() - 1) * 2);
  for (std::size_t strip = 0; strip + 1 < EDGES.size(); ++strip)
  {
    const float west = EDGES[strip];
    const float east = EDGES[strip + 1];
    const XMFLOAT3 southWest{west, west * 0.5f, -40.0f};
    const XMFLOAT3 southEast{east, east * 0.5f, -40.0f};
    const XMFLOAT3 northWest{west, west * 0.5f, 40.0f};
    const XMFLOAT3 northEast{east, east * 0.5f, 40.0f};
    facets.push_back({.first = southWest, .second = northWest, .third = northEast});
    facets.push_back({.first = southWest, .second = northEast, .third = southEast});
  }
  return facets;
}

} // namespace

TEST_CLASS(FacetGroundTests)
{
public:
  TEST_METHOD(TheGroundReachesAsFarAsItsFacets)
  {
    const Game::FacetGround ground(Roof());
    Assert::AreEqual(10.0f, ground.MinXMeters());
    Assert::AreEqual(30.0f, ground.MaxXMeters());
    Assert::AreEqual(30.0f, ground.MinZMeters());
    Assert::AreEqual(50.0f, ground.MaxZMeters());
    Assert::AreEqual(std::size_t{2}, ground.Facets().size());
  }

  TEST_METHOD(TheHeightIsThatOfTheFacetAPlaceIsOver)
  {
    const Game::FacetGround ground(Roof());
    // North-west of the diagonal the roof is level.
    Assert::AreEqual(5.0f, ground.HeightMeters(12.0f, 48.0f), 1.0e-4f);
    // South-east of it: 5 m on the diagonal, 15 m in the corner, so halfway between them 10 m.
    Assert::AreEqual(15.0f, ground.HeightMeters(30.0f, 30.0f), 1.0e-4f);
    Assert::AreEqual(10.0f, ground.HeightMeters(25.0f, 35.0f), 1.0e-4f);
    // On the edge the two facets share, either answer is the same.
    Assert::AreEqual(5.0f, ground.HeightMeters(20.0f, 40.0f), 1.0e-4f);
  }

  TEST_METHOD(APlaceOutsideTakesTheHeightOfTheNearestEdge)
  {
    const Game::FacetGround ground(Roof());
    Assert::AreEqual(15.0f, ground.HeightMeters(500.0f, -500.0f), 1.0e-4f);
    Assert::AreEqual(5.0f, ground.HeightMeters(-500.0f, 40.0f), 1.0e-4f);
  }

  TEST_METHOD(TheSlopeIsThatOfTheFacet)
  {
    const Game::FacetGround roof(Roof());
    const XMFLOAT2 level = roof.SlopeAt(12.0f, 48.0f);
    Assert::AreEqual(0.0f, level.x, 1.0e-5f);
    Assert::AreEqual(0.0f, level.y, 1.0e-5f);
    // The other facet rises 10 m over 20 m toward +X at its south edge, and falls as much toward +Z at its east edge.
    const XMFLOAT2 steep = roof.SlopeAt(28.0f, 33.0f);
    Assert::AreEqual(0.5f, steep.x, 1.0e-5f);
    Assert::AreEqual(-0.5f, steep.y, 1.0e-5f);
  }

  TEST_METHOD(EveryPlaceOverManyFacetsHasTheHeightOfTheSlope)
  {
    // Facets that are wider than a square, narrower than one, and that meet on lines no square ends at.
    const Game::FacetGround ground(Slope());
    for (int stepZ = -79; stepZ < 80; stepZ += 7)
    {
      for (int stepX = -160; stepX <= 160; ++stepX)
      {
        const float x = static_cast<float>(stepX) * 0.25f;
        const float z = static_cast<float>(stepZ) * 0.5f;
        Assert::AreEqual(x * 0.5f, ground.HeightMeters(x, z), 1.0e-3f);
        Assert::AreEqual(0.5f, ground.SlopeAt(x, z).x, 1.0e-4f);
      }
    }
  }

  TEST_METHOD(ARayStopsWhereItGoesUnderTheSurface)
  {
    const Game::FacetGround ground(Slope());
    // Straight down from 30 m over the place where the slope is at 10 m.
    const std::optional<float> down = ground.RayMeters(XMVectorSet(20.0f, 30.0f, 0.0f, 0.0f), XMVectorSet(0.0f, -1.0f, 0.0f, 0.0f), 100.0f);
    Assert::IsTrue(down.has_value());
    Assert::AreEqual(20.0f, down.value_or(0.0f), 0.01f);
    // Level toward +X at 5 m, from where the slope is at -10 m: it meets the slope where that is at 5 m, 30 m on.
    const std::optional<float> along = ground.RayMeters(XMVectorSet(-20.0f, 5.0f, 3.0f, 0.0f), XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f), 100.0f);
    Assert::IsTrue(along.has_value());
    Assert::AreEqual(30.0f, along.value_or(0.0f), 0.01f);
    // The same ray stopped short of it, one that climbs away, and one that starts under the ground.
    Assert::IsFalse(ground.RayMeters(XMVectorSet(-20.0f, 5.0f, 3.0f, 0.0f), XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f), 29.0f).has_value());
    Assert::IsFalse(ground.RayMeters(XMVectorSet(-20.0f, 5.0f, 3.0f, 0.0f), XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f), 100.0f).has_value());
    Assert::AreEqual(0.0f,
                     ground.RayMeters(XMVectorSet(0.0f, -3.0f, 0.0f, 0.0f), XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f), 100.0f).value_or(-1.0f));
  }

  TEST_METHOD(TheGridMadeFromItHasItsHeights)
  {
    const Game::FacetGround ground(Slope());
    const Game::Heightfield::Desc desc{.cellsX = 40, .cellsZ = 40, .spacingMeters = 2.0f, .originXMeters = -40.0f, .originZMeters = -40.0f};
    const Game::Heightfield grid = ground.OnGrid(desc);
    Assert::AreEqual(-20.0f, grid.SampleMeters(0, 0), 1.0e-3f);
    Assert::AreEqual(20.0f, grid.SampleMeters(40, 40), 1.0e-3f);
    Assert::AreEqual(1.0f, grid.SampleMeters(21, 7), 1.0e-3f);
    // A slope that is one flat is the same on a grid everywhere.
    Assert::AreEqual(ground.HeightMeters(3.3f, -12.7f), grid.HeightMeters(3.3f, -12.7f), 1.0e-3f);
  }

  TEST_METHOD(AFacetOnItsEdgeIsOverNoPlace)
  {
    std::vector<Game::SolidTriangle> facets = Roof();
    facets.push_back({.first = {20.0f, 0.0f, 40.0f}, .second = {20.0f, 90.0f, 40.0f}, .third = {20.0f, 90.0f, 45.0f}});
    const Game::FacetGround ground(std::move(facets));
    Assert::AreEqual(5.0f, ground.HeightMeters(20.0f, 42.0f), 1.0e-4f);
  }

  TEST_METHOD(GroundWithoutFacetsIsLevelAtZero)
  {
    const Game::FacetGround ground({});
    Assert::AreEqual(0.0f, ground.HeightMeters(3.0f, 4.0f));
    Assert::AreEqual(0.0f, ground.SlopeAt(3.0f, 4.0f).x);
    Assert::IsFalse(ground.RayMeters(XMVectorSet(0.0f, 5.0f, 0.0f, 0.0f), XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f), 10.0f).has_value());
  }
};

} // namespace GameCommonTests
