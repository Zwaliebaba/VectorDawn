#pragma once

#include <DirectXMath.h>

#include "GroundShade.h"
#include "Protocol.h"

#include <cstddef>
#include <span>

namespace Game
{

/// What the bodies that stand keep the sky from (ADR-103): a ball at the feet of each, the nearest to the eye
/// first, and no more than fit into `_outShades`. How many there are. A body that jumps takes its own up with it.
[[nodiscard]] std::size_t XM_CALLCONV ShadesOf(std::span<const SoldierView> _bodies, DirectX::FXMVECTOR _eyeMeters,
                                               std::span<Neuron::GroundShade> _outShades);

} // namespace Game
