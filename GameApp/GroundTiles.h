#pragma once

#include "Heightfield.h"

#include <DirectXMath.h>

#include <array>
#include <cstdint>
#include <vector>

namespace Game
{

// The ground in tiles, each with versions for farther away (ADR-056). A tile is a square of the height
// grid. Its nearest version is the two triangles per cell that movement and shots are tested against
// (ADR-008); each later one takes every second sample of the one before.

/// Cells along a side of a tile: 256 meters of a grid that is 2 meters between samples.
inline constexpr std::uint32_t TILE_CELLS = 128;
inline constexpr std::uint32_t TILE_SAMPLES = TILE_CELLS + 1;
/// Version 0 is every sample, 1 every second, 2 every fourth and 3 every eighth.
inline constexpr std::uint32_t TILE_VERSION_COUNT = 4;

/// A tile's vertices: its samples row by row along +X, rows along +Z, and after them a second row
/// under each of its four edges, which the skirts hang down to: south, north, west, east.
inline constexpr std::uint32_t TILE_GRID_VERTICES = TILE_SAMPLES * TILE_SAMPLES;
inline constexpr std::uint32_t TILE_SKIRT_VERTICES = 4 * TILE_SAMPLES;
inline constexpr std::uint32_t TILE_VERTICES = TILE_GRID_VERTICES + TILE_SKIRT_VERTICES;

/// How many cells of a version lie along a side of a tile.
[[nodiscard]] constexpr std::uint32_t TileCellsOf(std::uint32_t _version) noexcept
{
  return TILE_CELLS >> _version;
}

/// How many triangles a version has: two for each of its cells, and two under each cell's length of edge.
[[nodiscard]] constexpr std::uint32_t TileTrianglesOf(std::uint32_t _version) noexcept
{
  return TileCellsOf(_version) * TileCellsOf(_version) * 2 + 4 * TileCellsOf(_version) * 2;
}

/// Where the triangles of every version start, in a list that holds one version after another.
[[nodiscard]] constexpr std::uint32_t FirstTileTriangleOf(std::uint32_t _version) noexcept
{
  std::uint32_t first = 0;
  for (std::uint32_t version = 0; version < _version; ++version)
  {
    first += TileTrianglesOf(version);
  }
  return first;
}

inline constexpr std::uint32_t TILE_TRIANGLES = FirstTileTriangleOf(TILE_VERSION_COUNT);

/// Where each vertex of a tile is, in meters east and north of the tile's first sample. Every tile of a
/// grid with this spacing has the same.
[[nodiscard]] std::vector<DirectX::XMFLOAT2> MakeTilePlaces(float _spacingMeters);

/// The corners of every triangle of every version, as vertices of a tile: three to a triangle, clockwise
/// seen from the front, version after version. Every tile has the same. A version's cells come first,
/// row by row, each split along the diagonal from its near-left corner to its far-right one, and then its
/// skirts.
[[nodiscard]] std::vector<std::uint16_t> MakeTileIndices();

/// What is the same all over one triangle: that is what makes the shading faceted when vertices are shared.
struct TileFace
{
  std::uint32_t colorSrgb = 0; // from Neuron::PackColor
  // The face's normal toward +X and toward +Z, from -32767 to 32767 for -1 to 1. Ground never faces down,
  // so the part toward +Y is what is left of a length of one.
  std::int16_t normalEast = 0;
  std::int16_t normalNorth = 0;
};

// The pixel stage reads these by the triangle's number, so the layout of this struct is load-bearing.
static_assert(sizeof(TileFace) == 8);

/// One tile of the ground.
struct GroundTile
{
  float firstXMeters = 0.0f; // the world position of its first sample
  float firstZMeters = 0.0f;
  float sideMeters = 0.0f;   // along X and along Z
  float lowestMeters = 0.0f; // of its samples, without the skirts
  float highestMeters = 0.0f;
  /// The height of each of its TILE_VERTICES vertices.
  std::vector<float> heightsMeters;
  /// A record for each of its TILE_TRIANGLES triangles, in the order of `MakeTileIndices`.
  std::vector<TileFace> faces;
  /// How far the surface of each version is from that of version 0, at most: from a sample of version 0 to the
  /// flat of the triangle that the version has over it. On a cliff that is much less than the step straight
  /// down. Version 0 has none.
  std::array<float, TILE_VERSION_COUNT> errorMeters{};
};

/// The ground cut into tiles, row by row along +X, rows along +Z. The ground must be whole tiles along
/// both sides; anything else throws std::invalid_argument.
[[nodiscard]] std::vector<GroundTile> MakeGroundTiles(const Heightfield& _ground);

/// How many pixels a meter covers on a screen of `_heightPixels`, seen from one meter away, for a camera
/// that sees `_verticalFovRadians` from the bottom of the picture to its top.
[[nodiscard]] float PixelsPerMeterAtOneMeter(float _verticalFovRadians, std::uint32_t _heightPixels) noexcept;

/// The version to draw a tile in: the last one whose error stays within `_pixelsAllowed` on screen at
/// `_distanceMeters`. `_pixelsPerMeter` is from `PixelsPerMeterAtOneMeter`.
[[nodiscard]] std::uint32_t PickTileVersion(const std::array<float, TILE_VERSION_COUNT>& _errorMeters, float _distanceMeters,
                                            float _pixelsPerMeter, float _pixelsAllowed) noexcept;

/// How far a point is from the nearest point of a tile's box, in meters. Zero inside it.
[[nodiscard]] float DistanceToTileMeters(const GroundTile& _tile, const DirectX::XMFLOAT3& _pointMeters) noexcept;

/// Whether any of a tile's box can be in the picture. `_viewProjection` takes a world position, as a row
/// vector, to clip space with depth from 0 to w. A tile that is in the picture is never refused; one that
/// is just outside a corner of it may be let through.
[[nodiscard]] bool IsTileInView(const GroundTile& _tile, const DirectX::XMFLOAT4X4& _viewProjection) noexcept;

} // namespace Game
