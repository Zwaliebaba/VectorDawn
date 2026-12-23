#pragma once

#include "ShadowView.h"

#include <DirectXMath.h>

#include <span>

namespace Neuron
{

// One of many copies of a mesh (ADR-078): where it stands, how large it is and how far it is turned.
// The GPU reads these from a buffer, one for each copy, so the layout of this struct is load-bearing.

/// A copy of a mesh in the world.
struct MeshCopy
{
  DirectX::XMFLOAT3 placeMeters{}; // where the mesh's origin stands
  float scale = 1.0f;              // the same along every axis
  // To the right seen from above, around +Y: at a quarter turn what faced +Z faces +X, as a placed piece turns.
  float turnRadians = 0.0f;
};

static_assert(sizeof(MeshCopy) == 20);

/// Where a point of the mesh is in the world, for one copy: made larger, turned, then moved. The vertex
/// stages do the same (FaceCopiesVS.hlsl and ShadowCopiesVS.hlsl).
[[nodiscard]] DirectX::XMFLOAT3 PlaceInCopy(const MeshCopy& _copy, const DirectX::XMFLOAT3& _point) noexcept;

/// A direction of the mesh in the world, for one copy: turned, and of the length it had.
[[nodiscard]] DirectX::XMFLOAT3 TurnedInCopy(const MeshCopy& _copy, const DirectX::XMFLOAT3& _direction) noexcept;

/// A box that holds every copy of a mesh whose own box is `_mesh`, however each is turned. Without
/// copies it is a point at the origin.
[[nodiscard]] Bounds BoundsOfCopies(const Bounds& _mesh, std::span<const MeshCopy> _copies) noexcept;

} // namespace Neuron
