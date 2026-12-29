#pragma once

#include "Cascade.h"
#include "GraphicsDevice.h"

#include <cstdint>
#include <span>

namespace Neuron
{

/// Falling water (ADR-105): sheets of triangles whose corners fall with the water, lumps that leave them, drops that
/// leap and foam that drifts where they land, and a thin mist over it with a rainbow. All of it is made in the
/// shaders from a `Cascade` and the time, and nothing is remembered from one frame to the next.
/// It is drawn in the light of FlatPipeline's frame, whose constants every call takes.
class CascadePipeline
{
public:
  explicit CascadePipeline(GraphicsDevice& _graphics);

  /// The water, the drops and the foam. The rock behind shows through where they are thin (ADR-110), so they come after
  /// everything that is solid, the sky and the river.
  void DrawWater(ID3D12GraphicsCommandList* _commandList, D3D12_GPU_VIRTUAL_ADDRESS _frameConstants, std::span<const Cascade> _cascades,
                 double _seconds) const;

  /// The mist, which is blended over the picture: after the water, and before any light that should not be dimmed by it.
  void DrawMist(ID3D12GraphicsCommandList* _commandList, D3D12_GPU_VIRTUAL_ADDRESS _frameConstants, std::span<const Cascade> _cascades,
                double _seconds) const;

private:
  void Begin(ID3D12GraphicsCommandList* _commandList, ID3D12PipelineState* _state, D3D12_GPU_VIRTUAL_ADDRESS _frameConstants) const;

  Microsoft::WRL::ComPtr<ID3D12RootSignature> m_rootSignature;
  Microsoft::WRL::ComPtr<ID3D12PipelineState> m_waterState;
  Microsoft::WRL::ComPtr<ID3D12PipelineState> m_mistState;
};

} // namespace Neuron
