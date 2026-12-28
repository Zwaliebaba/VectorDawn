#pragma once

#include "GraphicsDevice.h"
#include "SkinnedMeshData.h"

#include <cstdint>
#include <span>
#include <vector>

namespace Neuron
{

/// A skinned mesh on the GPU: vertices that bones move, the indices of its triangles, and its parts.
/// The skinned pipeline draws it; the bones come with each draw.
class SkinnedMesh
{
public:
  SkinnedMesh(GraphicsDevice& _graphics, const SkinnedMeshData& _data);

  [[nodiscard]] std::span<const SkinnedPart> Parts() const noexcept
  {
    return m_parts;
  }
  /// How many matrices a palette for this mesh holds.
  [[nodiscard]] std::uint32_t BoneCount() const noexcept
  {
    return m_boneCount;
  }

  /// Bind the mesh's buffers. Nothing is bound for a mesh without triangles, and it has no parts to draw.
  void Bind(ID3D12GraphicsCommandList* _commandList) const;

  /// Where the two buffers are, for a shader that reads them itself.
  [[nodiscard]] D3D12_GPU_VIRTUAL_ADDRESS VertexAddress() const noexcept
  {
    return m_vertexView.BufferLocation;
  }
  [[nodiscard]] D3D12_GPU_VIRTUAL_ADDRESS IndexAddress() const noexcept
  {
    return m_indexView.BufferLocation;
  }

private:
  Microsoft::WRL::ComPtr<ID3D12Resource> m_vertexBuffer;
  Microsoft::WRL::ComPtr<ID3D12Resource> m_indexBuffer;
  D3D12_VERTEX_BUFFER_VIEW m_vertexView{};
  D3D12_INDEX_BUFFER_VIEW m_indexView{};
  std::vector<SkinnedPart> m_parts;
  std::uint32_t m_boneCount = 0;
};

} // namespace Neuron
