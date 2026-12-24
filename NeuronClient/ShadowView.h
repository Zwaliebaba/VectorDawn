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

/// The map of what never moves (ADR-092): this much of the land around a place, across the sun and up the map.
/// Up the map the land is seen at a slant, so that at a sun of 33 degrees it covers 611 meters of level ground.
inline constexpr float STILL_SHADOW_ACROSS_METERS = 580.0f;
inline constexpr float STILL_SHADOW_UP_METERS = 333.0f;
/// The map is drawn again when the camera is this far from where the map was drawn around, on the level.
inline constexpr float STILL_SHADOW_LEAVE_METERS = 64.0f;

/// Whether the map that was drawn around `_middle` is to be drawn again for a camera at `_place`.
[[nodiscard]] bool HasLeftStillShadow(const DirectX::XMFLOAT3& _middle, const DirectX::XMFLOAT3& _place) noexcept;

/// The map of what never moves around `_middle`, which it follows in whole texels, so that no edge of a
/// shadow moves when the map is drawn again. It is as deep as the corners of `_land` that are seen in it,
/// however far along the sun, and nothing that stands up to `_tallestMeters` over the land is cut off.
[[nodiscard]] DirectX::XMFLOAT4X4 MakeStillShadowView(const DirectX::XMFLOAT3& _towardSun, const DirectX::XMFLOAT3& _middle,
                                                      const DirectX::XMUINT2& _sizeTexels, std::span<const MeshVertex> _land,
                                                      float _tallestMeters) noexcept;

/// The map of what moves: the ground the camera looks at. It follows the camera in whole texels of a map
/// that is `_sizeTexels` along each side, so that the edge of a standing shadow does not crawl as the camera moves.
[[nodiscard]] DirectX::XMFLOAT4X4 MakeMovingShadowView(const DirectX::XMFLOAT3& _towardSun, const Camera& _camera,
                                                       std::uint32_t _sizeTexels) noexcept;

} // namespace Neuron
