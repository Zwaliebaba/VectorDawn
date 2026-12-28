#pragma once

#include "GraphicsDevice.h"
#include "ShadowMaps.h"

#include <cstdint>
#include <span>

namespace Neuron
{

/// How deep a sea is, on a square of places, a row along X after another. `depthMeters` has `side` times `side` of them.
struct SeaDepthField
{
  float firstXMeters = 0.0f;
  float firstZMeters = 0.0f;
  float stepMeters = 1.0f;
  std::uint32_t side = 0;
  std::span<const float> depthMeters;
};

/// The sea (ADR-107): waves whose facets are small near the camera and large far off, as far as anybody sees. The waves are
/// made in the shaders from the time, and get lower where it is less deep. It is drawn in the light of FlatPipeline's frame.
class SeaPipeline
{
public:
  /// `_seaMeters` is how high the sea stands when it is still. Without any depths there is no sea. Not to be called between
  /// BeginFrame and EndFrame.
  SeaPipeline(GraphicsDevice& _graphics, const SeaDepthField& _depths, float _seaMeters);

  /// Draw it as it is at a time. It is solid, so it comes with the rest of what is, before the sky, and best after the land,
  /// which hides most of it.
  void Draw(ID3D12GraphicsCommandList* _commandList, D3D12_GPU_VIRTUAL_ADDRESS _frameConstants, const ShadowMaps& _shadows,
            double _seconds) const;

  /// How many triangles the vertex stage works out. It leaves out those behind the camera and those under the land.
  [[nodiscard]] std::uint32_t TriangleCount() const noexcept;

private:
  Microsoft::WRL::ComPtr<ID3D12RootSignature> m_rootSignature;
  Microsoft::WRL::ComPtr<ID3D12PipelineState> m_pipelineState;
  Microsoft::WRL::ComPtr<ID3D12Resource> m_depths;
  SeaDepthField m_field; // without its places, which are in the buffer
  float m_seaMeters = 0.0f;
};

} // namespace Neuron
