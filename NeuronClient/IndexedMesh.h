#pragma once

#include "MeshVertex.h"

#include <DirectXMath.h>

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace Neuron
{

// A mesh as corners that are shared and a record for each face (ADR-066), made from the list of three
// vertices to a triangle that everything in the game builds (ADR-012). What a face is lit by, its normal
// and its color, is said once for the face and not three times for its corners.

/// What a face is lit by, as the GPU reads it.
struct MeshFace
{
  std::uint32_t colorSrgb = 0; // from PackColor or PackLight
  // The normal as a point of a square, each side from -32767 to 32767: `PackNormal` and `UnpackNormal`.
  std::int16_t normalAcross = 0;
  std::int16_t normalUp = 0;
};

// The pixel stage reads these by their place in a buffer, so the layout of this struct is load-bearing.
static_assert(sizeof(MeshFace) == 8);

/// A mesh with its corners shared.
struct IndexedMesh
{
  std::vector<DirectX::XMFLOAT3> positions; // each place once
  std::vector<std::uint32_t> indices;       // three to a triangle, into `positions`, clockwise seen from the front
  std::vector<MeshFace> faces;              // one to a triangle, in the triangles' order
  // How many triangles had corners that did not agree on the color, or on the normal by half a degree
  // or more. Such a triangle is drawn with what its first corner says, so a mesh that counts any is not
  // drawn as it was made.
  std::uint32_t mixedFaces = 0;
};

/// A direction of length one as two numbers: folded onto the eight faces of an octahedron and from there
/// onto a square. Every direction has a place and none is favored, which a pair of angles would do.
struct PackedNormal
{
  std::int16_t across = 0;
  std::int16_t up = 0;
};
[[nodiscard]] PackedNormal PackNormal(const DirectX::XMFLOAT3& _normal) noexcept;

/// The direction a packed normal stands for, of length one.
[[nodiscard]] DirectX::XMFLOAT3 UnpackNormal(PackedNormal _packed) noexcept;

/// The same triangles with their corners shared. Two corners are one when their places are the same to
/// the last bit. `_vertices` holds three to a triangle; what is left over of a count that is no multiple
/// of three is dropped.
[[nodiscard]] IndexedMesh MakeIndexedMesh(std::span<const MeshVertex> _vertices);

/// How many bytes a mesh takes on the GPU as a list of vertices, and with its corners shared: the
/// places, the indices in two bytes each when there are few enough places and in four otherwise, and the faces.
[[nodiscard]] std::size_t ListedBytes(std::size_t _vertexCount) noexcept;
[[nodiscard]] std::size_t IndexedBytes(const IndexedMesh& _mesh) noexcept;

} // namespace Neuron
