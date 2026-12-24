#include "pch.h"

#include "ShadowView.h"

#include <algorithm>
#include <cmath>

using namespace DirectX;

namespace Neuron
{

namespace
{

// How far from the middle of the map of what moves something may be, along the sun, and still be in it.
constexpr float MOVING_SHADOW_REACH_METERS = 150.0f;
// Room before and behind what never moves, so that nothing lies on the very edge of the map's depth.
constexpr float STILL_SHADOW_MARGIN_METERS = 1.0f;
// The largest facet of the land is this long. One that reaches into the map may have every corner beside it.
constexpr float LONGEST_FACET_METERS = 64.0f;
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

bool HasLeftStillShadow(const XMFLOAT3& _middle, const XMFLOAT3& _place) noexcept
{
  return std::hypot(_place.x - _middle.x, _place.z - _middle.z) > STILL_SHADOW_LEAVE_METERS;
}

XMFLOAT4X4 MakeStillShadowView(const XMFLOAT3& _towardSun, const XMFLOAT3& _middle, const XMUINT2& _sizeTexels,
                               std::span<const MeshVertex> _land, float _tallestMeters) noexcept
{
  const XMMATRIX axes = SunAxes(_towardSun);
  const XMMATRIX toAxes = XMMatrixTranspose(axes);
  const XMVECTOR texel = XMVectorSet(STILL_SHADOW_ACROSS_METERS / static_cast<float>(_sizeTexels.x),
                                     STILL_SHADOW_UP_METERS / static_cast<float>(_sizeTexels.y), 1.0f, 1.0f);
  const XMVECTOR seenMiddle = XMVector3TransformNormal(XMLoadFloat3(&_middle), toAxes);
  XMFLOAT3 middle{};
  XMStoreFloat3(&middle, XMVectorMultiply(XMVectorFloor(XMVectorDivide(seenMiddle, texel)), texel));

  // How deep the map is, is asked of the land that is seen in it.
  float nearest = middle.z;
  float farthest = middle.z;
  for (const MeshVertex& vertex : _land)
  {
    XMFLOAT3 seen{};
    XMStoreFloat3(&seen, XMVector3TransformNormal(XMLoadFloat3(&vertex.position), toAxes));
    if (std::fabs(seen.x - middle.x) <= STILL_SHADOW_ACROSS_METERS / 2.0f + LONGEST_FACET_METERS &&
        std::fabs(seen.y - middle.y) <= STILL_SHADOW_UP_METERS / 2.0f + LONGEST_FACET_METERS)
    {
      nearest = std::min(nearest, seen.z);
      farthest = std::max(farthest, seen.z);
    }
  }
  const XMVECTOR least = XMVectorSet(middle.x - STILL_SHADOW_ACROSS_METERS / 2.0f, middle.y - STILL_SHADOW_UP_METERS / 2.0f,
                                     nearest - STILL_SHADOW_MARGIN_METERS, 0.0f);
  const XMVECTOR most = XMVectorSet(middle.x + STILL_SHADOW_ACROSS_METERS / 2.0f, middle.y + STILL_SHADOW_UP_METERS / 2.0f,
                                    farthest + _tallestMeters + STILL_SHADOW_MARGIN_METERS, 0.0f);
  return ViewOf(least, most, axes);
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
