#pragma once

#include "Heightfield.h"
#include "Solids.h"

#include <DirectXMath.h>

#include <cstdint>
#include <optional>
#include <vector>

namespace Game
{

/// The ground as the facets the landscape build makes (ADR-074, ADR-076): flat triangles of any size, none
/// above another, that together cover a piece of land. It answers what `Heightfield` answers, from the
/// triangles that are drawn.
class FacetGround
{
public:
  /// How wide a square is. A query reads the facets that touch one square.
  static constexpr float SQUARE_METERS = 8.0f;

  /// `_facets` is taken as given. A facet that stands on its edge is over no place and is never found.
  explicit FacetGround(std::vector<SolidTriangle> _facets);

  [[nodiscard]] const std::vector<SolidTriangle>& Facets() const noexcept
  {
    return m_facets;
  }

  [[nodiscard]] float MinXMeters() const noexcept
  {
    return m_minXMeters;
  }
  [[nodiscard]] float MinZMeters() const noexcept
  {
    return m_minZMeters;
  }
  [[nodiscard]] float MaxXMeters() const noexcept
  {
    return m_maxXMeters;
  }
  [[nodiscard]] float MaxZMeters() const noexcept
  {
    return m_maxZMeters;
  }

  /// The height of the surface under a point. A point outside the ground takes the height of the nearest
  /// edge, and one over a gap between facets that of the facet nearest to it in its square.
  [[nodiscard]] float HeightMeters(float _xMeters, float _zMeters) const noexcept;

  /// How the surface under a point rises: meters up for each meter toward +X, and for each meter toward +Z.
  /// It is the slope of the one facet the point is over, so it jumps where two facets meet.
  [[nodiscard]] DirectX::XMFLOAT2 SlopeAt(float _xMeters, float _zMeters) const noexcept;

  /// The distance along a ray at which it goes under the surface, if it does so within `_maxMeters`.
  /// `_direction` has length one.
  [[nodiscard]] std::optional<float> XM_CALLCONV RayMeters(DirectX::FXMVECTOR _origin, DirectX::FXMVECTOR _direction,
                                                           float _maxMeters) const noexcept;

  /// The heights of the surface on a grid, for what reads a grid: path finding, the map. Derived, and
  /// nobody stands on it.
  [[nodiscard]] Heightfield OnGrid(const Heightfield::Desc& _desc) const;

private:
  // What a square holds: a run of `m_items`.
  struct Square
  {
    std::uint32_t first = 0;
    std::uint32_t count = 0;
  };

  // The facet a point is over, or the nearest one in its square. None when there is no facet at all.
  [[nodiscard]] const SolidTriangle* FacetUnder(float _xMeters, float _zMeters) const noexcept;

  std::vector<SolidTriangle> m_facets;
  // The squares row by row along +X, rows along +Z, from (m_minXMeters, m_minZMeters).
  std::vector<Square> m_squares;
  // Numbers of facets. Within a square lowest first.
  std::vector<std::uint32_t> m_items;
  float m_minXMeters = 0.0f;
  float m_minZMeters = 0.0f;
  float m_maxXMeters = 0.0f;
  float m_maxZMeters = 0.0f;
  std::uint32_t m_squaresX = 1;
  std::uint32_t m_squaresZ = 1;
};

} // namespace Game
