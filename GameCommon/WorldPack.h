#pragma once

#include "Box.h"
#include "Fall.h"
#include "GroundFile.h"
#include "Heightfield.h"
#include "Plant.h"
#include "RiverFacets.h"
#include "Sea.h"
#include "Solids.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <vector>

namespace Game
{

// One square of the world as the game is given it (ADR-072): its ground and everything solid that
// stands on it, in one file. Client and server read the same bytes, and the bytes are somebody else's,
// so reading trusts nothing: a pack that is not exactly what it says it is, is refused whole.

/// Why a `.pack` file was refused.
enum class PackFault : std::uint8_t
{
  None,
  CannotOpen,    // the file could not be read from disk
  NotAPack,      // the bytes do not start as a pack does, or are of a version this reader does not know
  BadParts,      // the list of parts is not the bytes that follow it: a gap, an overlap, a part twice, too many
  BadGround,     // the ground in it is refused as a ground file
  BadSolids,     // a part of solids is not a whole number of them, or holds one that is no solid
  BadPlants,     // the part of plants is not a whole number of them, or holds a kind, a place or a size that is none
  BadSea,        // the part of the sea is not one height
  BadFalls,      // the part of falls is not a whole number of them, or holds one that is none
  BadRiver,      // the part of the river is not a whole number of points, holds one that is none, or climbs
  BadSeaDepths,  // the part of the sea's depth is no square of places, or lies nowhere
  BadRiverFacets // the part of the river's facets is, or holds a corner that is none
};

/// What a part of a pack holds. A reader passes over a kind it does not know, so that a later pack can
/// hold more: `Textures` is such a part today.
enum class PackPart : std::uint32_t
{
  Ground = 1,      // the bytes of a `.ground` file
  Boxes = 2,       // for each box its least and its greatest corner, six floats
  TurnedBoxes = 3, // for each its center, its three half sizes and its yaw, seven floats
  Triangles = 4,   // for each its three corners, nine floats
  Textures = 5,    // kept for later; nothing reads it
  Facets = 6,      // the ground itself (ADR-074): for each of its triangles its three corners, nine floats
  Plants = 7,      // what grows (ADR-080): for each plant its kind as four bytes, then its place, its turn and its size, five floats
  Sea = 8,         // how high the sea stands (ADR-082): one float, in meters
  Falls = 9,       // the falls of water (ADR-084): ten floats each, as in Game::Fall
  River = 10,      // the middle of the river (ADR-086), downstream: four floats a point, as in Game::RiverPoint
  // 11 was the facets of the sea (ADR-090).
  RiverFacets = 12, // the facets of the river (ADR-106): the same, with seven floats a corner, as in Game::RiverFacetCorner
  SeaDepths =
    13 // how deep the sea is (ADR-107): the first place, the step, how many a side has, the least and the greatest depth, a byte a place
};

/// Where a square lies, counted in squares from the world's origin.
struct PackSquare
{
  std::int32_t x = 0;
  std::int32_t z = 0;
};

/// What was read from a pack.
struct WorldPack
{
  PackSquare square;
  // The grid of heights made from the facets, for what reads a grid (ADR-074). A pack may be of solids only.
  std::optional<Heightfield> ground;
  std::vector<SolidTriangle> facets; // the ground that is drawn, stood on and shot at
  std::vector<Box> boxes;
  std::vector<TurnedBox> turnedBoxes;
  std::vector<SolidTriangle> triangles;
  std::vector<PlacedPlant> plants; // trees and tufts of grass, where they stand
  std::optional<float> seaMeters;  // how high the sea stands, where there is one
  std::vector<Fall> falls;         // the falls of water, which are drawn moving
  std::vector<RiverPoint> river;   // the middle of the river, downstream
  SeaDepths seaDepths;             // how deep the sea is
  RiverFacets riverFacets;         // the facets of the river, which flow
};

/// What a pack is written from. The grid of heights is the bytes of a `.ground` file, or none.
struct WorldPackParts
{
  PackSquare square;
  std::span<const std::byte> groundBytes;
  std::span<const SolidTriangle> facets;
  std::span<const Box> boxes;
  std::span<const TurnedBox> turnedBoxes;
  std::span<const SolidTriangle> triangles;
  std::span<const PlacedPlant> plants;
  std::optional<float> seaMeters;
  std::span<const Fall> falls;
  std::span<const RiverPoint> river;
  const SeaDepths* seaDepths = nullptr;
  const RiverFacets* riverFacets = nullptr;
};

/// The bytes of a pack: the letters VDPK, the version, the square's X and Z, the number of parts, then
/// for each part its kind, where it starts and how many bytes it is, then the parts one after another
/// with nothing between them and nothing after the last. Little-endian. A part that would be empty is
/// left out.
[[nodiscard]] std::vector<std::byte> WritePack(const WorldPackParts& _parts);

/// A pack from its bytes.
[[nodiscard]] PackFault ParsePack(std::span<const std::byte> _bytes, std::optional<WorldPack>& _outPack);

/// Read a pack from a `.pack` file on disk.
[[nodiscard]] PackFault LoadPack(const std::filesystem::path& _path, std::optional<WorldPack>& _outPack);

} // namespace Game
