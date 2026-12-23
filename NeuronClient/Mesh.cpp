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

MovingMesh::MovingMesh(GraphicsDevice& _graphics, std::uint32_t _mostVertices)
  : m_mostVertices(_mostVertices)
{
  // A buffer of no bytes cannot be created, and no vertices draw nothing.
  if (_mostVertices == 0)
  {
    return;
  }
  // The vertices change every frame, so they live where the CPU can write them.
  const D3D12_HEAP_PROPERTIES heap{.Type = D3D12_HEAP_TYPE_UPLOAD,
                                   .CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_UNKNOWN,
                                   .MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN,
                                   .CreationNodeMask = 1,
                                   .VisibleNodeMask = 1};
  const D3D12_RESOURCE_DESC bufferDesc{.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER,
                                       .Alignment = 0,
                                       .Width = Bytes(),
                                       .Height = 1,
                                       .DepthOrArraySize = 1,
                                       .MipLevels = 1,
                                       .Format = DXGI_FORMAT_UNKNOWN,
                                       .SampleDesc = {.Count = 1, .Quality = 0},
                                       .Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR,
                                       .Flags = D3D12_RESOURCE_FLAG_NONE};
  RequireSuccess(_graphics.Device()->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &bufferDesc, D3D12_RESOURCE_STATE_GENERIC_READ,
                                                             nullptr, IID_PPV_ARGS(&m_buffer)),
                 "The buffer of a mesh that moves could not be created.");
  const D3D12_RANGE nothingRead{.Begin = 0, .End = 0};
  void* mapped = nullptr;
  RequireSuccess(m_buffer->Map(0, &nothingRead, &mapped), "The buffer of a mesh that moves could not be mapped.");
  m_mapped = static_cast<std::byte*>(mapped);
}

void MovingMesh::Set(std::uint32_t _frameIndex, std::span<const MeshVertex> _vertices) noexcept
{
  // Whole triangles only, and no more than there is room for.
  const std::size_t count = std::min<std::size_t>(_vertices.size(), m_mostVertices) / 3 * 3;
  const std::span<const MeshVertex> kept = _vertices.first(count);
  if (m_mapped == nullptr || kept.empty())
  {
    m_view = {};
    m_vertexCount = 0;
    return;
  }
  const std::uint64_t slotBytes = std::uint64_t{m_mostVertices} * sizeof(MeshVertex) * (_frameIndex % GraphicsDevice::FRAME_COUNT);
  std::memcpy(m_mapped + slotBytes, kept.data(), kept.size_bytes());
  m_view = {.BufferLocation = m_buffer->GetGPUVirtualAddress() + slotBytes,
            .SizeInBytes = static_cast<UINT>(kept.size_bytes()),
            .StrideInBytes = sizeof(MeshVertex)};
  m_vertexCount = static_cast<std::uint32_t>(kept.size());
}

void MovingMesh::Draw(ID3D12GraphicsCommandList* _commandList) const
{
  if (m_vertexCount == 0)
  {
    return;
  }
  _commandList->IASetVertexBuffers(0, 1, &m_view);
  _commandList->DrawInstanced(m_vertexCount, 1, 0, 0);
}

} // namespace Neuron
