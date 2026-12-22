#pragma once

#include <DirectXMath.h>

#include "Arena.h"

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
///
/// Leading it is a search over the ground, and it can be done whole with `LeadTo` or a part at a time
/// with `BeginLeadTo` and `Search`, so that no step of the server pays for all of it.
class WayField
{
public:
  /// Farther than this on foot from the place, no way is known.
  static constexpr float REACH_METERS = 150.0f;

  explicit WayField(const Arena& _arena);

  /// Lead to this place from now on: the whole search, at once.
  void XM_CALLCONV LeadTo(DirectX::FXMVECTOR _place);

  /// Start a search for the ways to this place, and drop one that was under way. Until `Search` has
  /// done all of it, the ways lead where they led before.
  void XM_CALLCONV BeginLeadTo(DirectX::FXMVECTOR _place);

  /// Go on with the search that was begun, by at most this many corners of the grid. True when none is
  /// left to do: from then on the ways lead to the place the search was begun for.
  bool Search(std::size_t _mostCorners);

  /// Whether a search was begun that is not done.
  [[nodiscard]] bool IsSearching() const noexcept
  {
    return m_searching;
  }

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
  [[nodiscard]] static bool Crosses(const Wall& _wall, float _fromX, float _fromZ, float _toX, float _toZ) noexcept;
  [[nodiscard]] bool CrossesWall(float _fromX, float _fromZ, float _toX, float _toZ) const noexcept;
  [[nodiscard]] bool IsSteepAt(float _x, float _z) const noexcept;
  // Whether a straight line can be walked: through no wall and over no steep ground.
  [[nodiscard]] bool Walks(float _fromX, float _fromZ, float _toX, float _toZ) const noexcept;
  // The corner of the cell a point is in that it is shortest to go by, if any of them leads to the place.
  [[nodiscard]] Entry EntryOf(float _x, float _z) const noexcept;

  Heightfield m_ground;
  std::vector<Wall> m_walls;
  std::vector<std::uint8_t> m_open; // for each corner, a bit for each of its eight neighbors that can be walked to
  std::vector<float> m_meters;      // for each corner, how far it is on foot to the place
  std::vector<float> m_newMeters;   // the same to the place being searched for, as far as the search has come
  std::vector<Entry> m_frontier;
  std::uint32_t m_samplesX = 0;
  std::uint32_t m_samplesZ = 0;
  float m_firstX = 0.0f;
  float m_firstZ = 0.0f;
  float m_spacing = 1.0f;
  DirectX::XMFLOAT3 m_place{};
  DirectX::XMFLOAT3 m_newPlace{};
  bool m_leads = false;
  bool m_searching = false;
};

} // namespace Game
