#pragma once

#include "DdsImage.h"

#include <cstddef>
#include <filesystem>
#include <vector>

namespace Game
{

/// How many surfaces have a tile that lies on their faces close by (ADR-104): paving, plate and rock, in that order. Each has
/// two images, one after the other: its tone and roughness, and then its relief. Neuron::FacePipeline takes them in this
/// order. The files are in Assets/Surfaces, and Design/Art/Surface has a note on how they were made.
inline constexpr std::size_t SURFACE_TILE_COUNT = 3;

/// The deployed directory that holds the tiles, looked for under `_start` and every directory above it. Empty when no
/// Assets/Surfaces directory is found.
[[nodiscard]] std::filesystem::path FindSurfaceTileDirectory(const std::filesystem::path& _start);

/// Both images of every tile, read from `_directory`. All of them or none: empty when one cannot be read or they do not have
/// one shape, and surfaces are then drawn plain.
[[nodiscard]] std::vector<Neuron::DdsImage> LoadSurfaceTiles(const std::filesystem::path& _directory);

} // namespace Game
