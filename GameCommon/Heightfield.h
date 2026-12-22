#pragma once

#include <DirectXMath.h>

#include <cstdint>
#include <optional>
#include <vector>

namespace Game
{

/// The ground: a grid of heights, drawn and collided as two flat triangles per cell (ADR-008).
/// The server tests movement and shots against the same surface the client draws.
class Heightfield
{
public:
  struct Desc
  {
    std::uint32_t cellsX = 1;
    std::uint32_t cellsZ = 1;
    float spacingMeters = 2.0f;
    float originXMeters = 0.0f; // the world position of sample (0, 0)
    float originZMeters = 0.0f;
  };

  /// `_heightsMeters` holds (cellsX + 1) * (cellsZ + 1) samples, row by row along +X, rows along +Z.
  Heightfield(const Desc& _desc, std::vector<float> _heightsMeters);

  /// A level field, for tests and for anything that wants a floor.
  [[nodiscard]] static Heightfield Flat(const Desc& _desc, float _heightMeters);

  [[nodiscard]] const Desc& Description() const noexcept
  {
    return m_desc;
  }
  [[nodiscard]] float MinXMeters() const noexcept
  {
    return m_desc.originXMeters;
  }
  [[nodiscard]] float MinZMeters() const noexcept
  {
    return m_desc.originZMeters;
  }
  [[nodiscard]] float MaxXMeters() const noexcept;
  [[nodiscard]] float MaxZMeters() const noexcept;

  /// The height of sample (`_sampleX`, `_sampleZ`). Both are clamped to the grid.
  [[nodiscard]] float SampleMeters(std::uint32_t _sampleX, std::uint32_t _sampleZ) const noexcept;

  /// The height of the surface under a point. A point outside the field takes the height of the nearest edge.
  [[nodiscard]] float HeightMeters(float _xMeters, float _zMeters) const noexcept;

  /// How the surface under a point rises: meters up for each meter toward +X, and for each meter toward +Z.
  /// It is the slope of the one triangle the point is over, so it jumps where two triangles meet.
  [[nodiscard]] DirectX::XMFLOAT2 SlopeAt(float _xMeters, float _zMeters) const noexcept;

  /// The distance along a ray at which it goes under the surface, if it does so within `_maxMeters`.
  /// `_direction` has length one.
  [[nodiscard]] std::optional<float> XM_CALLCONV RayMeters(DirectX::FXMVECTOR _origin, DirectX::FXMVECTOR _direction,
                                                           float _maxMeters) const noexcept;

private:
  Desc m_desc;
  std::vector<float> m_heightsMeters;
};

} // namespace Game
