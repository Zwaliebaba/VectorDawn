#pragma once

#include <DirectXMath.h>

#include <optional>

namespace Game
{

/// An axis-aligned box: a piece of cover, or a hit volume of the blocky soldier.
struct Box
{
  DirectX::XMFLOAT3 min{};
  DirectX::XMFLOAT3 max{};
};

/// The distance along a ray at which it enters a box, if it does so within `_maxMeters`.
/// `_direction` has length one. A ray that starts inside the box hits at distance zero.
[[nodiscard]] inline std::optional<float> XM_CALLCONV RayBoxMeters(DirectX::FXMVECTOR _origin, DirectX::FXMVECTOR _direction,
                                                                   float _maxMeters, const Box& _box) noexcept
{
  const DirectX::XMVECTOR boxMin = DirectX::XMLoadFloat3(&_box.min);
  const DirectX::XMVECTOR boxMax = DirectX::XMLoadFloat3(&_box.max);

  // A ray that runs along a pair of faces never crosses them: it is between them all the way, or it misses.
  const DirectX::XMVECTOR along = DirectX::XMVectorLess(DirectX::XMVectorAbs(_direction), DirectX::XMVectorReplicate(1.0e-8f));
  const DirectX::XMVECTOR outside =
    DirectX::XMVectorOrInt(DirectX::XMVectorLess(_origin, boxMin), DirectX::XMVectorGreater(_origin, boxMax));
  if (DirectX::XMVector3NotEqualInt(DirectX::XMVectorAndInt(along, outside), DirectX::XMVectorZero()))
  {
    return std::nullopt;
  }

  // Where the ray crosses each pair of faces. An axis it runs along narrows nothing.
  const DirectX::XMVECTOR inverse = DirectX::XMVectorReciprocal(_direction);
  const DirectX::XMVECTOR first = DirectX::XMVectorMultiply(DirectX::XMVectorSubtract(boxMin, _origin), inverse);
  const DirectX::XMVECTOR second = DirectX::XMVectorMultiply(DirectX::XMVectorSubtract(boxMax, _origin), inverse);
  const DirectX::XMVECTOR enters = DirectX::XMVectorSelect(DirectX::XMVectorMin(first, second), DirectX::XMVectorZero(), along);
  const DirectX::XMVECTOR leaves =
    DirectX::XMVectorSelect(DirectX::XMVectorMax(first, second), DirectX::XMVectorReplicate(_maxMeters), along);

  const DirectX::XMVECTOR nearest = DirectX::XMVectorMax(
    DirectX::XMVectorZero(), DirectX::XMVectorMax(DirectX::XMVectorSplatX(enters),
                                                  DirectX::XMVectorMax(DirectX::XMVectorSplatY(enters), DirectX::XMVectorSplatZ(enters))));
  const DirectX::XMVECTOR farthest =
    DirectX::XMVectorMin(DirectX::XMVectorReplicate(_maxMeters),
                         DirectX::XMVectorMin(DirectX::XMVectorSplatX(leaves),
                                              DirectX::XMVectorMin(DirectX::XMVectorSplatY(leaves), DirectX::XMVectorSplatZ(leaves))));
  if (DirectX::XMVector3Greater(nearest, farthest))
  {
    return std::nullopt;
  }
  return DirectX::XMVectorGetX(nearest);
}

} // namespace Game
