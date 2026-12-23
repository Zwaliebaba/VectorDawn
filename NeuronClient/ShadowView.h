#pragma once

#include "Camera.h"
#include "MeshVertex.h"

#include <DirectXMath.h>

#include <cstdint>
#include <span>

namespace Neuron
{

/// A box with its sides along the axes, by its two far corners, in meters.
struct Bounds
{
  DirectX::XMFLOAT3 least{};
  DirectX::XMFLOAT3 most{};
};

/// The smallest box around some vertices. Without any it is a point at the origin.
[[nodiscard]] Bounds BoundsOf(std::span<const MeshVertex> _vertices) noexcept;

/// The smallest box around some places. Without any it is a point at the origin.
[[nodiscard]] Bounds BoundsOf(std::span<const DirectX::XMFLOAT3> _places) noexcept;

/// How much ground the map of what moves covers, along each side, and how far ahead of the camera its
/// middle is (ADR-048).
inline constexpr float MOVING_SHADOW_METERS = 70.0f;
inline constexpr float MOVING_SHADOW_AHEAD_METERS = 28.0f;

/// The matrices below take a place in the world into a shadow map, looking along the sun, without
/// perspective: x and y from -1 to 1 across the map, and z from 0 to 1 toward the sun, so that of two
/// things in line with the sun the one that shades the other has the greater z. `_towardSun` has length one.

/// The map of what never moves: everything in all of `_boxes` lands in it.
[[nodiscard]] DirectX::XMFLOAT4X4 MakeStillShadowView(const DirectX::XMFLOAT3& _towardSun, std::span<const Bounds> _boxes) noexcept;

/// The same map, for land that is wider than what throws shadows worth a texel: it is as wide as `_boxes`
/// and as deep as those and every one of `_land` that is seen in it. Land beside the map is left out, so
/// that the texels stay as small as the boxes make them; land in it, however far along the sun, is neither
/// cut off before the map nor behind it, where it would be taken for shaded.
[[nodiscard]] DirectX::XMFLOAT4X4 MakeStillShadowView(const DirectX::XMFLOAT3& _towardSun, std::span<const Bounds> _boxes,
                                                      std::span<const MeshVertex> _land) noexcept;

/// The map of what moves: the ground the camera looks at. It follows the camera in whole texels of a map
/// that is `_sizeTexels` along each side, so that the edge of a standing shadow does not crawl as the camera moves.
[[nodiscard]] DirectX::XMFLOAT4X4 MakeMovingShadowView(const DirectX::XMFLOAT3& _towardSun, const Camera& _camera,
                                                       std::uint32_t _sizeTexels) noexcept;

} // namespace Neuron
