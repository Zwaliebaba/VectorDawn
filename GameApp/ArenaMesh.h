#pragma once

#include "Box.h"
#include "FacetGround.h"
#include "Heightfield.h"
#include "MeshVertex.h"

#include <cstdint>
#include <span>
#include <vector>

namespace Game
{

/// The ground as triangles for the renderer: two per cell, split along the same diagonal that movement
/// and shots are tested against (ADR-008), so the surface drawn is the surface collided with.
/// Three vertices to a triangle, clockwise seen from above, each with the normal of its own face
/// and the color of rock (ADR-046).
[[nodiscard]] std::vector<Neuron::MeshVertex> MakeGroundVertices(const Heightfield& _ground);

/// The ground's facets as triangles for the renderer (ADR-074): three vertices to a facet in the order it has, which
/// the build gives clockwise seen from above, each with the normal of its facet and the color of rock.
[[nodiscard]] std::vector<Neuron::MeshVertex> MakeFacetVertices(const FacetGround& _ground);

/// The color of rock (ADR-046), from Neuron::PackColor: one cool gray, whatever the slope.
[[nodiscard]] std::uint32_t RockColor() noexcept;

/// The cover as triangles: the six faces of every box, each facing out.
[[nodiscard]] std::vector<Neuron::MeshVertex> MakeCoverVertices(std::span<const Box> _cover);

/// Boxes as triangles in one color, from `Neuron::PackColor`: what stands in for a body that has no model yet.
[[nodiscard]] std::vector<Neuron::MeshVertex> MakeBoxVertices(std::span<const Box> _boxes, std::uint32_t _colorSrgb);

} // namespace Game
