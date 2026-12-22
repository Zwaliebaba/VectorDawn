#pragma once

#include <DirectXMath.h>

#include "Box.h"
#include "Heightfield.h"
#include "SitePiece.h"

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace Game
{

/// Everything that does not move: the ground and what stands on it.
class Arena
{
public:
  /// `_cover` is boxes that are nothing but boxes. The blocks of `_pieces` are added to it (ADR-030).
  Arena(Heightfield _ground, std::vector<Box> _cover, std::vector<SitePlacement> _pieces = {});

  [[nodiscard]] const Heightfield& Ground() const noexcept
  {
    return m_ground;
  }
  /// Every box that stops people and shots.
  [[nodiscard]] const std::vector<Box>& Cover() const noexcept
  {
    return m_cover;
  }
  /// The boxes that are no part of a piece: they are drawn as boxes, and a piece is drawn as its model.
  [[nodiscard]] std::span<const Box> LooseCover() const noexcept
  {
    return std::span<const Box>(m_cover).first(m_looseCoverCount);
  }
  /// The buildings, walls and props that stand here.
  [[nodiscard]] const std::vector<SitePlacement>& Pieces() const noexcept
  {
    return m_pieces;
  }

  /// What a character with its feet at `_feet` stands on: the ground, or the top of a box it is over
  /// and can step onto.
  [[nodiscard]] float XM_CALLCONV FloorMeters(DirectX::FXMVECTOR _feet) const noexcept;

  /// Push a character out of the boxes it cannot step onto, and keep it inside the field.
  [[nodiscard]] DirectX::XMVECTOR XM_CALLCONV KeepClear(DirectX::FXMVECTOR _feet) const noexcept;

  /// Keep a point inside the field, at whatever height, and do nothing about the boxes.
  [[nodiscard]] DirectX::XMVECTOR XM_CALLCONV KeepInside(DirectX::FXMVECTOR _feet) const noexcept;

  /// The distance along a ray to the ground or to cover, if either is within `_maxMeters`.
  /// `_direction` has length one.
  [[nodiscard]] std::optional<float> XM_CALLCONV RayMeters(DirectX::FXMVECTOR _origin, DirectX::FXMVECTOR _direction,
                                                           float _maxMeters) const noexcept;

private:
  Heightfield m_ground;
  std::vector<Box> m_cover; // the loose boxes first, then the blocks of the pieces
  std::vector<SitePlacement> m_pieces;
  std::size_t m_looseCoverCount = 0;
};

/// The one chunk of Tessel the MVP is fought on: about 250 meters across, rolling, with boxes as cover
/// around the middle and an outpost on a level pad to the north of them (ADR-030).
/// It is computed, not loaded, so the server and the client cannot hold different ground (ADR-008).
[[nodiscard]] Arena MakeMvpArena();

} // namespace Game
