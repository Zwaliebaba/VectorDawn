#pragma once

#include "MeshVertex.h"
#include "Sea.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace Game
{

// The sea, which swells (ADR-090; style guide, section 7): its large facets rise and fall slowly, without
// breaking waves or reflections. The facets are the pack's. How high each corner stands is worked out from the
// time alone, so that it is the same on every machine, and the triangles are made anew for every frame.

/// How high the swell stands over the sea's own height at a place and a time, out at sea where all of it
/// reaches, in meters. It is a few long waves that run toward the land.
[[nodiscard]] float SwellMetersAt(float _xMeters, float _zMeters, double _seconds) noexcept;

/// The most the swell ever rises or falls, in meters.
[[nodiscard]] float HighestSwellMeters() noexcept;

/// The sea of a land.
class SeaSwell
{
public:
  /// `_seaMeters` is how high the sea stands when it is still.
  SeaSwell(const SeaFacets& _sea, float _seaMeters);

  /// How many vertices a moment has: three to a triangle.
  [[nodiscard]] std::size_t VertexCount() const noexcept
  {
    return m_triangles.size();
  }

  /// The sea at a time, into `_outVertices`, which is emptied first: three vertices to a triangle, clockwise
  /// seen from above, each with the normal of its own facet. The same time gives the same sea.
  void At(double _seconds, std::vector<Neuron::MeshVertex>& _outVertices);

private:
  std::vector<SeaCorner> m_corners;
  std::vector<std::uint32_t> m_triangles; // three corners each, clockwise seen from above
  std::vector<float> m_heights;           // of each corner at the time last asked for
  float m_seaMeters = 0.0f;
};

} // namespace Game
