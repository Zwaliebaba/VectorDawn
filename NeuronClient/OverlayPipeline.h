#pragma once

#include "GraphicsDevice.h"
#include "OverlayVertex.h"

#include <cstddef>
#include <cstdint>
#include <span>

namespace Neuron
{

/// The look of what lies over the picture (ADR-022): flat triangles in the picture's own pixels, blended over whatever the
/// frame already holds, with no depth, no light and no texture. A crosshair and two bars are made of it.
class OverlayPipeline
{
public:
  explicit OverlayPipeline(GraphicsDevice& _graphics);

  /// Draw `_vertices` over the frame, which is `_widthPixels` by `_heightPixels`. Once per frame, after
  /// everything it is to lie over: a second call in the same frame would overwrite vertices the first
  /// one's draw still reads. Vertices past MAX_OVERLAY_VERTICES are not drawn.
  void Draw(ID3D12GraphicsCommandList* _commandList, std::uint32_t _frameIndex, std::uint32_t _widthPixels, std::uint32_t _heightPixels,
            std::span<const OverlayVertex> _vertices);

private:
  Microsoft::WRL::ComPtr<ID3D12RootSignature> m_rootSignature;
  Microsoft::WRL::ComPtr<ID3D12PipelineState> m_pipelineState;
  Microsoft::WRL::ComPtr<ID3D12Resource> m_vertices;
  std::byte* m_verticesMapped = nullptr; // stays mapped for as long as the buffer lives
};

} // namespace Neuron
