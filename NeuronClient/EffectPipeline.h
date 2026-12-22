#pragma once

#include "DdsImage.h"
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
///
/// A triangle may show one layer of the pipeline's textures (ADR-027): a texel says how much of the
/// triangle's light and cover there is at that point. What each layer is for is the caller's business.
class EffectPipeline
{
public:
  /// `_layers` are the textures a vertex names by their place in this list. They must have one shape
  /// (`SameShape`), or the pipeline cannot be made. With none, every triangle that names a layer is its
  /// own light all over, as one that names none is.
  explicit EffectPipeline(GraphicsDevice& _graphics, std::span<const DdsImage> _layers = {});

  /// Draw `_vertices` into the frame. Once per frame, after everything solid, so that what is solid has
  /// written its depth: a second call in the same frame would overwrite vertices the first one's draw
  /// still reads. Vertices past MAX_EFFECT_VERTICES are not drawn.
  void Draw(ID3D12GraphicsCommandList* _commandList, std::uint32_t _frameIndex, const FlatPipeline::FrameDesc& _frame,
            std::span<const EffectVertex> _vertices);

private:
  Microsoft::WRL::ComPtr<ID3D12RootSignature> m_rootSignature;
  Microsoft::WRL::ComPtr<ID3D12PipelineState> m_pipelineState;
  Microsoft::WRL::ComPtr<ID3D12Resource> m_layers;
  Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> m_layersHeap; // one view: all the layers
  Microsoft::WRL::ComPtr<ID3D12Resource> m_vertices;
  std::byte* m_verticesMapped = nullptr; // stays mapped for as long as the buffer lives
};

} // namespace Neuron
