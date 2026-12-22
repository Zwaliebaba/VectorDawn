#include "pch.h"

#include "SkinnedMeshData.h"

#include <limits>

namespace Neuron
{

namespace
{

constexpr std::size_t MAX_INDEXED_VERTICES = std::size_t{std::numeric_limits<std::uint16_t>::max()} + 1;

[[nodiscard]] DirectX::XMFLOAT3 ColorOf(const std::array<float, 4>& _color) noexcept
{
  return {_color[0], _color[1], _color[2]};
}

} // namespace

bool MakeSkinnedMeshData(const CmoMesh& _mesh, SkinnedMeshData& _outData)
{
  _outData = {};
  if (_mesh.bones.size() > MAX_SKIN_BONES)
  {
    return false;
  }
  const bool skinned = !_mesh.skinning.empty();
  if (skinned && _mesh.skinning.size() != _mesh.vertexBuffers.size())
  {
    return false;
  }

  // The file's vertex buffers become one, and each remembers where it starts in it.
  SkinnedMeshData data;
  std::vector<std::size_t> firstVertexOf;
  for (std::size_t buffer = 0; buffer < _mesh.vertexBuffers.size(); ++buffer)
  {
    const std::vector<CmoVertex>& vertices = _mesh.vertexBuffers[buffer];
    if (skinned && _mesh.skinning[buffer].size() != vertices.size())
    {
      return false;
    }
    firstVertexOf.push_back(data.vertices.size());
    for (std::size_t vertex = 0; vertex < vertices.size(); ++vertex)
    {
      SkinnedVertex made{.position = vertices[vertex].position, .normal = vertices[vertex].normal};
      made.weights[0] = 1.0f;
      if (skinned)
      {
        const CmoSkinWeights& skin = _mesh.skinning[buffer][vertex];
        for (std::size_t slot = 0; slot < made.bones.size(); ++slot)
        {
          if (skin.bones[slot] >= MAX_SKIN_BONES)
          {
            return false;
          }
          made.bones[slot] = static_cast<std::uint8_t>(skin.bones[slot]);
          made.weights[slot] = skin.weights[slot];
        }
      }
      data.vertices.push_back(made);
    }
  }
  if (data.vertices.size() > MAX_INDEXED_VERTICES)
  {
    return false;
  }

  for (const CmoSubMesh& subMesh : _mesh.subMeshes)
  {
    if (subMesh.indexBufferIndex >= _mesh.indexBuffers.size() || subMesh.vertexBufferIndex >= _mesh.vertexBuffers.size() ||
        subMesh.materialIndex >= _mesh.materials.size())
    {
      return false;
    }
    const std::vector<std::uint16_t>& indices = _mesh.indexBuffers[subMesh.indexBufferIndex];
    const std::size_t firstVertex = firstVertexOf[subMesh.vertexBufferIndex];
    const std::size_t vertexCount = _mesh.vertexBuffers[subMesh.vertexBufferIndex].size();
    const std::size_t indexCount = std::size_t{subMesh.triangleCount} * 3;
    if (subMesh.startIndex > indices.size() || indexCount > indices.size() - subMesh.startIndex)
    {
      return false;
    }
    const CmoMaterial& material = _mesh.materials[subMesh.materialIndex];
    data.parts.push_back({.firstIndex = static_cast<std::uint32_t>(data.indices.size()),
                          .indexCount = static_cast<std::uint32_t>(indexCount),
                          .material = {.diffuse = ColorOf(material.diffuse),
                                       .specularPower = material.specularPower,
                                       .specular = ColorOf(material.specular),
                                       .emissive = ColorOf(material.emissive)}});
    for (std::size_t index = 0; index < indexCount; ++index)
    {
      const std::size_t inBuffer = indices[subMesh.startIndex + index];
      if (inBuffer >= vertexCount)
      {
        return false;
      }
      data.indices.push_back(static_cast<std::uint16_t>(firstVertex + inBuffer));
    }
  }

  data.boneCount = _mesh.bones.empty() ? 1U : static_cast<std::uint32_t>(_mesh.bones.size());
  _outData = std::move(data);
  return true;
}

} // namespace Neuron
