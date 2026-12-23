#pragma once

#include <DirectXMath.h>

#include "FlatPipeline.h"
#include "GraphicsDevice.h"
#include "IndexedMesh.h"
#include "ShadowMaps.h"

#include <cstdint>

namespace Neuron
{

/// A mesh with shared corners on the GPU (ADR-066): its places, the corners of its triangles, and a
/// record for each face. It does not change after it is made.
class FaceMesh
{
public:
  /// Not to be called between BeginFrame and EndFrame.
  FaceMesh(GraphicsDevice& _graphics, const IndexedMesh& _mesh);

  [[nodiscard]] std::uint32_t TriangleCount() const noexcept
  {
    return m_triangleCount;
  }

  /// The box around every place, in the mesh's own space.
  [[nodiscard]] const Bounds& Around() const noexcept
  {
    return m_bounds;
  }

  /// Draw every triangle by its places alone, with whatever pipeline the command list has bound: what a
  /// shadow map needs of a mesh.
  void DrawPlaces(ID3D12GraphicsCommandList* _commandList) const;

  /// How many bytes it takes on the GPU.
  [[nodiscard]] std::uint64_t Bytes() const noexcept
  {
    return m_bytes;
  }

private:
  friend class FacePipeline;

  Microsoft::WRL::ComPtr<ID3D12Resource> m_places;
  Microsoft::WRL::ComPtr<ID3D12Resource> m_indices;
  Microsoft::WRL::ComPtr<ID3D12Resource> m_faces;
  D3D12_VERTEX_BUFFER_VIEW m_placesView{};
  D3D12_INDEX_BUFFER_VIEW m_indicesView{};
  Bounds m_bounds;
  std::uint64_t m_bytes = 0;
  std::uint32_t m_triangleCount = 0;
};

/// Draws meshes with shared corners (ADR-068): flat faces whose color and normal the pixel stage reads
/// from a record for each triangle. It draws in the flat pipeline's light, so a frame begins that one first.
class FacePipeline
{
public:
  explicit FacePipeline(GraphicsDevice& _graphics);

  /// Bind the pipeline for the meshes of this frame. `_light` must have begun this frame, and has to
  /// begin again before it draws more.
  void Begin(ID3D12GraphicsCommandList* _commandList, std::uint32_t _frameIndex, const FlatPipeline& _light,
             const ShadowMaps& _shadows) const;

  /// Draw a mesh. `_world` takes the mesh's space to the world's, as a row-vector matrix.
  void Draw(ID3D12GraphicsCommandList* _commandList, const FaceMesh& _mesh, const DirectX::XMFLOAT4X4& _world) const;

private:
  Microsoft::WRL::ComPtr<ID3D12RootSignature> m_rootSignature;
  Microsoft::WRL::ComPtr<ID3D12PipelineState> m_pipelineState;
};

} // namespace Neuron
