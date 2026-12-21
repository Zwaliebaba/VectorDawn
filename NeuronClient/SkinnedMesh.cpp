#include "pch.h"

#include "SkinnedMesh.h"

namespace Neuron
{

SkinnedMesh::SkinnedMesh(GraphicsDevice& _graphics, const SkinnedMeshData& _data)
  : m_boneCount(_data.boneCount)
{
  // A buffer of no bytes cannot be created, and a mesh of no triangles draws nothing.
  if (_data.vertices.empty() || _data.indices.empty())
  {
    return;
  }
  const std::span<const SkinnedVertex> vertices(_data.vertices);
  const std::span<const std::uint16_t> indices(_data.indices);
  m_vertexBuffer = _graphics.CreateStaticBuffer(std::as_bytes(vertices));
  m_indexBuffer = _graphics.CreateStaticBuffer(std::as_bytes(indices));
  m_vertexView = {.BufferLocation = m_vertexBuffer->GetGPUVirtualAddress(),
                  .SizeInBytes = static_cast<UINT>(vertices.size_bytes()),
                  .StrideInBytes = sizeof(SkinnedVertex)};
  m_indexView = {.BufferLocation = m_indexBuffer->GetGPUVirtualAddress(),
                 .SizeInBytes = static_cast<UINT>(indices.size_bytes()),
                 .Format = DXGI_FORMAT_R16_UINT};
  m_parts = _data.parts;
}

void SkinnedMesh::Bind(ID3D12GraphicsCommandList* _commandList) const
{
  if (m_parts.empty())
  {
    return;
  }
  _commandList->IASetVertexBuffers(0, 1, &m_vertexView);
  _commandList->IASetIndexBuffer(&m_indexView);
}

} // namespace Neuron
