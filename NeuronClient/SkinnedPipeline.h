#pragma once

#include "FlatPipeline.h"
#include "GraphicsDevice.h"
#include "ShadowMaps.h"
#include "SkinnedMesh.h"

#include <DirectXMath.h>

#include <cstddef>
#include <cstdint>
#include <span>

namespace Neuron
{

/// The second look (ADR-019): a mesh that bones move, lit by the same sun, sky and fog as the flat
/// pipeline, with a color and a highlight for each of its parts. A frame binds it once with Begin and
/// then draws with it; the bones of each draw are that draw's own.
class SkinnedPipeline
{
public:
  /// How many draws one frame may make. Each takes a slot of bone matrices that the GPU reads later.
  static constexpr std::uint32_t MAX_DRAWS_PER_FRAME = 128;

  explicit SkinnedPipeline(GraphicsDevice& _graphics);

  /// Bind the pipeline, the frame's constants, which are the flat pipeline's, and the shadow maps. Once per frame: a second
  /// call in the same frame would overwrite bones the first one's draws still read.
  void Begin(ID3D12GraphicsCommandList* _commandList, std::uint32_t _frameIndex, const FlatPipeline::FrameDesc& _frame,
             const ShadowMaps& _shadows);

  /// Draw a mesh in a pose. `_palette` holds one matrix for each bone of the mesh, from ComputeSkinPalette,
  /// and takes a vertex all the way to the world. False, with nothing drawn, when the frame has made
  /// MAX_DRAWS_PER_FRAME draws already, or the palette is not the one the mesh needs.
  ///
  /// `_materials` is what to draw the mesh's parts with, one for each part in order (ADR-025): two
  /// soldiers of one mesh in different colors. Empty draws each part with its own; any other count that
  /// is not the mesh's is refused like a wrong palette.
  [[nodiscard]] bool Draw(ID3D12GraphicsCommandList* _commandList, const SkinnedMesh& _mesh, std::span<const DirectX::XMFLOAT4X4> _palette,
                          std::span<const SkinnedMaterial> _materials = {});

private:
  Microsoft::WRL::ComPtr<ID3D12RootSignature> m_rootSignature;
  Microsoft::WRL::ComPtr<ID3D12PipelineState> m_pipelineState;
  Microsoft::WRL::ComPtr<ID3D12Resource> m_frameConstants;
  Microsoft::WRL::ComPtr<ID3D12Resource> m_palettes;
  std::byte* m_frameConstantsMapped = nullptr; // both stay mapped for as long as the buffers live
  std::byte* m_palettesMapped = nullptr;
  std::uint32_t m_frameSlot = 0;
  std::uint32_t m_drawsThisFrame = 0;
};

} // namespace Neuron
