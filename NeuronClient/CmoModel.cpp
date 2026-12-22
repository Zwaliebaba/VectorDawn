#include "pch.h"

#include "CmoModel.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <utility>

namespace Neuron
{

namespace
{

// The sizes of the file's records, in bytes. The file is packed and little-endian, and it is read a field
// at a time, so no struct here has to match its layout.
constexpr std::size_t MATERIAL_BYTES = 132;
constexpr std::size_t MATERIAL_UNREAD_BYTES = 64; // the texture transform
constexpr std::size_t SUB_MESH_BYTES = 20;
constexpr std::size_t INDEX_BYTES = 2;
constexpr std::size_t VERTEX_BYTES = 52;
constexpr std::size_t VERTEX_UNREAD_BYTES = 28; // tangent, color and texture coordinate
constexpr std::size_t SKIN_WEIGHTS_BYTES = 32;
constexpr std::size_t KEY_BYTES = 72;
constexpr std::size_t MATRIX_BYTES = 64;
constexpr std::size_t TEXTURES_PER_MATERIAL = 8;
// More bones than any mesh here will have, and few enough that sorting them parents first stays cheap
// whatever a file claims.
constexpr std::uint32_t MAX_BONES = 1024;

static_assert(MATERIAL_BYTES == 17 * sizeof(float) + MATERIAL_UNREAD_BYTES);
static_assert(VERTEX_BYTES == 6 * sizeof(float) + VERTEX_UNREAD_BYTES);

/// Walks the bytes of a file. A read past the end gives zero and marks the cursor failed, and it stays failed.
class Cursor
{
public:
  explicit Cursor(std::span<const std::byte> _bytes) noexcept
    : m_bytes(_bytes)
  {
  }

  [[nodiscard]] bool Ok() const noexcept
  {
    return !m_failed;
  }
  [[nodiscard]] std::size_t Remaining() const noexcept
  {
    return m_bytes.size() - m_at;
  }
  /// True when `_count` records of `_recordBytes` each are still there to read.
  [[nodiscard]] bool Holds(std::uint32_t _count, std::size_t _recordBytes) const noexcept
  {
    return !m_failed && _count <= Remaining() / _recordBytes;
  }

  void Skip(std::size_t _byteCount) noexcept
  {
    if (m_failed || Remaining() < _byteCount)
    {
      m_failed = true;
      return;
    }
    m_at += _byteCount;
  }

  [[nodiscard]] std::uint8_t ReadU8() noexcept
  {
    return Read<std::uint8_t>();
  }
  [[nodiscard]] std::uint16_t ReadU16() noexcept
  {
    return Read<std::uint16_t>();
  }
  [[nodiscard]] std::uint32_t ReadU32() noexcept
  {
    return Read<std::uint32_t>();
  }
  [[nodiscard]] std::int32_t ReadI32() noexcept
  {
    return Read<std::int32_t>();
  }
  [[nodiscard]] float ReadFloat() noexcept
  {
    return Read<float>();
  }
  [[nodiscard]] DirectX::XMFLOAT3 ReadFloat3() noexcept
  {
    const float x = ReadFloat();
    const float y = ReadFloat();
    const float z = ReadFloat();
    return {x, y, z};
  }
  [[nodiscard]] std::array<float, 4> ReadColor() noexcept
  {
    std::array<float, 4> color{};
    for (float& channel : color)
    {
      channel = ReadFloat();
    }
    return color;
  }
  [[nodiscard]] DirectX::XMFLOAT4X4 ReadMatrix() noexcept
  {
    DirectX::XMFLOAT4X4 matrix = IDENTITY_MATRIX;
    for (auto& row : matrix.m)
    {
      for (float& value : row)
      {
        value = ReadFloat();
      }
    }
    return matrix;
  }

  /// A count of UTF-16 code units that includes the closing zero, and then the units.
  [[nodiscard]] std::wstring ReadString()
  {
    const std::uint32_t unitCount = ReadU32();
    std::wstring text;
    if (!Holds(unitCount, sizeof(std::uint16_t)))
    {
      m_failed = true;
      return text;
    }
    bool ended = false;
    for (std::uint32_t unit = 0; unit < unitCount; ++unit)
    {
      const std::uint16_t value = ReadU16();
      ended = ended || value == 0;
      if (!ended)
      {
        text.push_back(static_cast<wchar_t>(value));
      }
    }
    return text;
  }

private:
  template <typename T> [[nodiscard]] T Read() noexcept
  {
    T value{};
    if (m_failed || Remaining() < sizeof(T))
    {
      m_failed = true;
      return value;
    }
    std::memcpy(&value, m_bytes.data() + m_at, sizeof(T));
    m_at += sizeof(T);
    return value;
  }

  std::span<const std::byte> m_bytes;
  std::size_t m_at = 0;
  bool m_failed = false;
};

[[nodiscard]] bool IsFinite(const DirectX::XMFLOAT3& _value) noexcept
{
  const DirectX::XMVECTOR value = DirectX::XMLoadFloat3(&_value);
  return !DirectX::XMVector3IsNaN(value) && !DirectX::XMVector3IsInfinite(value);
}

[[nodiscard]] CmoFault ReadMaterials(Cursor& _cursor, CmoMesh& _mesh)
{
  const std::uint32_t materialCount = _cursor.ReadU32();
  for (std::uint32_t index = 0; index < materialCount; ++index)
  {
    CmoMaterial material;
    material.name = _cursor.ReadString();
    material.ambient = _cursor.ReadColor();
    material.diffuse = _cursor.ReadColor();
    material.specular = _cursor.ReadColor();
    material.specularPower = _cursor.ReadFloat();
    material.emissive = _cursor.ReadColor();
    _cursor.Skip(MATERIAL_UNREAD_BYTES);
    // The pixel shader's name and the textures: read past, because nothing here draws with them.
    for (std::size_t text = 0; text < 1 + TEXTURES_PER_MATERIAL; ++text)
    {
      (void)_cursor.ReadString();
    }
    if (!_cursor.Ok())
    {
      return CmoFault::Truncated;
    }
    _mesh.materials.push_back(std::move(material));
  }
  return _cursor.Ok() ? CmoFault::None : CmoFault::Truncated;
}

[[nodiscard]] CmoFault ReadGeometry(Cursor& _cursor, CmoMesh& _mesh)
{
  const std::uint32_t subMeshCount = _cursor.ReadU32();
  if (!_cursor.Holds(subMeshCount, SUB_MESH_BYTES))
  {
    return CmoFault::Truncated;
  }
  _mesh.subMeshes.resize(subMeshCount);
  for (CmoSubMesh& subMesh : _mesh.subMeshes)
  {
    subMesh.materialIndex = _cursor.ReadU32();
    subMesh.indexBufferIndex = _cursor.ReadU32();
    subMesh.vertexBufferIndex = _cursor.ReadU32();
    subMesh.startIndex = _cursor.ReadU32();
    subMesh.triangleCount = _cursor.ReadU32();
  }

  const std::uint32_t indexBufferCount = _cursor.ReadU32();
  for (std::uint32_t buffer = 0; buffer < indexBufferCount; ++buffer)
  {
    const std::uint32_t indexCount = _cursor.ReadU32();
    if (!_cursor.Holds(indexCount, INDEX_BYTES))
    {
      return CmoFault::Truncated;
    }
    std::vector<std::uint16_t>& indices = _mesh.indexBuffers.emplace_back(indexCount);
    for (std::uint16_t& index : indices)
    {
      index = _cursor.ReadU16();
    }
  }

  const std::uint32_t vertexBufferCount = _cursor.ReadU32();
  for (std::uint32_t buffer = 0; buffer < vertexBufferCount; ++buffer)
  {
    const std::uint32_t vertexCount = _cursor.ReadU32();
    if (!_cursor.Holds(vertexCount, VERTEX_BYTES))
    {
      return CmoFault::Truncated;
    }
    std::vector<CmoVertex>& vertices = _mesh.vertexBuffers.emplace_back(vertexCount);
    for (CmoVertex& vertex : vertices)
    {
      vertex.position = _cursor.ReadFloat3();
      vertex.normal = _cursor.ReadFloat3();
      _cursor.Skip(VERTEX_UNREAD_BYTES);
      if (!IsFinite(vertex.position) || !IsFinite(vertex.normal))
      {
        return CmoFault::BadTransform;
      }
    }
  }

  const std::uint32_t skinningCount = _cursor.ReadU32();
  for (std::uint32_t buffer = 0; buffer < skinningCount; ++buffer)
  {
    const std::uint32_t vertexCount = _cursor.ReadU32();
    if (!_cursor.Holds(vertexCount, SKIN_WEIGHTS_BYTES))
    {
      return CmoFault::Truncated;
    }
    std::vector<CmoSkinWeights>& skin = _mesh.skinning.emplace_back(vertexCount);
    for (CmoSkinWeights& weights : skin)
    {
      for (std::uint32_t& bone : weights.bones)
      {
        bone = _cursor.ReadU32();
      }
      for (float& weight : weights.weights)
      {
        weight = _cursor.ReadFloat();
        if (!(weight >= 0.0f && weight <= 1.0f))
        {
          return _cursor.Ok() ? CmoFault::BadWeights : CmoFault::Truncated;
        }
      }
    }
  }

  (void)_cursor.ReadFloat3(); // the center of the bounding sphere
  (void)_cursor.ReadFloat();  // and its radius
  _mesh.boundsMin = _cursor.ReadFloat3();
  _mesh.boundsMax = _cursor.ReadFloat3();
  if (!_cursor.Ok())
  {
    return CmoFault::Truncated;
  }

  if (skinningCount != 0 && skinningCount != vertexBufferCount)
  {
    return CmoFault::SkinningMismatch;
  }
  for (std::size_t buffer = 0; buffer < _mesh.skinning.size(); ++buffer)
  {
    if (_mesh.skinning[buffer].size() != _mesh.vertexBuffers[buffer].size())
    {
      return CmoFault::SkinningMismatch;
    }
  }

  for (const CmoSubMesh& subMesh : _mesh.subMeshes)
  {
    if (subMesh.indexBufferIndex >= _mesh.indexBuffers.size() || subMesh.vertexBufferIndex >= _mesh.vertexBuffers.size() ||
        subMesh.materialIndex >= _mesh.materials.size() || subMesh.startIndex % 3 != 0)
    {
      return CmoFault::SubMeshOutOfRange;
    }
    const std::vector<std::uint16_t>& indices = _mesh.indexBuffers[subMesh.indexBufferIndex];
    const std::uint64_t endIndex = std::uint64_t{subMesh.startIndex} + std::uint64_t{subMesh.triangleCount} * 3;
    if (endIndex > indices.size())
    {
      return CmoFault::SubMeshOutOfRange;
    }
    const std::size_t vertexCount = _mesh.vertexBuffers[subMesh.vertexBufferIndex].size();
    for (std::uint64_t index = subMesh.startIndex; index < endIndex; ++index)
    {
      if (indices[static_cast<std::size_t>(index)] >= vertexCount)
      {
        return CmoFault::IndexOutOfRange;
      }
    }
  }
  return CmoFault::None;
}

/// Every bone once, each after its parent. False when the parents run in a circle.
[[nodiscard]] bool OrderBones(CmoMesh& _mesh)
{
  const std::size_t boneCount = _mesh.bones.size();
  std::vector<bool> placed(boneCount, false);
  _mesh.boneOrder.reserve(boneCount);
  while (_mesh.boneOrder.size() < boneCount)
  {
    const std::size_t placedBefore = _mesh.boneOrder.size();
    for (std::size_t bone = 0; bone < boneCount; ++bone)
    {
      const std::int32_t parent = _mesh.bones[bone].parent;
      if (!placed[bone] && (parent < 0 || placed[static_cast<std::size_t>(parent)]))
      {
        placed[bone] = true;
        _mesh.boneOrder.push_back(static_cast<std::uint32_t>(bone));
      }
    }
    if (_mesh.boneOrder.size() == placedBefore)
    {
      return false;
    }
  }
  return true;
}

[[nodiscard]] CmoFault ReadSkeleton(Cursor& _cursor, CmoMesh& _mesh)
{
  const std::uint32_t boneCount = _cursor.ReadU32();
  if (!_cursor.Ok())
  {
    return CmoFault::Truncated;
  }
  if (boneCount > MAX_BONES)
  {
    return CmoFault::BadHierarchy;
  }
  for (std::uint32_t index = 0; index < boneCount; ++index)
  {
    CmoBone bone;
    bone.name = _cursor.ReadString();
    bone.parent = _cursor.ReadI32();
    bone.inverseBind = _cursor.ReadMatrix();
    _cursor.Skip(MATRIX_BYTES); // the bone in the model: the inverse of the matrix before it
    const DirectX::XMFLOAT4X4 local = _cursor.ReadMatrix();
    if (!_cursor.Ok())
    {
      return CmoFault::Truncated;
    }
    if (bone.parent < -1 || bone.parent >= static_cast<std::int32_t>(boneCount))
    {
      return CmoFault::BadHierarchy;
    }
    BoneTransform unused;
    if (!FromMatrix(DirectX::XMLoadFloat4x4(&local), bone.local) || !FromMatrix(DirectX::XMLoadFloat4x4(&bone.inverseBind), unused))
    {
      return CmoFault::BadTransform;
    }
    _mesh.bones.push_back(std::move(bone));
  }
  if (!OrderBones(_mesh))
  {
    return CmoFault::BadHierarchy;
  }

  const std::uint32_t clipCount = _cursor.ReadU32();
  for (std::uint32_t index = 0; index < clipCount; ++index)
  {
    CmoClip clip;
    clip.name = _cursor.ReadString();
    clip.startSeconds = _cursor.ReadFloat();
    clip.endSeconds = _cursor.ReadFloat();
    const std::uint32_t keyCount = _cursor.ReadU32();
    if (!_cursor.Holds(keyCount, KEY_BYTES))
    {
      return CmoFault::Truncated;
    }
    if (!std::isfinite(clip.startSeconds) || !std::isfinite(clip.endSeconds) || clip.endSeconds < clip.startSeconds)
    {
      return CmoFault::BadClip;
    }
    clip.tracks.resize(boneCount);
    for (std::uint32_t key = 0; key < keyCount; ++key)
    {
      const std::uint32_t bone = _cursor.ReadU32();
      CmoKey kept;
      kept.seconds = _cursor.ReadFloat();
      const DirectX::XMFLOAT4X4 matrix = _cursor.ReadMatrix();
      if (bone >= boneCount)
      {
        return CmoFault::BoneIndexOutOfRange;
      }
      if (!std::isfinite(kept.seconds))
      {
        return CmoFault::BadClip;
      }
      if (!FromMatrix(DirectX::XMLoadFloat4x4(&matrix), kept.transform))
      {
        return CmoFault::BadTransform;
      }
      clip.tracks[bone].push_back(kept);
    }
    for (std::vector<CmoKey>& track : clip.tracks)
    {
      std::ranges::stable_sort(track, {}, &CmoKey::seconds);
    }
    _mesh.clips.push_back(std::move(clip));
  }
  return _cursor.Ok() ? CmoFault::None : CmoFault::Truncated;
}

[[nodiscard]] CmoFault ReadMesh(Cursor& _cursor, CmoMesh& _mesh)
{
  _mesh.name = _cursor.ReadString();
  if (const CmoFault fault = ReadMaterials(_cursor, _mesh); fault != CmoFault::None)
  {
    return fault;
  }
  const bool hasSkeleton = _cursor.ReadU8() != 0;
  if (const CmoFault fault = ReadGeometry(_cursor, _mesh); fault != CmoFault::None)
  {
    return fault;
  }
  if (hasSkeleton)
  {
    if (const CmoFault fault = ReadSkeleton(_cursor, _mesh); fault != CmoFault::None)
    {
      return fault;
    }
  }
  if (!_mesh.skinning.empty() && _mesh.bones.empty())
  {
    return CmoFault::SkinningMismatch;
  }
  for (const std::vector<CmoSkinWeights>& skin : _mesh.skinning)
  {
    for (const CmoSkinWeights& weights : skin)
    {
      for (const std::uint32_t bone : weights.bones)
      {
        if (bone >= _mesh.bones.size())
        {
          return CmoFault::BoneIndexOutOfRange;
        }
      }
    }
  }
  return CmoFault::None;
}

void MirrorX(BoneTransform& _transform) noexcept
{
  _transform.translation.x = -_transform.translation.x;
  _transform.rotation.y = -_transform.rotation.y;
  _transform.rotation.z = -_transform.rotation.z;
}

} // namespace

CmoFault ParseCmo(std::span<const std::byte> _bytes, CmoModel& _outModel)
{
  _outModel.meshes.clear();
  Cursor cursor(_bytes);
  CmoModel model;
  const std::uint32_t meshCount = cursor.ReadU32();
  for (std::uint32_t index = 0; index < meshCount; ++index)
  {
    CmoMesh mesh;
    if (const CmoFault fault = ReadMesh(cursor, mesh); fault != CmoFault::None)
    {
      return fault;
    }
    model.meshes.push_back(std::move(mesh));
  }
  if (!cursor.Ok())
  {
    return CmoFault::Truncated;
  }
  if (cursor.Remaining() != 0)
  {
    return CmoFault::TrailingBytes;
  }
  _outModel = std::move(model);
  return CmoFault::None;
}

CmoFault LoadCmo(const std::filesystem::path& _path, CmoModel& _outModel)
{
  _outModel.meshes.clear();
  std::ifstream file(_path, std::ios::binary | std::ios::ate);
  if (!file)
  {
    return CmoFault::CannotOpen;
  }
  const std::streamsize byteCount = file.tellg();
  if (byteCount < 0)
  {
    return CmoFault::CannotOpen;
  }
  std::vector<char> bytes(static_cast<std::size_t>(byteCount));
  file.seekg(0);
  if (byteCount > 0 && !file.read(bytes.data(), byteCount))
  {
    return CmoFault::CannotOpen;
  }
  return ParseCmo(std::as_bytes(std::span<const char>(bytes)), _outModel);
}

void MirrorX(CmoMesh& _mesh) noexcept
{
  for (std::vector<CmoVertex>& vertices : _mesh.vertexBuffers)
  {
    for (CmoVertex& vertex : vertices)
    {
      vertex.position.x = -vertex.position.x;
      vertex.normal.x = -vertex.normal.x;
    }
  }
  // A mirror turns every triangle inside out. Two corners change places to turn it back. Every part
  // starts on a multiple of three, so the triangles of a buffer are its indices three at a time.
  for (std::vector<std::uint16_t>& indices : _mesh.indexBuffers)
  {
    for (std::size_t first = 0; first + 2 < indices.size(); first += 3)
    {
      std::swap(indices[first + 1], indices[first + 2]);
    }
  }
  const float minX = -_mesh.boundsMax.x;
  _mesh.boundsMax.x = -_mesh.boundsMin.x;
  _mesh.boundsMin.x = minX;

  for (CmoBone& bone : _mesh.bones)
  {
    // Mirrored going in and mirrored coming out: the values that take X to another axis, or another axis to X, change sign.
    for (int other = 1; other < 4; ++other)
    {
      bone.inverseBind.m[0][other] = -bone.inverseBind.m[0][other];
      bone.inverseBind.m[other][0] = -bone.inverseBind.m[other][0];
    }
    MirrorX(bone.local);
  }
  for (CmoClip& clip : _mesh.clips)
  {
    for (std::vector<CmoKey>& track : clip.tracks)
    {
      for (CmoKey& key : track)
      {
        MirrorX(key.transform);
      }
    }
  }
}

std::int32_t FindBone(const CmoMesh& _mesh, std::wstring_view _name) noexcept
{
  for (std::size_t bone = 0; bone < _mesh.bones.size(); ++bone)
  {
    if (_mesh.bones[bone].name == _name)
    {
      return static_cast<std::int32_t>(bone);
    }
  }
  return -1;
}

const CmoClip* FindClip(const CmoMesh& _mesh, std::wstring_view _name) noexcept
{
  for (const CmoClip& clip : _mesh.clips)
  {
    if (clip.name == _name)
    {
      return &clip;
    }
  }
  return nullptr;
}

} // namespace Neuron
