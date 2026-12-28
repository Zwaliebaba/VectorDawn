#pragma once

#include "Cascade.h"
#include "GraphicsDevice.h"

#include <cstdint>
#include <span>

namespace Neuron
{

/// Falling water (ADR-100): curved sheets of flat shards that speed up as they fall, foam where they land in
/// a pool, and a thin mist over it. All of it is made in the shaders from a `Cascade` and the time.
/// It is drawn in the light of FlatPipeline's frame, whose constants every call takes.
class CascadePipeline
{
public:
  explicit CascadePipeline(GraphicsDevice& _graphics);

  /// The water and the foam. They are solid, so they come with the rest of what is, before the sky.
  void DrawWater(ID3D12GraphicsCommandList* _commandList, D3D12_GPU_VIRTUAL_ADDRESS _frameConstants, std::span<const Cascade> _cascades,
                 double _seconds) const;

  /// The mist, which is blended over the picture: after the sky, and before any light that should not be dimmed by it.
  void DrawMist(ID3D12GraphicsCommandList* _commandList, D3D12_GPU_VIRTUAL_ADDRESS _frameConstants, std::span<const Cascade> _cascades,
                double _seconds) const;

private:
  void DrawEach(ID3D12GraphicsCommandList* _commandList, ID3D12PipelineState* _state, D3D12_GPU_VIRTUAL_ADDRESS _frameConstants,
                std::span<const Cascade> _cascades, double _seconds, std::uint32_t _vertices, std::uint32_t _instances) const;

  Microsoft::WRL::ComPtr<ID3D12RootSignature> m_rootSignature;
  Microsoft::WRL::ComPtr<ID3D12PipelineState> m_waterState;
  Microsoft::WRL::ComPtr<ID3D12PipelineState> m_mistState;
};

} // namespace Neuron
