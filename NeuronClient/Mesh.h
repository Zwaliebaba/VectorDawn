#pragma once

#include "GraphicsDevice.h"
#include "MeshVertex.h"
#include "ShadowView.h"

#include <cstddef>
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

  /// The box around every triangle, in the mesh's own space.
  [[nodiscard]] const Bounds& Around() const noexcept
  {
    return m_bounds;
  }

  /// Draw every triangle with whatever pipeline the command list has bound.
  void Draw(ID3D12GraphicsCommandList* _commandList) const;

private:
  Microsoft::WRL::ComPtr<ID3D12Resource> m_vertexBuffer;
  D3D12_VERTEX_BUFFER_VIEW m_view{};
  Bounds m_bounds;
  std::uint32_t m_vertexCount = 0;
};

/// Triangles that are made anew for every frame (ADR-090): the sea. As many vertices as a frame has, and no
/// more than a most that is said once. The CPU writes them where the GPU reads them, a place of its own for
/// each frame that can be in flight.
class MovingMesh
{
public:
  /// Not to be called between BeginFrame and EndFrame.
  MovingMesh(GraphicsDevice& _graphics, std::uint32_t _mostVertices);

  /// The triangles of this frame, three vertices each, clockwise seen from the front. What is over the most is left out.
  void Set(std::uint32_t _frameIndex, std::span<const MeshVertex> _vertices) noexcept;

  [[nodiscard]] std::uint32_t VertexCount() const noexcept
  {
    return m_vertexCount;
  }

  /// How many bytes it takes: the most vertices, once for each frame in flight.
  [[nodiscard]] std::uint64_t Bytes() const noexcept
  {
    return std::uint64_t{m_mostVertices} * sizeof(MeshVertex) * GraphicsDevice::FRAME_COUNT;
  }

  /// Draw the triangles last set with whatever pipeline the command list has bound.
  void Draw(ID3D12GraphicsCommandList* _commandList) const;

private:
  Microsoft::WRL::ComPtr<ID3D12Resource> m_buffer;
  std::byte* m_mapped = nullptr;
  D3D12_VERTEX_BUFFER_VIEW m_view{};
  std::uint32_t m_mostVertices = 0;
  std::uint32_t m_vertexCount = 0;
};

} // namespace Neuron
