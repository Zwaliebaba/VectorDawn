#pragma once

#include "Arena.h"
#include "GroundLight.h"
#include "MeshVertex.h"

#include <span>

namespace Game
{

/// The light that the glowing faces of the sites throw on the ground of the arena (ADR-049): every lamp,
/// strip, door and emblem of `_site`, which is what MakeSiteVertices made, in the color it glows in.
/// Under a building there is none, so that nothing shows on its roof.
[[nodiscard]] Neuron::GroundLight MakeGroundLight(std::span<const Neuron::MeshVertex> _site, const Arena& _arena);

} // namespace Game
