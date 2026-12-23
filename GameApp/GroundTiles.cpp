#include "pch.h"

#include "GroundTiles.h"

#include "ArenaMesh.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <stdexcept>

using namespace DirectX;

namespace Game
{

namespace
{

// The four edges of a tile, in the order their skirt vertices are kept.
enum class TileEdge : std::uint8_t
{
  South,
  North,
  West,
  East
};

constexpr std::uint32_t TILE_EDGE_COUNT = 4;
// A skirt hangs this much lower than the largest step that can open at its edge.
constexpr float SKIRT_MARGIN_METERS = 0.5f;
constexpr float NORMAL_STEPS = 32767.0f;

[[nodiscard]] constexpr std::uint16_t GridVertex(std::uint32_t _sampleX, std::uint32_t _sampleZ) noexcept
{
  return static_cast<std::uint16_t>(_sampleZ * TILE_SAMPLES + _sampleX);
}

// The sample that is `_along` samples along an edge, from the west or from the south.
[[nodiscard]] constexpr std::uint16_t EdgeVertex(TileEdge _edge, std::uint32_t _along) noexcept
{
  switch (_edge)
  {
  case TileEdge::South:
    return GridVertex(_along, 0);
  case TileEdge::North:
    return GridVertex(_along, TILE_CELLS);
  case TileEdge::West:
    return GridVertex(0, _along);
  case TileEdge::East:
    return GridVertex(TILE_CELLS, _along);
  }
  return 0;
}

[[nodiscard]] constexpr std::uint16_t SkirtVertex(TileEdge _edge, std::uint32_t _along) noexcept
{
  return static_cast<std::uint16_t>(TILE_GRID_VERTICES + static_cast<std::uint32_t>(_edge) * TILE_SAMPLES + _along);
}

// Seen from outside the tile, the south and the east edge run to the right and the other two to the left.
[[nodiscard]] constexpr bool RunsRight(TileEdge _edge) noexcept
{
  return _edge == TileEdge::South || _edge == TileEdge::East;
}

// The triangle of the ground that a length of skirt hangs from, as a number within its version.
[[nodiscard]] constexpr std::uint32_t TriangleAbove(TileEdge _edge, std::uint32_t _cellAlong, std::uint32_t _cells) noexcept
{
  // A cell's first triangle has its south and its east side, and its second the north and the west.
  switch (_edge)
  {
  case TileEdge::South:
    return _cellAlong * 2;
  case TileEdge::North:
    return ((_cells - 1) * _cells + _cellAlong) * 2 + 1;
  case TileEdge::West:
    return _cellAlong * _cells * 2 + 1;
  case TileEdge::East:
    return (_cellAlong * _cells + _cells - 1) * 2;
  }
  return 0;
}

// How far a version's surface is from a sample of the tile: straight down, and to the flat of the triangle over it.
struct Apart
{
  float downMeters = 0.0f;
  float toFlatMeters = 0.0f;
};

[[nodiscard]] Apart ApartAt(const std::vector<float>& _heightsMeters, float _spacingMeters, std::uint32_t _version, std::uint32_t _sampleX,
                            std::uint32_t _sampleZ) noexcept
{
  const std::uint32_t step = 1U << _version;
  const std::uint32_t cellX = std::min(_sampleX / step, TileCellsOf(_version) - 1);
  const std::uint32_t cellZ = std::min(_sampleZ / step, TileCellsOf(_version) - 1);
  const float alongX = static_cast<float>(_sampleX - cellX * step) / static_cast<float>(step);
  const float alongZ = static_cast<float>(_sampleZ - cellZ * step) / static_cast<float>(step);
  const float nearLeft = _heightsMeters[GridVertex(cellX * step, cellZ * step)];
  const float nearRight = _heightsMeters[GridVertex((cellX + 1) * step, cellZ * step)];
  const float farLeft = _heightsMeters[GridVertex(cellX * step, (cellZ + 1) * step)];
  const float farRight = _heightsMeters[GridVertex((cellX + 1) * step, (cellZ + 1) * step)];
  // The same two triangles as Heightfield::HeightMeters: how each rises across the cell toward +X and toward +Z.
  const bool isFirst = alongX >= alongZ;
  const float riseX = isFirst ? nearRight - nearLeft : farRight - farLeft;
  const float riseZ = isFirst ? farRight - nearRight : farLeft - nearLeft;
  const float down = std::abs(nearLeft + alongX * riseX + alongZ * riseZ - _heightsMeters[GridVertex(_sampleX, _sampleZ)]);
  // On a slope a step straight down is longer than the way to the slope, by how steep it is.
  const float cellMeters = static_cast<float>(step) * _spacingMeters;
  const float slopeX = riseX / cellMeters;
  const float slopeZ = riseZ / cellMeters;
  return {.downMeters = down, .toFlatMeters = down / std::sqrt(1.0f + slopeX * slopeX + slopeZ * slopeZ)};
}

// Both versions are flat between the samples of version 0, so the farthest they are apart is at one of them.
[[nodiscard]] Apart ErrorOf(const std::vector<float>& _heightsMeters, float _spacingMeters, std::uint32_t _version) noexcept
{
  Apart error;
  for (std::uint32_t sampleZ = 0; sampleZ < TILE_SAMPLES; ++sampleZ)
  {
    for (std::uint32_t sampleX = 0; sampleX < TILE_SAMPLES; ++sampleX)
    {
      const Apart apart = ApartAt(_heightsMeters, _spacingMeters, _version, sampleX, sampleZ);
      error.downMeters = std::max(error.downMeters, apart.downMeters);
      error.toFlatMeters = std::max(error.toFlatMeters, apart.toFlatMeters);
    }
  }
  return error;
}

// The color of a later version's triangle: the mean of the colors of the triangles of version 0 that it
// covers, so that a slope does not change color when its version does.
[[nodiscard]] std::uint32_t ColorUnder(const std::vector<TileFace>& _faces, std::uint32_t _version, std::uint32_t _triangle) noexcept
{
  const std::uint32_t step = 1U << _version;
  const std::uint32_t cells = TileCellsOf(_version);
  const std::uint32_t firstCellX = _triangle / 2 % cells * step;
  const std::uint32_t firstCellZ = _triangle / 2 / cells * step;
  const bool isFirstOfCell = _triangle % 2 == 0;
  constexpr std::uint32_t CHANNEL_COUNT = 4;
  std::array<std::uint32_t, CHANNEL_COUNT> sums{};
  std::uint32_t count = 0;
  for (std::uint32_t alongZ = 0; alongZ < step; ++alongZ)
  {
    for (std::uint32_t alongX = 0; alongX < step; ++alongX)
    {
      for (std::uint32_t half = 0; half < 2; ++half)
      {
        // A cell's first triangle is the side of the diagonal toward +X, and a cell on the diagonal has one of each.
        const bool isOnFirstSide = alongX > alongZ || (alongX == alongZ && half == 0);
        if (isOnFirstSide != isFirstOfCell)
        {
          continue;
        }
        const std::uint32_t color = _faces[(std::size_t{firstCellZ + alongZ} * TILE_CELLS + firstCellX + alongX) * 2 + half].colorSrgb;
        for (std::uint32_t channel = 0; channel < CHANNEL_COUNT; ++channel)
        {
          sums[channel] += (color >> (channel * 8)) & 0xFFU;
        }
        ++count;
      }
    }
  }
  std::uint32_t mean = 0;
  for (std::uint32_t channel = 0; channel < CHANNEL_COUNT; ++channel)
  {
    mean |= ((sums[channel] + count / 2) / count) << (channel * 8);
  }
  return mean;
}

struct TileShape
{
  const Heightfield* ground = nullptr;
  const GroundTile* tile = nullptr;
};

[[nodiscard]] TileFace FaceOf(const TileShape& _shape, const std::vector<XMFLOAT2>& _places, std::uint16_t _first, std::uint16_t _second,
                              std::uint16_t _third) noexcept
{
  const auto corner = [&](std::uint16_t _vertex)
  {
    return XMVectorSet(_shape.tile->firstXMeters + _places[_vertex].x, _shape.tile->heightsMeters[_vertex],
                       _shape.tile->firstZMeters + _places[_vertex].y, 0.0f);
  };
  const XMVECTOR first = corner(_first);
  const XMVECTOR normal =
    XMVector3Normalize(XMVector3Cross(XMVectorSubtract(corner(_second), first), XMVectorSubtract(corner(_third), first)));
  const Heightfield& ground = *_shape.ground;
  const float fromEdgeMeters = std::min({XMVectorGetX(first) - ground.MinXMeters(), ground.MaxXMeters() - XMVectorGetX(first),
                                         XMVectorGetZ(first) - ground.MinZMeters(), ground.MaxZMeters() - XMVectorGetZ(first)});
  const float slopeDegrees = XMConvertToDegrees(std::acos(std::clamp(XMVectorGetY(normal), -1.0f, 1.0f)));
  return {.colorSrgb = RockColorOf(slopeDegrees, fromEdgeMeters),
          .normalEast = static_cast<std::int16_t>(std::lround(XMVectorGetX(normal) * NORMAL_STEPS)),
          .normalNorth = static_cast<std::int16_t>(std::lround(XMVectorGetZ(normal) * NORMAL_STEPS))};
}

} // namespace

std::vector<XMFLOAT2> MakeTilePlaces(float _spacingMeters)
{
  std::vector<XMFLOAT2> places(TILE_VERTICES);
  for (std::uint32_t sampleZ = 0; sampleZ < TILE_SAMPLES; ++sampleZ)
  {
    for (std::uint32_t sampleX = 0; sampleX < TILE_SAMPLES; ++sampleX)
    {
      places[GridVertex(sampleX, sampleZ)] = {static_cast<float>(sampleX) * _spacingMeters, static_cast<float>(sampleZ) * _spacingMeters};
    }
  }
  for (std::uint32_t edge = 0; edge < TILE_EDGE_COUNT; ++edge)
  {
    for (std::uint32_t along = 0; along < TILE_SAMPLES; ++along)
    {
      // A skirt hangs straight down from its edge.
      places[SkirtVertex(static_cast<TileEdge>(edge), along)] = places[EdgeVertex(static_cast<TileEdge>(edge), along)];
    }
  }
  return places;
}

std::vector<std::uint16_t> MakeTileIndices()
{
  std::vector<std::uint16_t> indices;
  indices.reserve(std::size_t{TILE_TRIANGLES} * 3);
  for (std::uint32_t version = 0; version < TILE_VERSION_COUNT; ++version)
  {
    const std::uint32_t step = 1U << version;
    const std::uint32_t cells = TileCellsOf(version);
    for (std::uint32_t cellZ = 0; cellZ < cells; ++cellZ)
    {
      for (std::uint32_t cellX = 0; cellX < cells; ++cellX)
      {
        const std::uint16_t nearLeft = GridVertex(cellX * step, cellZ * step);
        const std::uint16_t nearRight = GridVertex((cellX + 1) * step, cellZ * step);
        const std::uint16_t farLeft = GridVertex(cellX * step, (cellZ + 1) * step);
        const std::uint16_t farRight = GridVertex((cellX + 1) * step, (cellZ + 1) * step);
        indices.insert(indices.end(), {nearLeft, farRight, nearRight, nearLeft, farLeft, farRight});
      }
    }
    for (std::uint32_t edgeNumber = 0; edgeNumber < TILE_EDGE_COUNT; ++edgeNumber)
    {
      const TileEdge edge = static_cast<TileEdge>(edgeNumber);
      for (std::uint32_t cell = 0; cell < cells; ++cell)
      {
        // A four-sided face that looks away from the tile: its upper left corner, upper right, lower right, lower left.
        const std::uint32_t left = (RunsRight(edge) ? cell : cell + 1) * step;
        const std::uint32_t right = (RunsRight(edge) ? cell + 1 : cell) * step;
        const std::uint16_t upperLeft = EdgeVertex(edge, left);
        const std::uint16_t upperRight = EdgeVertex(edge, right);
        const std::uint16_t lowerLeft = SkirtVertex(edge, left);
        const std::uint16_t lowerRight = SkirtVertex(edge, right);
        indices.insert(indices.end(), {upperLeft, upperRight, lowerRight, upperLeft, lowerRight, lowerLeft});
      }
    }
  }
  return indices;
}

std::vector<GroundTile> MakeGroundTiles(const Heightfield& _ground)
{
  const Heightfield::Desc& desc = _ground.Description();
  if (desc.cellsX % TILE_CELLS != 0 || desc.cellsZ % TILE_CELLS != 0)
  {
    throw std::invalid_argument("The ground is not whole tiles along both sides.");
  }
  const std::uint32_t tilesX = desc.cellsX / TILE_CELLS;
  const std::uint32_t tilesZ = desc.cellsZ / TILE_CELLS;
  const std::vector<XMFLOAT2> places = MakeTilePlaces(desc.spacingMeters);
  const std::vector<std::uint16_t> indices = MakeTileIndices();

  std::vector<GroundTile> tiles(std::size_t{tilesX} * tilesZ);
  // How far the last version of each tile is from its first, straight down: the step a skirt has to close.
  std::vector<float> stepMeters(tiles.size());
  for (std::uint32_t tileZ = 0; tileZ < tilesZ; ++tileZ)
  {
    for (std::uint32_t tileX = 0; tileX < tilesX; ++tileX)
    {
      GroundTile& tile = tiles[std::size_t{tileZ} * tilesX + tileX];
      tile.firstXMeters = desc.originXMeters + static_cast<float>(tileX * TILE_CELLS) * desc.spacingMeters;
      tile.firstZMeters = desc.originZMeters + static_cast<float>(tileZ * TILE_CELLS) * desc.spacingMeters;
      tile.sideMeters = static_cast<float>(TILE_CELLS) * desc.spacingMeters;
      tile.heightsMeters.resize(TILE_VERTICES);
      tile.lowestMeters = std::numeric_limits<float>::max();
      tile.highestMeters = std::numeric_limits<float>::lowest();
      for (std::uint32_t sampleZ = 0; sampleZ < TILE_SAMPLES; ++sampleZ)
      {
        for (std::uint32_t sampleX = 0; sampleX < TILE_SAMPLES; ++sampleX)
        {
          const float height = _ground.SampleMeters(tileX * TILE_CELLS + sampleX, tileZ * TILE_CELLS + sampleZ);
          tile.heightsMeters[GridVertex(sampleX, sampleZ)] = height;
          tile.lowestMeters = std::min(tile.lowestMeters, height);
          tile.highestMeters = std::max(tile.highestMeters, height);
        }
      }
      for (std::uint32_t version = 1; version < TILE_VERSION_COUNT; ++version)
      {
        const Apart error = ErrorOf(tile.heightsMeters, desc.spacingMeters, version);
        tile.errorMeters[version] = error.toFlatMeters;
        stepMeters[std::size_t{tileZ} * tilesX + tileX] = std::max(stepMeters[std::size_t{tileZ} * tilesX + tileX], error.downMeters);
      }
    }
  }

  for (std::uint32_t tileZ = 0; tileZ < tilesZ; ++tileZ)
  {
    for (std::uint32_t tileX = 0; tileX < tilesX; ++tileX)
    {
      GroundTile& tile = tiles[std::size_t{tileZ} * tilesX + tileX];
      // Two tiles that meet in different versions are each off the true edge by their own step at most,
      // so a skirt that hangs the sum of the largest two lower closes every step between them.
      float neighborStepMeters = 0.0f;
      for (std::uint32_t nearZ = tileZ == 0 ? 0 : tileZ - 1; nearZ <= std::min(tileZ + 1, tilesZ - 1); ++nearZ)
      {
        for (std::uint32_t nearX = tileX == 0 ? 0 : tileX - 1; nearX <= std::min(tileX + 1, tilesX - 1); ++nearX)
        {
          neighborStepMeters = std::max(neighborStepMeters, stepMeters[std::size_t{nearZ} * tilesX + nearX]);
        }
      }
      const float skirtMeters = stepMeters[std::size_t{tileZ} * tilesX + tileX] + neighborStepMeters + SKIRT_MARGIN_METERS;
      for (std::uint32_t edge = 0; edge < TILE_EDGE_COUNT; ++edge)
      {
        for (std::uint32_t along = 0; along < TILE_SAMPLES; ++along)
        {
          tile.heightsMeters[SkirtVertex(static_cast<TileEdge>(edge), along)] =
            tile.heightsMeters[EdgeVertex(static_cast<TileEdge>(edge), along)] - skirtMeters;
        }
      }

      tile.faces.resize(TILE_TRIANGLES);
      const TileShape shape{.ground = &_ground, .tile = &tile};
      for (std::uint32_t version = 0; version < TILE_VERSION_COUNT; ++version)
      {
        const std::uint32_t cells = TileCellsOf(version);
        const std::uint32_t first = FirstTileTriangleOf(version);
        const std::uint32_t groundTriangles = cells * cells * 2;
        for (std::uint32_t triangle = 0; triangle < groundTriangles; ++triangle)
        {
          const std::size_t corner = std::size_t{first + triangle} * 3;
          tile.faces[first + triangle] = FaceOf(shape, places, indices[corner], indices[corner + 1], indices[corner + 2]);
          if (version > 0)
          {
            // Its normal is its own, or it would be lit as ground it is not. Its color is that of the ground it stands for.
            tile.faces[first + triangle].colorSrgb = ColorUnder(tile.faces, version, triangle);
          }
        }
        // A skirt is lit and colored as the ground it hangs from, so that what shows of it reads as that ground.
        std::uint32_t skirt = first + groundTriangles;
        for (std::uint32_t edge = 0; edge < TILE_EDGE_COUNT; ++edge)
        {
          for (std::uint32_t cell = 0; cell < cells; ++cell)
          {
            const TileFace above = tile.faces[first + TriangleAbove(static_cast<TileEdge>(edge), cell, cells)];
            tile.faces[skirt++] = above;
            tile.faces[skirt++] = above;
          }
        }
      }
    }
  }
  return tiles;
}

float PixelsPerMeterAtOneMeter(float _verticalFovRadians, std::uint32_t _heightPixels) noexcept
{
  return static_cast<float>(_heightPixels) / (2.0f * std::tan(_verticalFovRadians * 0.5f));
}

std::uint32_t PickTileVersion(const std::array<float, TILE_VERSION_COUNT>& _errorMeters, float _distanceMeters, float _pixelsPerMeter,
                              float _pixelsAllowed) noexcept
{
  std::uint32_t picked = 0;
  for (std::uint32_t version = 1; version < TILE_VERSION_COUNT; ++version)
  {
    // An error is this many pixels at this distance. Errors grow with the version, so the first that is too large ends it.
    if (_errorMeters[version] * _pixelsPerMeter > _pixelsAllowed * _distanceMeters)
    {
      break;
    }
    picked = version;
  }
  return picked;
}

float DistanceToTileMeters(const GroundTile& _tile, const XMFLOAT3& _pointMeters) noexcept
{
  // How far the point is past the box along each axis, and nothing where it is between the box's sides.
  const auto past = [](float _value, float _least, float _most) { return std::max({_least - _value, _value - _most, 0.0f}); };
  const float east = past(_pointMeters.x, _tile.firstXMeters, _tile.firstXMeters + _tile.sideMeters);
  const float up = past(_pointMeters.y, _tile.lowestMeters, _tile.highestMeters);
  const float north = past(_pointMeters.z, _tile.firstZMeters, _tile.firstZMeters + _tile.sideMeters);
  return std::sqrt(east * east + up * up + north * north);
}

bool IsTileInView(const GroundTile& _tile, const XMFLOAT4X4& _viewProjection) noexcept
{
  // The picture is where -w <= x <= w, -w <= y <= w and 0 <= z <= w. A box with all eight corners past one
  // of those six sides is out of it.
  constexpr std::uint32_t SIDE_COUNT = 6;
  constexpr std::uint32_t CORNER_COUNT = 8;
  std::array<std::uint32_t, SIDE_COUNT> past{};
  const XMMATRIX viewProjection = XMLoadFloat4x4(&_viewProjection);
  for (std::uint32_t corner = 0; corner < CORNER_COUNT; ++corner)
  {
    XMFLOAT4 clip;
    XMStoreFloat4(&clip, XMVector4Transform(XMVectorSet(_tile.firstXMeters + ((corner & 1U) != 0 ? _tile.sideMeters : 0.0f),
                                                        (corner & 2U) != 0 ? _tile.highestMeters : _tile.lowestMeters,
                                                        _tile.firstZMeters + ((corner & 4U) != 0 ? _tile.sideMeters : 0.0f), 1.0f),
                                            viewProjection));
    const std::array<bool, SIDE_COUNT> isPast{clip.x<-clip.w, clip.x> clip.w, clip.y<-clip.w, clip.y> clip.w, clip.z<0.0f, clip.z> clip.w};
    for (std::uint32_t side = 0; side < SIDE_COUNT; ++side)
    {
      past[side] += isPast[side] ? 1U : 0U;
    }
  }
  return std::ranges::none_of(past, [](std::uint32_t _corners) { return _corners == CORNER_COUNT; });
}

} // namespace Game
