#include "pch.h"

#include "IndexedMesh.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <unordered_map>

using namespace DirectX;

namespace Neuron
{

namespace
{

// The largest number a side of the square is packed to.
constexpr float PACKED_ONE = 32767.0f;
// With more places than this an index needs four bytes.
constexpr std::size_t MOST_PLACES_IN_TWO_BYTES = 65536;

// A place by its bits, so that it can be looked up: minus zero and zero are two places, which costs a
// corner here and there and never joins two that are apart.
struct PlaceBits
{
  std::uint32_t x = 0;
  std::uint32_t y = 0;
  std::uint32_t z = 0;
  [[nodiscard]] bool operator==(const PlaceBits&) const noexcept = default;
};

struct PlaceBitsHash
{
  [[nodiscard]] std::size_t operator()(const PlaceBits& _place) const noexcept
  {
    // Three multipliers that are odd and far apart, as in any mixing of three words into one.
    std::uint64_t mixed = std::uint64_t{_place.x} * 0x9E3779B97F4A7C15ULL;
    mixed ^= std::uint64_t{_place.y} * 0xC2B2AE3D27D4EB4FULL + (mixed << 6U) + (mixed >> 2U);
    mixed ^= std::uint64_t{_place.z} * 0x165667B19E3779F9ULL + (mixed << 6U) + (mixed >> 2U);
    return static_cast<std::size_t>(mixed);
  }
};

[[nodiscard]] std::int16_t PackSide(float _side) noexcept
{
  return static_cast<std::int16_t>(std::lround(std::clamp(_side, -1.0f, 1.0f) * PACKED_ONE));
}

// Two normals of one flat face that went through an export and a turn differ in their last bits: the
// models' corners disagree by up to 0.07 degrees (ADR-066). Less than this apart they are the same normal.
constexpr float SAME_NORMAL_DEGREES = 0.5f;

[[nodiscard]] bool SameLight(const MeshVertex& _one, const MeshVertex& _other) noexcept
{
  // The sine of the angle between two normals of length one is the length of their cross product. The
  // cosine would not tell so small an angle from none.
  const XMVECTOR one = XMLoadFloat3(&_one.normal);
  const XMVECTOR other = XMLoadFloat3(&_other.normal);
  const float sine = XMVectorGetX(XMVector3Length(XMVector3Cross(one, other)));
  return _one.colorSrgb == _other.colorSrgb && XMVectorGetX(XMVector3Dot(one, other)) > 0.0f &&
         sine < std::sin(XMConvertToRadians(SAME_NORMAL_DEGREES));
}

} // namespace

PackedNormal PackNormal(const XMFLOAT3& _normal) noexcept
{
  // Onto the octahedron |x| + |y| + |z| = 1, and its lower half folded outward over the corners of the square.
  const float sum = std::abs(_normal.x) + std::abs(_normal.y) + std::abs(_normal.z);
  if (sum <= 0.0f)
  {
    return {};
  }
  float across = _normal.x / sum;
  float up = _normal.z / sum;
  if (_normal.y < 0.0f)
  {
    const float foldedAcross = (1.0f - std::abs(up)) * (across >= 0.0f ? 1.0f : -1.0f);
    const float foldedUp = (1.0f - std::abs(across)) * (up >= 0.0f ? 1.0f : -1.0f);
    across = foldedAcross;
    up = foldedUp;
  }
  return {.across = PackSide(across), .up = PackSide(up)};
}

XMFLOAT3 UnpackNormal(PackedNormal _packed) noexcept
{
  float across = static_cast<float>(_packed.across) / PACKED_ONE;
  float up = static_cast<float>(_packed.up) / PACKED_ONE;
  const float height = 1.0f - std::abs(across) - std::abs(up);
  if (height < 0.0f)
  {
    const float unfoldedAcross = (1.0f - std::abs(up)) * (across >= 0.0f ? 1.0f : -1.0f);
    const float unfoldedUp = (1.0f - std::abs(across)) * (up >= 0.0f ? 1.0f : -1.0f);
    across = unfoldedAcross;
    up = unfoldedUp;
  }
  XMFLOAT3 normal;
  XMStoreFloat3(&normal, XMVector3Normalize(XMVectorSet(across, height, up, 0.0f)));
  return normal;
}

IndexedMesh MakeIndexedMesh(std::span<const MeshVertex> _vertices)
{
  const std::size_t triangles = _vertices.size() / 3;
  IndexedMesh mesh;
  mesh.indices.reserve(triangles * 3);
  mesh.faces.reserve(triangles);
  std::unordered_map<PlaceBits, std::uint32_t, PlaceBitsHash> known;
  known.reserve(triangles);
  for (std::size_t triangle = 0; triangle < triangles; ++triangle)
  {
    const std::span<const MeshVertex> corners = _vertices.subspan(triangle * 3, 3);
    for (const MeshVertex& corner : corners)
    {
      const PlaceBits bits{.x = std::bit_cast<std::uint32_t>(corner.position.x),
                           .y = std::bit_cast<std::uint32_t>(corner.position.y),
                           .z = std::bit_cast<std::uint32_t>(corner.position.z)};
      const auto [found, isNew] = known.try_emplace(bits, static_cast<std::uint32_t>(mesh.positions.size()));
      if (isNew)
      {
        mesh.positions.push_back(corner.position);
      }
      mesh.indices.push_back(found->second);
    }
    const PackedNormal normal = PackNormal(corners[0].normal);
    mesh.faces.push_back({.colorSrgb = corners[0].colorSrgb, .normalAcross = normal.across, .normalUp = normal.up});
    if (!SameLight(corners[0], corners[1]) || !SameLight(corners[0], corners[2]))
    {
      ++mesh.mixedFaces;
    }
  }
  return mesh;
}

std::size_t ListedBytes(std::size_t _vertexCount) noexcept
{
  return _vertexCount * sizeof(MeshVertex);
}

std::size_t IndexedBytes(const IndexedMesh& _mesh) noexcept
{
  const std::size_t bytesPerIndex = _mesh.positions.size() <= MOST_PLACES_IN_TWO_BYTES ? sizeof(std::uint16_t) : sizeof(std::uint32_t);
  return _mesh.positions.size() * sizeof(XMFLOAT3) + _mesh.indices.size() * bytesPerIndex + _mesh.faces.size() * sizeof(MeshFace);
}

} // namespace Neuron
