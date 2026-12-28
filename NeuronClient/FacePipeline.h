#pragma once

#include <DirectXMath.h>

#include "FlatPipeline.h"
#include "GraphicsDevice.h"
#include "IndexedMesh.h"
#include "MeshCopy.h"
#include "ShadowMaps.h"

#include <cstdint>
#include <span>

namespace Neuron
{

class FaceCopies;
class MovingCopies;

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

  /// The same, once for each of some copies, with a pipeline that reads a copy for each instance.
  void DrawPlaces(ID3D12GraphicsCommandList* _commandList, const FaceCopies& _copies) const;

  /// The same for copies that move, where they were last set.
  void DrawPlaces(ID3D12GraphicsCommandList* _commandList, const MovingCopies& _copies) const;

  /// How many bytes it takes on the GPU.
  [[nodiscard]] std::uint64_t Bytes() const noexcept
  {
    return m_bytes;
  }

private:
  friend class FacePipeline;

  void DrawCopies(ID3D12GraphicsCommandList* _commandList, const D3D12_VERTEX_BUFFER_VIEW& _copies, std::uint32_t _count) const;

  Microsoft::WRL::ComPtr<ID3D12Resource> m_places;
  Microsoft::WRL::ComPtr<ID3D12Resource> m_indices;
  Microsoft::WRL::ComPtr<ID3D12Resource> m_faces;
  D3D12_VERTEX_BUFFER_VIEW m_placesView{};
  D3D12_INDEX_BUFFER_VIEW m_indicesView{};
  Bounds m_bounds;
  std::uint64_t m_bytes = 0;
  std::uint32_t m_triangleCount = 0;
};

/// Where the copies of a mesh stand (ADR-078), on the GPU. They do not change after they are made.
class FaceCopies
{
public:
  /// Not to be called between BeginFrame and EndFrame.
  FaceCopies(GraphicsDevice& _graphics, std::span<const MeshCopy> _copies);

  [[nodiscard]] std::uint32_t Count() const noexcept
  {
    return m_count;
  }

  /// How many bytes they take on the GPU.
  [[nodiscard]] std::uint64_t Bytes() const noexcept
  {
    return m_view.SizeInBytes;
  }

private:
  friend class FaceMesh;
  friend class FacePipeline;

  Microsoft::WRL::ComPtr<ID3D12Resource> m_buffer;
  D3D12_VERTEX_BUFFER_VIEW m_view{};
  std::uint32_t m_count = 0;
};

/// Where the copies of a mesh are when they move (ADR-084): written anew for a frame, as many as there
/// are then and no more than a most that is said once. The CPU writes them where the GPU reads them, a
/// place of its own for each frame that can be in flight.
class MovingCopies
{
public:
  /// Not to be called between BeginFrame and EndFrame.
  MovingCopies(GraphicsDevice& _graphics, std::uint32_t _mostCopies);

  /// Where they are in the frame with this index. Copies past the most are left out.
  void Set(std::uint32_t _frameIndex, std::span<const MeshCopy> _copies) noexcept;

  /// How many were set last.
  [[nodiscard]] std::uint32_t Count() const noexcept
  {
    return m_view.SizeInBytes / static_cast<std::uint32_t>(sizeof(MeshCopy));
  }

  /// How many bytes they take, for all frames.
  [[nodiscard]] std::uint64_t Bytes() const noexcept
  {
    return std::uint64_t{m_mostCopies} * sizeof(MeshCopy) * GraphicsDevice::FRAME_COUNT;
  }

private:
  friend class FaceMesh;

  Microsoft::WRL::ComPtr<ID3D12Resource> m_buffer;
  std::byte* m_mapped = nullptr;
  std::uint32_t m_mostCopies = 0;
  D3D12_VERTEX_BUFFER_VIEW m_view{};
};

/// Draws meshes with shared corners (ADR-068): flat faces whose color and normal the pixel stage reads
/// from a record for each triangle. It draws in the flat pipeline's light, so a frame begins that one first. Close by, faces of
/// rock, plate and paving carry a tile (ADR-104), which every such face of the world shares.
class FacePipeline
{
public:
  /// `_shadows` are the maps that every frame will be drawn with. `_tiles` are two BC5 images for each surface that has a
  /// tile, in the order FacePS.hlsl reads them. Without any the faces are plain.
  FacePipeline(GraphicsDevice& _graphics, const ShadowMaps& _shadows, std::span<const DdsImage> _tiles);

  /// Bind the pipeline for the meshes of this frame. `_light` must have begun this frame, and has to
  /// begin again before it draws more.
  void Begin(ID3D12GraphicsCommandList* _commandList, std::uint32_t _frameIndex, const FlatPipeline& _light) const;

  /// Draw a mesh. `_world` takes the mesh's space to the world's, as a row-vector matrix.
  void Draw(ID3D12GraphicsCommandList* _commandList, const FaceMesh& _mesh, const DirectX::XMFLOAT4X4& _world) const;

  /// Draw a mesh once for each of its copies, in one draw (ADR-078). Each copy says where it stands.
  void Draw(ID3D12GraphicsCommandList* _commandList, const FaceMesh& _mesh, const FaceCopies& _copies) const;

  /// The same for copies that move, where they were last set (ADR-084).
  void Draw(ID3D12GraphicsCommandList* _commandList, const FaceMesh& _mesh, const MovingCopies& _copies) const;

private:
  Microsoft::WRL::ComPtr<ID3D12RootSignature> m_rootSignature;
  Microsoft::WRL::ComPtr<ID3D12PipelineState> m_pipelineState;
  Microsoft::WRL::ComPtr<ID3D12PipelineState> m_copiesState;
  Microsoft::WRL::ComPtr<ID3D12Resource> m_tiles;
  Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> m_heap; // the two shadow maps, and all the tiles behind them
};

} // namespace Neuron
