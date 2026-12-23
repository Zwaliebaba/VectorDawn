#pragma once

#include <DirectXMath.h>

#include "FlatPipeline.h"
#include "GraphicsDevice.h"
#include "ShadowMaps.h"

#include <cstddef>
#include <cstdint>
#include <span>

namespace Neuron
{

/// The ground in tiles (ADR-055): squares of a height grid that share where their vertices are and the
/// triangles between them, and differ in their heights and in a record for each triangle. It draws in the
/// flat pipeline's light, so a frame begins that one first.
class TilePipeline
{
public:
  /// What a tile has of its own, on the GPU.
  struct Tile
  {
    Microsoft::WRL::ComPtr<ID3D12Resource> heights;
    Microsoft::WRL::ComPtr<ID3D12Resource> faces;
    D3D12_VERTEX_BUFFER_VIEW heightsView{};
  };

  /// Which triangles of a tile to draw, and where the tile is.
  struct DrawDesc
  {
    DirectX::XMFLOAT2 firstMeters{}; // the world position of the tile's first vertex, east and north
    std::uint32_t firstTriangle = 0; // in the list every tile shares
    std::uint32_t triangleCount = 0;
  };

  /// How many bytes the record of one triangle is: a color as the flat pipeline's vertices carry it, and
  /// the normal toward +X and toward +Z as two 16-bit numbers from -32767 to 32767.
  static constexpr std::size_t FACE_BYTES = 8;

  /// `_places` is where each vertex of a tile is, in meters east and north of the tile's first, and
  /// `_indices` the corners of every triangle, three to a triangle, clockwise seen from the front.
  TilePipeline(GraphicsDevice& _graphics, std::span<const DirectX::XMFLOAT2> _places, std::span<const std::uint16_t> _indices);

  /// A tile from the height of each of its vertices, in meters, and a record of FACE_BYTES for each
  /// triangle of the shared list. Not to be called between BeginFrame and EndFrame.
  [[nodiscard]] Tile MakeTile(GraphicsDevice& _graphics, std::span<const float> _heightsMeters, std::span<const std::byte> _faces) const;

  /// Bind the pipeline for the tiles of this frame. `_light` must have begun this frame, and has to
  /// begin again before it draws more.
  void Begin(ID3D12GraphicsCommandList* _commandList, std::uint32_t _frameIndex, const FlatPipeline& _light,
             const ShadowMaps& _shadows) const;

  void Draw(ID3D12GraphicsCommandList* _commandList, const Tile& _tile, const DrawDesc& _draw) const;

private:
  Microsoft::WRL::ComPtr<ID3D12RootSignature> m_rootSignature;
  Microsoft::WRL::ComPtr<ID3D12PipelineState> m_pipelineState;
  Microsoft::WRL::ComPtr<ID3D12Resource> m_places;
  Microsoft::WRL::ComPtr<ID3D12Resource> m_indices;
  D3D12_VERTEX_BUFFER_VIEW m_placesView{};
  D3D12_INDEX_BUFFER_VIEW m_indicesView{};
  std::uint32_t m_vertexCount = 0;
  std::uint32_t m_triangleCount = 0;
};

} // namespace Neuron
