#pragma once

#include <cstdint>
#include <vector>

namespace Game
{

// The facets of the sea (ADR-090; style guide, section 7): large and flat, and they rise and fall slowly. The
// landscape build makes them and the pack holds them; what draws the sea raises and lowers their corners.

/// One corner of the sea's facets, at the height the sea stands at.
struct SeaCorner
{
  float xMeters = 0.0f;
  float zMeters = 0.0f;
  float swellShare = 0.0f; // how much of the swell reaches it: none at the shore, all of it out at sea
};

/// The sea as corners and the triangles between them, three numbers of corners each.
struct SeaFacets
{
  std::vector<SeaCorner> corners;
  std::vector<std::uint32_t> triangles;

  [[nodiscard]] bool IsEmpty() const noexcept
  {
    return triangles.empty();
  }
};

} // namespace Game
