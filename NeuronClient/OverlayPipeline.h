#pragma once

#include "DdsImage.h"
#include "GraphicsDevice.h"
#include "OverlayVertex.h"
#include "TextureLayers.h"

#include <cstddef>
#include <cstdint>
#include <span>

namespace Neuron
{

/// The look of what lies over the picture (ADR-022): flat triangles in the picture's own pixels, blended over whatever the
/// frame already holds, with no depth and no light. A crosshair and two bars are made of it.
///
/// A triangle may show one layer of the pipeline's icons (ADR-050): a texel says how much of the triangle's
/// color there is at that point. What each layer shows is the caller's business.
class OverlayPipeline
{
public:
  /// `_icons` are the images a vertex names by their place in this list. They must have one shape
  /// (`SameShape`), or the pipeline cannot be made. With none, every triangle that names a layer is its own
  /// color all over, as one that names none is. `_picture` is at most one image of any shape, for the
  /// triangles that name `OVERLAY_PICTURE_LAYER`, and it is drawn as the icons are.
  explicit OverlayPipeline(GraphicsDevice& _graphics, std::span<const DdsImage> _icons = {}, std::span<const DdsImage> _picture = {});

  /// Draw `_vertices` over the frame, which is `_widthPixels` by `_heightPixels`. Once per frame, after
  /// everything it is to lie over: a second call in the same frame would overwrite vertices the first
  /// one's draw still reads. Vertices past MAX_OVERLAY_VERTICES are not drawn.
  void Draw(ID3D12GraphicsCommandList* _commandList, std::uint32_t _frameIndex, std::uint32_t _widthPixels, std::uint32_t _heightPixels,
            std::span<const OverlayVertex> _vertices);

private:
  Microsoft::WRL::ComPtr<ID3D12RootSignature> m_rootSignature;
  Microsoft::WRL::ComPtr<ID3D12PipelineState> m_pipelineState;
  TextureLayers m_textures; // the icons, and then the picture
  Microsoft::WRL::ComPtr<ID3D12Resource> m_vertices;
  std::byte* m_verticesMapped = nullptr; // stays mapped for as long as the buffer lives
};

} // namespace Neuron
