#pragma once

#include "EffectVertex.h"
#include "FlatPipeline.h"
#include "GraphicsDevice.h"

#include <cstddef>
#include <cstdint>
#include <span>

namespace Neuron
{

/// The look of things that are light and not matter (ADR-025): a bolt, a muzzle flash, a spark. Triangles
/// placed in the world that add their light to the picture and may cover some of what is behind them,
/// hidden by what is solid in front of them and never hiding each other by depth, dimmed by the frame's
/// fog and by nothing else.
class EffectPipeline
{
public:
  explicit EffectPipeline(GraphicsDevice& _graphics);

  /// Draw `_vertices` into the frame. Once per frame, after everything solid, so that what is solid has
  /// written its depth: a second call in the same frame would overwrite vertices the first one's draw
  /// still reads. Vertices past MAX_EFFECT_VERTICES are not drawn.
  void Draw(ID3D12GraphicsCommandList* _commandList, std::uint32_t _frameIndex, const FlatPipeline::FrameDesc& _frame,
            std::span<const EffectVertex> _vertices);

private:
  Microsoft::WRL::ComPtr<ID3D12RootSignature> m_rootSignature;
  Microsoft::WRL::ComPtr<ID3D12PipelineState> m_pipelineState;
  Microsoft::WRL::ComPtr<ID3D12Resource> m_vertices;
  std::byte* m_verticesMapped = nullptr; // stays mapped for as long as the buffer lives
};

} // namespace Neuron
