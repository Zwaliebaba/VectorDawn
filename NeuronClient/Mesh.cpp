#include "pch.h"

#include "Mesh.h"

#include "GraphicsFault.h"

#include <algorithm>
#include <cstring>

namespace Neuron
{

Mesh::Mesh(GraphicsDevice& _graphics, std::span<const MeshVertex> _vertices)
  : m_bounds(BoundsOf(_vertices)),
    m_vertexCount(static_cast<std::uint32_t>(_vertices.size()))
{
  // A buffer of no bytes cannot be created, and a mesh of no triangles draws nothing.
  if (_vertices.empty())
  {
    return;
  }
  m_vertexBuffer = _graphics.CreateStaticBuffer(std::as_bytes(_vertices));
  m_view = {.BufferLocation = m_vertexBuffer->GetGPUVirtualAddress(),
            .SizeInBytes = static_cast<UINT>(_vertices.size_bytes()),
            .StrideInBytes = sizeof(MeshVertex)};
}

void Mesh::Draw(ID3D12GraphicsCommandList* _commandList) const
{
  if (m_vertexCount == 0)
  {
    return;
  }
  _commandList->IASetVertexBuffers(0, 1, &m_view);
  _commandList->DrawInstanced(m_vertexCount, 1, 0, 0);
}

} // namespace Neuron
