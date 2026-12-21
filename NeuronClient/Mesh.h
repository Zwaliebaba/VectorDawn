#pragma once

#include "GraphicsDevice.h"
#include "MeshVertex.h"

#include <cstdint>
#include <span>

namespace Neuron
{

/// Triangles on the GPU that do not change after they are made: the ground, a box.
class Mesh
{
public:
  /// `_vertices` holds three vertices to a triangle, clockwise seen from the front.
  Mesh(GraphicsDevice& _graphics, std::span<const MeshVertex> _vertices);

  [[nodiscard]] std::uint32_t VertexCount() const noexcept
  {
    return m_vertexCount;
  }

  /// Draw every triangle with whatever pipeline the command list has bound.
  void Draw(ID3D12GraphicsCommandList* _commandList) const;

private:
  Microsoft::WRL::ComPtr<ID3D12Resource> m_vertexBuffer;
  D3D12_VERTEX_BUFFER_VIEW m_view{};
  std::uint32_t m_vertexCount = 0;
};

} // namespace Neuron
