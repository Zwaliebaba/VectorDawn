#pragma once

#include <DirectXMath.h>

#include <cstdint>
#include <vector>

namespace Game
{

// The facets of the river (ADR-106; style guide, section 7), small, and each corner knows how the water runs there. The
// landscape build works out the flow, around every rock that stands in it, and the pack holds it. They stop nobody.

/// One corner of the river's facets.
struct RiverFacetCorner
{
  float xMeters = 0.0f;
  float zMeters = 0.0f;
  float waterMeters = 0.0f; // how high the water stands there
  float deepMeters = 0.0f;  // how deep it looks: more toward the middle, and nothing under the bank
  DirectX::XMFLOAT2 flowMetersPerSecond{};
  float foam = 0.0f; // none at zero; from about one it is closed
};

/// The river as corners and the triangles between them, three numbers of corners each.
struct RiverFacets
{
  std::vector<RiverFacetCorner> corners;
  std::vector<std::uint32_t> triangles;

  [[nodiscard]] bool IsEmpty() const noexcept
  {
    return triangles.empty();
  }
};

} // namespace Game
