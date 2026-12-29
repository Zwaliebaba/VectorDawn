#pragma once

#include "Cascade.h"
#include "GraphicsDevice.h"
#include "RiverCorner.h"
#include "ShadowMaps.h"

#include <cstddef>
#include <cstdint>
#include <span>

namespace Neuron
{

/// Running water (ADR-106): facets that rise and sink, with foam that their flow carries and what stands around them as
/// in a mirror. The surface does not change after it is made; its waves are made in the shaders from the time.
/// It is drawn in the light of FlatPipeline's frame.
class RiverPipeline
{
public:
  /// `_triangles` are three numbers of `_corners` each, and without any nothing is drawn. `_falls` stand at the water's
  /// edge and are seen in it, the greatest first; those past MOST_FALLS are left out. Not to be called between BeginFrame
  /// and EndFrame.
  RiverPipeline(GraphicsDevice& _graphics, std::span<const RiverCorner> _corners, std::span<const std::uint32_t> _triangles,
                std::span<const Cascade> _falls);

  static constexpr std::size_t MOST_FALLS = 8;

  /// Draw it as it is at a time. The bed shows through it (ADR-110), so it comes after everything that is
  /// solid and the sky, and before the falls.
  void Draw(ID3D12GraphicsCommandList* _commandList, D3D12_GPU_VIRTUAL_ADDRESS _frameConstants, const ShadowMaps& _shadows,
            double _seconds) const;

  [[nodiscard]] std::uint32_t TriangleCount() const noexcept
  {
    return m_triangleCount;
  }

private:
  Microsoft::WRL::ComPtr<ID3D12RootSignature> m_rootSignature;
  Microsoft::WRL::ComPtr<ID3D12PipelineState> m_pipelineState;
  Microsoft::WRL::ComPtr<ID3D12Resource> m_corners;
  Microsoft::WRL::ComPtr<ID3D12Resource> m_triangles;
  Microsoft::WRL::ComPtr<ID3D12Resource> m_falls;
  std::uint32_t m_triangleCount = 0;
  std::uint32_t m_fallCount = 0;
  float m_cliffTopMeters = 0.0f;
};

} // namespace Neuron
