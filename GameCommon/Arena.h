#pragma once

#include <DirectXMath.h>

#include "Box.h"
#include "Heightfield.h"

#include <optional>
#include <vector>

namespace Game
{

/// Everything that does not move: the ground and the cover standing on it.
class Arena
{
public:
  Arena(Heightfield _ground, std::vector<Box> _cover);

  [[nodiscard]] const Heightfield& Ground() const noexcept
  {
    return m_ground;
  }
  [[nodiscard]] const std::vector<Box>& Cover() const noexcept
  {
    return m_cover;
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
  std::vector<Box> m_cover;
};

/// The one chunk of Tessel the MVP is fought on: about 250 meters across, rolling, with boxes as cover.
/// It is computed, not loaded, so the server and the client cannot hold different ground (ADR-008).
[[nodiscard]] Arena MakeMvpArena();

} // namespace Game
