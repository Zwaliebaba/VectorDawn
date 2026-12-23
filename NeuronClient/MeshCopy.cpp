#include "pch.h"

#include "MeshCopy.h"

#include <algorithm>
#include <cmath>

using namespace DirectX;

namespace Neuron
{

XMFLOAT3 PlaceInCopy(const MeshCopy& _copy, const XMFLOAT3& _point) noexcept
{
  const XMFLOAT3 turned = TurnedInCopy(_copy, _point);
  return {turned.x * _copy.scale + _copy.placeMeters.x, turned.y * _copy.scale + _copy.placeMeters.y,
          turned.z * _copy.scale + _copy.placeMeters.z};
}

XMFLOAT3 TurnedInCopy(const MeshCopy& _copy, const XMFLOAT3& _direction) noexcept
{
  const float sine = std::sin(_copy.turnRadians);
  const float cosine = std::cos(_copy.turnRadians);
  return {_direction.x * cosine + _direction.z * sine, _direction.y, _direction.z * cosine - _direction.x * sine};
}

Bounds BoundsOfCopies(const Bounds& _mesh, std::span<const MeshCopy> _copies) noexcept
{
  if (_copies.empty())
  {
    return {};
  }
  // A turn around +Y keeps a point as far from that axis as it was, so the farthest corner's distance
  // holds the mesh at every turn.
  const float reach =
    std::hypot(std::max(std::abs(_mesh.least.x), std::abs(_mesh.most.x)), std::max(std::abs(_mesh.least.z), std::abs(_mesh.most.z)));
  Bounds bounds;
  bool isFirst = true;
  for (const MeshCopy& copy : _copies)
  {
    const float side = reach * copy.scale;
    const XMFLOAT3 least{copy.placeMeters.x - side, copy.placeMeters.y + _mesh.least.y * copy.scale, copy.placeMeters.z - side};
    const XMFLOAT3 most{copy.placeMeters.x + side, copy.placeMeters.y + _mesh.most.y * copy.scale, copy.placeMeters.z + side};
    if (isFirst)
    {
      bounds = {.least = least, .most = most};
      isFirst = false;
      continue;
    }
    bounds.least = {std::min(bounds.least.x, least.x), std::min(bounds.least.y, least.y), std::min(bounds.least.z, least.z)};
    bounds.most = {std::max(bounds.most.x, most.x), std::max(bounds.most.y, most.y), std::max(bounds.most.z, most.z)};
  }
  return bounds;
}

} // namespace Neuron
