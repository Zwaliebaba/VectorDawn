#pragma once

#include "DdsImage.h"
#include "Heightfield.h"

#include <DirectXMath.h>

#include <cstddef>
#include <cstdint>

namespace Game
{

/// The fewest texels the relief of a ground has on a side.
inline constexpr std::uint32_t LEAST_GROUND_RELIEF_SIDE_TEXELS = 512;

/// How many texels the relief of a ground has on a side: one for every meter of its longer side, in whole
/// blocks, no fewer than the least and no more than a texture may have.
[[nodiscard]] std::uint32_t GroundReliefSideTexels(const Heightfield& _ground) noexcept;

/// The ground from above, as the minimap shows it (ADR-051): shaded by its slope as if lit from the northwest, and
/// lighter the higher it is. North, which is +Z, is up. One channel, one mip, and it covers the field from edge to edge.
[[nodiscard]] Neuron::DdsImage MakeGroundRelief(const Heightfield& _ground);

/// Where a point of the ground is in the relief: from 0 to 1 across from the west, and from 0 to 1 down from the
/// north. Past those outside the field.
[[nodiscard]] DirectX::XMFLOAT2 ReliefPointOf(const Heightfield& _ground, float _xMeters, float _zMeters) noexcept;

/// Pack sixteen amounts from 0 to 1, a row of four at a time, as a block of BC4: eight bytes at `_outBlock`.
void PackBc4Block(const float (&_amounts)[16], std::byte* _outBlock) noexcept;

} // namespace Game
