#pragma once

#include "Heightfield.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Game
{

// The sculpted ground and what is marked on it, as the export from Blender writes them (ADR-033). Both
// files are somebody else's bytes, so reading them trusts nothing: a file that is not exactly what it
// says it is, is refused whole.

/// Why a `.ground` or a `.places` file was refused.
enum class GroundFault : std::uint8_t
{
  None,
  CannotOpen, // the file could not be read from disk
  NotAGround, // the bytes do not start as a ground file does, or are of a version this reader does not know
  BadSize,    // too few or too many samples, or a spacing that is not a length
  BadHeights, // a height that is not a number
  WrongLength // the bytes that follow the header are not the samples it promises
};

/// A grid of heights from the bytes of a `.ground` file: the letters VDGR, the version, the samples along
/// X and along Z, then the spacing, the first X, the first Z, the height of step 0 and the height of one
/// step as floats, and a 16-bit step for every sample, row by row along +X, rows along +Z. Little-endian.
[[nodiscard]] GroundFault ParseGround(std::span<const std::byte> _bytes, std::optional<Heightfield>& _outGround);

/// A marker on the ground: the hub, a pad for a site, a nest of misprints, a fabricator in the wild.
struct GroundPlace
{
  std::string kind;         // the marker's name up to its first dot: `Pad` of `Pad.003`
  std::uint32_t number = 0; // what follows that dot: 3 of `Pad.003`, and 0 when no number does
  float xMeters = 0.0f;
  float zMeters = 0.0f;
  std::uint8_t quarterTurns = 0; // of its front, to the right: 0 faces +Z and 1 faces +X
};

/// The markers of a `.places` file: a line for each, with its name, X, Z and quarter turns, in the order
/// of the file. A line that is not that is skipped, and so is an empty one.
[[nodiscard]] std::vector<GroundPlace> ParsePlaces(std::string_view _text);

/// Read a ground from a `.ground` file on disk.
[[nodiscard]] GroundFault LoadGround(const std::filesystem::path& _path, std::optional<Heightfield>& _outGround);

/// Read the markers from a `.places` file on disk. A file that cannot be read has none.
[[nodiscard]] std::vector<GroundPlace> LoadPlaces(const std::filesystem::path& _path);

} // namespace Game
