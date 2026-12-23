#pragma once

#include <DirectXMath.h>

#include "Arena.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace Game
{

/// The ways a soldier can walk to one place (ADR-034): for every corner of the ground's grid near the
/// place, how far it is on foot, around buildings and around ground too steep to climb. Whoever keeps
/// walking to where that distance is less arrives by the shortest way. A way keeps off steep ground
/// altogether, down as well as up: a soldier does not go where it cannot come back from. It is made once
/// for an arena and led to a place as often as the place moves; many soldiers read the same one.
class WayField
{
public:
  /// Farther than this on foot from the place, no way is known.
  static constexpr float REACH_METERS = 150.0f;

  explicit WayField(const Arena& _arena);

  /// Lead to this place from now on.
  void XM_CALLCONV LeadTo(DirectX::FXMVECTOR _place);

  /// The level direction to walk from `_feet`, of length one, or zero when no way from there is known or
  /// the way has ended: the place itself can be where no soldier walks.
  [[nodiscard]] DirectX::XMVECTOR XM_CALLCONV Toward(DirectX::FXMVECTOR _feet) const noexcept;

  /// How far it is on foot from `_feet` to the place, or infinity when no way is known.
  [[nodiscard]] float XM_CALLCONV MetersFrom(DirectX::FXMVECTOR _feet) const noexcept;

  static constexpr float NO_WAY = std::numeric_limits<float>::infinity();

private:
  // The footprint of something that cannot be walked through, widened by most of a body.
  struct Wall
  {
    float minX = 0.0f;
    float minZ = 0.0f;
    float maxX = 0.0f;
    float maxZ = 0.0f;
  };
  // The same for something that stands turned: its footprint seen from itself, and how it is turned.
  struct TurnedWall
  {
    Wall seen;
    float centerX = 0.0f;
    float centerZ = 0.0f;
    float sine = 0.0f;
    float cosine = 1.0f;
    float reachMeters = 0.0f; // from its center to its farthest corner
  };
  struct Entry
  {
    std::size_t node = 0;
    float meters = NO_WAY; // from the point to the place by way of the node
  };

  [[nodiscard]] std::size_t NodeOf(std::uint32_t _sampleX, std::uint32_t _sampleZ) const noexcept
  {
    return static_cast<std::size_t>(_sampleZ) * m_samplesX + _sampleX;
  }
  [[nodiscard]] float XOf(std::size_t _node) const noexcept
  {
    return m_firstX + static_cast<float>(_node % m_samplesX) * m_spacing;
  }
  [[nodiscard]] float ZOf(std::size_t _node) const noexcept
  {
    const std::size_t row = _node / m_samplesX;
    return m_firstZ + static_cast<float>(row) * m_spacing;
  }
  // Which ring of the search a distance belongs to: one for every step of the grid from the place.
  [[nodiscard]] std::size_t RingOf(float _meters) const noexcept
  {
    return std::min(static_cast<std::size_t>(_meters / m_spacing), m_rings.size() - 1);
  }
  [[nodiscard]] static bool Crosses(const Wall& _wall, float _fromX, float _fromZ, float _toX, float _toZ) noexcept;
  [[nodiscard]] static bool Crosses(const TurnedWall& _wall, float _fromX, float _fromZ, float _toX, float _toZ) noexcept;
  // Closes every step between corners of the grid, inside these samples, that the wall is crossed by.
  template <typename WallType> void CloseStepsThrough(const WallType& _wall, float _minX, float _minZ, float _maxX, float _maxZ);
  [[nodiscard]] bool CrossesWall(float _fromX, float _fromZ, float _toX, float _toZ) const noexcept;
  [[nodiscard]] bool IsSteepAt(float _x, float _z) const noexcept;
  // Whether a straight line can be walked: through no wall and over no steep ground.
  [[nodiscard]] bool Walks(float _fromX, float _fromZ, float _toX, float _toZ) const noexcept;
  // The corner of the cell a point is in that it is shortest to go by, if any of them leads to the place.
  [[nodiscard]] Entry EntryOf(float _x, float _z) const noexcept;

  Heightfield m_ground;
  std::vector<Wall> m_walls;
  std::vector<TurnedWall> m_turnedWalls;
  std::vector<std::uint8_t> m_open;                // for each corner, a bit for each of its eight neighbors that can be walked to
  std::vector<float> m_meters;                     // for each corner, how far it is on foot to the place
  std::vector<std::vector<std::uint32_t>> m_rings; // the corners to search from, by `RingOf` their distance
  std::uint32_t m_samplesX = 0;
  std::uint32_t m_samplesZ = 0;
  float m_firstX = 0.0f;
  float m_firstZ = 0.0f;
  float m_spacing = 1.0f;
  DirectX::XMFLOAT3 m_place{};
  bool m_leads = false;
};

} // namespace Game
