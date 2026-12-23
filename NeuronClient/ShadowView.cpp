#include "pch.h"

#include "ShadowView.h"

#include <cmath>

using namespace DirectX;

namespace Neuron
{

namespace
{

// How far from the middle of the map of what moves something may be, along the sun, and still be in it.
constexpr float MOVING_SHADOW_REACH_METERS = 150.0f;
// Room around what never moves, so that nothing lies on the very edge of the map or of its depth.
constexpr float STILL_SHADOW_MARGIN_METERS = 1.0f;
// With the sun closer to straight up than this, the level direction across it is lost in rounding.
constexpr float OVERHEAD = 0.999f;

// The directions across the map, up the map, and out of it toward the sun, as the rows of a matrix.
[[nodiscard]] XMMATRIX XM_CALLCONV SunAxes(const XMFLOAT3& _towardSun) noexcept
{
  const XMVECTOR sun = XMLoadFloat3(&_towardSun);
  const XMVECTOR reference = std::fabs(_towardSun.y) > OVERHEAD ? g_XMIdentityR2 : g_XMIdentityR1;
  const XMVECTOR across = XMVector3Normalize(XMVector3Cross(reference, sun));
  return {across, XMVector3Cross(sun, across), sun, g_XMIdentityR3};
}

// From the world to the map whose box in the sun's axes runs from `_least` to `_most`.
[[nodiscard]] XMFLOAT4X4 XM_CALLCONV ViewOf(FXMVECTOR _least, FXMVECTOR _most, FXMMATRIX _axes) noexcept
{
  XMFLOAT3 least;
  XMFLOAT3 most;
  XMStoreFloat3(&least, _least);
  XMStoreFloat3(&most, _most);
  // An orthographic projection, which has its z grow away from its near side: here toward the sun.
  XMFLOAT4X4 view;
  XMStoreFloat4x4(
    &view, XMMatrixMultiply(XMMatrixTranspose(_axes), XMMatrixOrthographicOffCenterLH(least.x, most.x, least.y, most.y, least.z, most.z)));
  return view;
}

} // namespace

Bounds BoundsOf(std::span<const MeshVertex> _vertices) noexcept
{
  if (_vertices.empty())
  {
    return {};
  }
  XMVECTOR least = XMLoadFloat3(&_vertices.front().position);
  XMVECTOR most = least;
  for (const MeshVertex& vertex : _vertices)
  {
    const XMVECTOR position = XMLoadFloat3(&vertex.position);
    least = XMVectorMin(least, position);
    most = XMVectorMax(most, position);
  }
  Bounds bounds;
  XMStoreFloat3(&bounds.least, least);
  XMStoreFloat3(&bounds.most, most);
  return bounds;
}

Bounds BoundsOf(std::span<const XMFLOAT3> _places) noexcept
{
  if (_places.empty())
  {
    return {};
  }
  XMVECTOR least = XMLoadFloat3(&_places.front());
  XMVECTOR most = least;
  for (const XMFLOAT3& place : _places)
  {
    const XMVECTOR position = XMLoadFloat3(&place);
    least = XMVectorMin(least, position);
    most = XMVectorMax(most, position);
  }
  Bounds bounds;
  XMStoreFloat3(&bounds.least, least);
  XMStoreFloat3(&bounds.most, most);
  return bounds;
}

XMFLOAT4X4 MakeStillShadowView(const XMFLOAT3& _towardSun, std::span<const Bounds> _boxes) noexcept
{
  return MakeStillShadowView(_towardSun, _boxes, {});
}

XMFLOAT4X4 MakeStillShadowView(const XMFLOAT3& _towardSun, std::span<const Bounds> _boxes, std::span<const MeshVertex> _land) noexcept
{
  const XMMATRIX axes = SunAxes(_towardSun);
  const XMMATRIX toAxes = XMMatrixTranspose(axes);
  XMVECTOR least = g_XMFltMax;
  XMVECTOR most = XMVectorNegate(g_XMFltMax);
  for (const Bounds& box : _boxes)
  {
    for (std::uint32_t corner = 0; corner < 8; ++corner)
    {
      const XMVECTOR place = XMVectorSet((corner & 1U) != 0 ? box.most.x : box.least.x, (corner & 2U) != 0 ? box.most.y : box.least.y,
                                         (corner & 4U) != 0 ? box.most.z : box.least.z, 1.0f);
      const XMVECTOR seen = XMVector3Transform(place, toAxes);
      least = XMVectorMin(least, seen);
      most = XMVectorMax(most, seen);
    }
  }
  if (_boxes.empty())
  {
    least = XMVectorZero();
    most = XMVectorZero();
  }
  // How deep the map is, is asked of the land that is seen in it as well.
  const XMVECTOR margin = XMVectorReplicate(STILL_SHADOW_MARGIN_METERS);
  XMFLOAT3 leastSeen{};
  XMFLOAT3 mostSeen{};
  XMStoreFloat3(&leastSeen, XMVectorSubtract(least, margin));
  XMStoreFloat3(&mostSeen, XMVectorAdd(most, margin));
  float nearest = XMVectorGetZ(least);
  float farthest = XMVectorGetZ(most);
  for (const MeshVertex& vertex : _land)
  {
    XMFLOAT3 seen{};
    XMStoreFloat3(&seen, XMVector3Transform(XMLoadFloat3(&vertex.position), toAxes));
    if (seen.x >= leastSeen.x && seen.x <= mostSeen.x && seen.y >= leastSeen.y && seen.y <= mostSeen.y)
    {
      nearest = std::min(nearest, seen.z);
      farthest = std::max(farthest, seen.z);
    }
  }
  least = XMVectorSetZ(least, nearest);
  most = XMVectorSetZ(most, farthest);
  return ViewOf(XMVectorSubtract(least, margin), XMVectorAdd(most, margin), axes);
}

XMFLOAT4X4 MakeMovingShadowView(const XMFLOAT3& _towardSun, const Camera& _camera, std::uint32_t _sizeTexels) noexcept
{
  // Where the camera looks, level: looking up or down does not move the map.
  const XMVECTOR ahead = XMVectorSet(std::sin(_camera.yawRadians), 0.0f, std::cos(_camera.yawRadians), 0.0f);
  const XMVECTOR middle = XMVectorMultiplyAdd(ahead, XMVectorReplicate(MOVING_SHADOW_AHEAD_METERS), XMLoadFloat3(&_camera.positionMeters));

  const XMMATRIX axes = SunAxes(_towardSun);
  const XMVECTOR texel = XMVectorReplicate(MOVING_SHADOW_METERS / static_cast<float>(_sizeTexels));
  const XMVECTOR seen = XMVector3TransformNormal(middle, XMMatrixTranspose(axes));
  const XMVECTOR snapped = XMVectorMultiply(XMVectorFloor(XMVectorDivide(seen, texel)), texel);
  const XMVECTOR reach = XMVectorSet(MOVING_SHADOW_METERS / 2.0f, MOVING_SHADOW_METERS / 2.0f, MOVING_SHADOW_REACH_METERS, 0.0f);
  return ViewOf(XMVectorSubtract(snapped, reach), XMVectorAdd(snapped, reach), axes);
}

} // namespace Neuron
