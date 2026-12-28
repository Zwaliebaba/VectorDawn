#pragma once

#include "Cascade.h"
#include "Fall.h"
#include "RiverCorner.h"
#include "RiverFacets.h"

#include <span>
#include <vector>

namespace Game
{

// The water that runs (style guide, section 7), handed from the land to what draws it: the falls to the cascade
// pipeline (ADR-105) and the river to the river pipeline (ADR-106). How it moves is made in their shaders from the time.

/// How large the pieces of a fall are, by its width: one for a fall about nine meters wide, and larger where it is wider,
/// so that a fall that is seen from far is not made of specks.
[[nodiscard]] float FallScaleOf(const Fall& _fall) noexcept;

/// The falls that come down, as they are drawn. One that lands in the river, wherever that starts, has a pool.
[[nodiscard]] std::vector<Neuron::Cascade> CascadesOf(std::span<const Fall> _falls, std::span<const RiverPoint> _river = {});

/// The falls among `_cascades` that are seen in the river, the widest first: those that stand close to where it starts.
/// There are none without a river.
[[nodiscard]] std::vector<Neuron::Cascade> CascadesAtTheRiver(std::span<const Neuron::Cascade> _cascades,
                                                              std::span<const RiverPoint> _river);

/// The corners of the river's surface, as they are drawn.
[[nodiscard]] std::vector<Neuron::RiverCorner> MakeRiverCorners(const RiverFacets& _river);

} // namespace Game
