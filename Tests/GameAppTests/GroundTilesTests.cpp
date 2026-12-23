#include "pch.h"

#include "ArenaMesh.h"
#include "GroundTiles.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <utility>
#include <vector>

using namespace DirectX;
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

namespace
{

constexpr float SPACING_METERS = 2.0f;
constexpr float TILE_METERS = static_cast<float>(Game::TILE_CELLS) * SPACING_METERS;

// Ground of `_tilesX` by `_tilesZ` tiles whose height is `_heightAt` of a place in meters.
template <typename HeightAt> [[nodiscard]] Game::Heightfield GroundOf(std::uint32_t _tilesX, std::uint32_t _tilesZ, HeightAt _heightAt)
{
  const Game::Heightfield::Desc desc{.cellsX = _tilesX * Game::TILE_CELLS,
                                     .cellsZ = _tilesZ * Game::TILE_CELLS,
                                     .spacingMeters = SPACING_METERS,
                                     .originXMeters = -100.0f,
                                     .originZMeters = 40.0f};
  std::vector<float> heights;
  heights.reserve(std::size_t{desc.cellsX + 1} * (desc.cellsZ + 1));
  for (std::uint32_t z = 0; z <= desc.cellsZ; ++z)
  {
    for (std::uint32_t x = 0; x <= desc.cellsX; ++x)
    {
      heights.push_back(_heightAt(desc.originXMeters + static_cast<float>(x) * SPACING_METERS,
                                  desc.originZMeters + static_cast<float>(z) * SPACING_METERS));
    }
  }
  return Game::Heightfield(desc, std::move(heights));
}

// Hills with a period that no version's step divides, steep enough to be brown in places.
[[nodiscard]] float Hills(float _xMeters, float _zMeters)
{
  return 9.0f * std::sin(_xMeters * 0.071f) + 6.0f * std::cos(_zMeters * 0.113f) + 0.02f * _xMeters;
}

[[nodiscard]] XMVECTOR XM_CALLCONV CornerOf(const Game::GroundTile& _tile, const std::vector<XMFLOAT2>& _places, std::uint16_t _vertex)
{
  return XMVectorSet(_tile.firstXMeters + _places[_vertex].x, _tile.heightsMeters[_vertex], _tile.firstZMeters + _places[_vertex].y, 0.0f);
}

[[nodiscard]] XMVECTOR XM_CALLCONV NormalOf(const Game::TileFace& _face)
{
  const float east = static_cast<float>(_face.normalEast) / 32767.0f;
  const float north = static_cast<float>(_face.normalNorth) / 32767.0f;
  return XMVectorSet(east, std::sqrt(std::max(0.0f, 1.0f - east * east - north * north)), north, 0.0f);
}

} // namespace

TEST_CLASS(GroundTilesTests)
{
public:
  TEST_METHOD(AVersionHasTwoTrianglesACellAndTwoUnderEachCellOfEdge)
  {
    Assert::AreEqual(128U * 128U * 2U + 4U * 128U * 2U, Game::TileTrianglesOf(0));
    Assert::AreEqual(16U * 16U * 2U + 4U * 16U * 2U, Game::TileTrianglesOf(3));
    Assert::AreEqual(std::size_t{Game::TILE_TRIANGLES} * 3, Game::MakeTileIndices().size());
    Assert::AreEqual(std::size_t{Game::TILE_VERTICES}, Game::MakeTilePlaces(SPACING_METERS).size());
  }

  TEST_METHOD(TheNearestVersionIsTheGroundStoodOn)
  {
    // The middle of every triangle of version 0 lies on the surface that movement and shots are tested against.
    const Game::Heightfield ground = GroundOf(2, 1, Hills);
    const std::vector<Game::GroundTile> tiles = Game::MakeGroundTiles(ground);
    const std::vector<XMFLOAT2> places = Game::MakeTilePlaces(SPACING_METERS);
    const std::vector<std::uint16_t> indices = Game::MakeTileIndices();
    Assert::AreEqual(std::size_t{2}, tiles.size());
    for (const Game::GroundTile& tile : tiles)
    {
      for (std::uint32_t triangle = 0; triangle < Game::TILE_CELLS * Game::TILE_CELLS * 2; ++triangle)
      {
        const XMVECTOR middle = XMVectorScale(XMVectorAdd(XMVectorAdd(CornerOf(tile, places, indices[std::size_t{triangle} * 3]),
                                                                      CornerOf(tile, places, indices[std::size_t{triangle} * 3 + 1])),
                                                          CornerOf(tile, places, indices[std::size_t{triangle} * 3 + 2])),
                                              1.0f / 3.0f);
        Assert::AreEqual(ground.HeightMeters(XMVectorGetX(middle), XMVectorGetZ(middle)), XMVectorGetY(middle), 0.001f);
      }
    }
  }

  TEST_METHOD(EveryTriangleOfTheGroundFacesUpAndEverySkirtAwayFromItsTile)
  {
    const Game::Heightfield ground = GroundOf(1, 1, Hills);
    const Game::GroundTile tile = Game::MakeGroundTiles(ground).front();
    const std::vector<XMFLOAT2> places = Game::MakeTilePlaces(SPACING_METERS);
    const std::vector<std::uint16_t> indices = Game::MakeTileIndices();
    const XMVECTOR tileMiddle = XMVectorSet(tile.firstXMeters + TILE_METERS * 0.5f, 0.0f, tile.firstZMeters + TILE_METERS * 0.5f, 0.0f);
    for (std::uint32_t version = 0; version < Game::TILE_VERSION_COUNT; ++version)
    {
      const std::uint32_t first = Game::FirstTileTriangleOf(version);
      const std::uint32_t groundTriangles = Game::TileCellsOf(version) * Game::TileCellsOf(version) * 2;
      for (std::uint32_t triangle = 0; triangle < Game::TileTrianglesOf(version); ++triangle)
      {
        const std::size_t corner = std::size_t{first + triangle} * 3;
        const XMVECTOR a = CornerOf(tile, places, indices[corner]);
        const XMVECTOR b = CornerOf(tile, places, indices[corner + 1]);
        const XMVECTOR c = CornerOf(tile, places, indices[corner + 2]);
        const XMVECTOR facing = XMVector3Normalize(XMVector3Cross(XMVectorSubtract(b, a), XMVectorSubtract(c, a)));
        if (triangle < groundTriangles)
        {
          Assert::IsTrue(XMVectorGetY(facing) > 0.0f);
          // The record holds the normal the triangle has.
          Assert::IsTrue(XMVectorGetX(XMVector3Dot(facing, NormalOf(tile.faces[first + triangle]))) > 0.9999f);
        }
        else
        {
          Assert::AreEqual(0.0f, XMVectorGetY(facing), 0.0001f);
          const XMVECTOR outward = XMVectorSetY(XMVectorSubtract(a, tileMiddle), 0.0f);
          Assert::IsTrue(XMVectorGetX(XMVector3Dot(facing, outward)) > 0.0f);
        }
      }
    }
  }

  TEST_METHOD(ASkirtIsLitAndColoredAsTheGroundItHangsFrom)
  {
    const Game::Heightfield ground = GroundOf(1, 1, Hills);
    const Game::GroundTile tile = Game::MakeGroundTiles(ground).front();
    const std::vector<std::uint16_t> indices = Game::MakeTileIndices();
    for (std::uint32_t version = 0; version < Game::TILE_VERSION_COUNT; ++version)
    {
      const std::uint32_t first = Game::FirstTileTriangleOf(version);
      const std::uint32_t groundTriangles = Game::TileCellsOf(version) * Game::TileCellsOf(version) * 2;
      for (std::uint32_t triangle = groundTriangles; triangle < Game::TileTrianglesOf(version); ++triangle)
      {
        // The two corners of a skirt's triangle that are on the grid belong to one triangle of the ground with the same record.
        std::array<std::uint16_t, 2> shared{};
        std::size_t sharedCount = 0;
        for (std::size_t corner = 0; corner < 3; ++corner)
        {
          const std::uint16_t vertex = indices[std::size_t{first + triangle} * 3 + corner];
          if (vertex < Game::TILE_GRID_VERTICES && sharedCount < shared.size())
          {
            shared[sharedCount++] = vertex;
          }
        }
        const std::uint32_t pair = groundTriangles + (triangle - groundTriangles) / 2 * 2;
        const Game::TileFace& face = tile.faces[first + triangle];
        Assert::IsTrue(sharedCount >= 1);
        // Both triangles of one length of skirt carry the same record.
        Assert::AreEqual(tile.faces[first + pair].colorSrgb, face.colorSrgb);
        Assert::AreEqual(tile.faces[first + pair].normalEast, tile.faces[first + pair + 1].normalEast);
        bool found = false;
        for (std::uint32_t above = 0; above < groundTriangles && !found; ++above)
        {
          const std::uint16_t* const corners = &indices[std::size_t{first + above} * 3];
          const bool hasFirst = std::find(corners, corners + 3, shared[0]) != corners + 3;
          const Game::TileFace& candidate = tile.faces[first + above];
          found = hasFirst && candidate.colorSrgb == face.colorSrgb && candidate.normalEast == face.normalEast &&
                  candidate.normalNorth == face.normalNorth;
        }
        Assert::IsTrue(found);
      }
    }
  }

  TEST_METHOD(LevelGroundHasNoErrorAndIsDrawnInItsLastVersion)
  {
    const Game::Heightfield ground = GroundOf(1, 1, [](float, float) { return 3.0f; });
    const Game::GroundTile tile = Game::MakeGroundTiles(ground).front();
    for (const float error : tile.errorMeters)
    {
      Assert::AreEqual(0.0f, error, 0.0f);
    }
    Assert::AreEqual(Game::TILE_VERSION_COUNT - 1, Game::PickTileVersion(tile.errorMeters, 1.0f, 988.0f, 1.0f));
  }

  TEST_METHOD(TheErrorOfAVersionIsHowFarItLeavesTheGround)
  {
    // One sample stands 5 m high at an odd place: every later version skips it, and none adds anything of its own.
    const Game::Heightfield ground = GroundOf(
      1, 1, [](float _x, float _z) { return _x == -100.0f + 7.0f * SPACING_METERS && _z == 40.0f + 9.0f * SPACING_METERS ? 5.0f : 0.0f; });
    const Game::GroundTile tile = Game::MakeGroundTiles(ground).front();
    Assert::AreEqual(0.0f, tile.errorMeters[0], 0.0f);
    for (std::uint32_t version = 1; version < Game::TILE_VERSION_COUNT; ++version)
    {
      Assert::AreEqual(5.0f, tile.errorMeters[version], 0.0001f);
    }
    Assert::AreEqual(5.0f, tile.highestMeters, 0.0f);
    Assert::AreEqual(0.0f, tile.lowestMeters, 0.0f);
  }

  TEST_METHOD(ErrorsGrowWithTheVersionOnHills)
  {
    const Game::Heightfield ground = GroundOf(1, 1, Hills);
    const Game::GroundTile tile = Game::MakeGroundTiles(ground).front();
    Assert::IsTrue(tile.errorMeters[1] > 0.0f);
    Assert::IsTrue(tile.errorMeters[2] > tile.errorMeters[1]);
    Assert::IsTrue(tile.errorMeters[3] > tile.errorMeters[2]);
  }

  TEST_METHOD(AVersionIsPickedWhenItsErrorIsWithinAPixel)
  {
    // A camera that sees one radian at 1080 pixels has 988 pixels to a meter at one meter (Design/06-open-world.md).
    const float pixelsPerMeter = Game::PixelsPerMeterAtOneMeter(1.0f, 1080);
    Assert::AreEqual(988.0f, pixelsPerMeter, 1.0f);
    const std::array<float, Game::TILE_VERSION_COUNT> errors{0.0f, 0.1f, 0.4f, 1.6f};
    Assert::AreEqual(0U, Game::PickTileVersion(errors, 50.0f, pixelsPerMeter, 1.0f));
    Assert::AreEqual(1U, Game::PickTileVersion(errors, 100.0f, pixelsPerMeter, 1.0f));
    Assert::AreEqual(2U, Game::PickTileVersion(errors, 400.0f, pixelsPerMeter, 1.0f));
    Assert::AreEqual(3U, Game::PickTileVersion(errors, 1600.0f, pixelsPerMeter, 1.0f));
    // Twice the pixels allowed is half the distance.
    Assert::AreEqual(3U, Game::PickTileVersion(errors, 800.0f, pixelsPerMeter, 2.0f));
    Assert::AreEqual(0U, Game::PickTileVersion(errors, 0.0f, pixelsPerMeter, 1.0f));
  }

  TEST_METHOD(ASkirtReachesBelowWhateverANeighborDraws)
  {
    // Along the edge two tiles share, every version of the one stays above the skirt of the other.
    const Game::Heightfield ground = GroundOf(2, 2, Hills);
    const std::vector<Game::GroundTile> tiles = Game::MakeGroundTiles(ground);
    const Game::GroundTile& west = tiles[0];
    const Game::GroundTile& east = tiles[1];
    const std::uint32_t skirtFirst = Game::TILE_GRID_VERTICES + 3 * Game::TILE_SAMPLES; // the east edge of the west tile
    for (std::uint32_t along = 0; along < Game::TILE_SAMPLES; ++along)
    {
      const float skirt = west.heightsMeters[skirtFirst + along];
      const float edge = west.heightsMeters[std::size_t{along} * Game::TILE_SAMPLES + Game::TILE_CELLS];
      Assert::AreEqual(edge, east.heightsMeters[std::size_t{along} * Game::TILE_SAMPLES], 0.0f);
      Assert::IsTrue(skirt < edge - east.errorMeters[Game::TILE_VERSION_COUNT - 1] - west.errorMeters[Game::TILE_VERSION_COUNT - 1]);
    }
  }

  TEST_METHOD(ALaterVersionKeepsTheColorOfTheGroundItStandsFor)
  {
    // A plane is one color in version 0, so it is that color in every version, whatever a later triangle's own slope rounds to.
    const Game::Heightfield ground = GroundOf(3, 3, [](float _x, float) { return _x * 0.3f; });
    const Game::GroundTile tile = Game::MakeGroundTiles(ground)[4];
    const std::uint32_t color = tile.faces.front().colorSrgb;
    Assert::AreNotEqual(Game::RockColorOf(0.0f, 1000.0f), color);
    for (const Game::TileFace& face : tile.faces)
    {
      Assert::AreEqual(color, face.colorSrgb);
    }
  }

  TEST_METHOD(GroundThatIsNotWholeTilesIsRefused)
  {
    const Game::Heightfield ground = Game::Heightfield::Flat({.cellsX = Game::TILE_CELLS + 1, .cellsZ = Game::TILE_CELLS}, 0.0f);
    Assert::ExpectException<std::invalid_argument>([&] { static_cast<void>(Game::MakeGroundTiles(ground)); });
  }

  TEST_METHOD(TheDistanceToATileIsToItsBox)
  {
    const Game::Heightfield ground = GroundOf(1, 1, [](float, float) { return 10.0f; });
    const Game::GroundTile tile = Game::MakeGroundTiles(ground).front();
    Assert::AreEqual(0.0f, Game::DistanceToTileMeters(tile, {0.0f, 10.0f, 100.0f}), 0.0f);
    Assert::AreEqual(5.0f, Game::DistanceToTileMeters(tile, {0.0f, 15.0f, 100.0f}), 0.0001f);
    Assert::AreEqual(5.0f, Game::DistanceToTileMeters(tile, {-103.0f, 10.0f, 36.0f}), 0.0001f);
  }

  TEST_METHOD(ATileBehindOrBesideTheCameraIsNotInView)
  {
    const Game::Heightfield ground = GroundOf(1, 1, [](float, float) { return 0.0f; });
    const Game::GroundTile tile = Game::MakeGroundTiles(ground).front();
    // A camera 300 m south of the tile's middle and 20 m up, with depth from 1 at the near plane to 0 at the far one.
    const XMVECTOR eye = XMVectorSet(-100.0f + TILE_METERS * 0.5f, 20.0f, 40.0f - 300.0f, 0.0f);
    const XMMATRIX projection = XMMatrixPerspectiveFovLH(1.0f, 16.0f / 9.0f, 7000.0f, 0.1f);
    const auto viewAlong = [&](float _east, float _north)
    {
      XMFLOAT4X4 viewProjection;
      XMStoreFloat4x4(&viewProjection,
                      XMMatrixLookToLH(eye, XMVectorSet(_east, 0.0f, _north, 0.0f), XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f)) * projection);
      return viewProjection;
    };
    Assert::IsTrue(Game::IsTileInView(tile, viewAlong(0.0f, 1.0f)));
    Assert::IsFalse(Game::IsTileInView(tile, viewAlong(0.0f, -1.0f)));
    Assert::IsFalse(Game::IsTileInView(tile, viewAlong(1.0f, 0.0f)));
    Assert::IsFalse(Game::IsTileInView(tile, viewAlong(-1.0f, 0.0f)));
  }
};

} // namespace GameAppTests
