#pragma once

#include <DirectXMath.h>

#include "Camera.h"
#include "GraphicsDevice.h"

namespace Neuron
{

/// The sky (ADR-047): a gradient from the horizon up, with clouds, wherever nothing was drawn.
class SkyPipeline
{
public:
  /// Colors are in linear light.
  struct SkyDesc
  {
    DirectX::XMFLOAT3 horizonColor{}; // what the fog ends in, too
    DirectX::XMFLOAT3 zenithColor{};
    DirectX::XMFLOAT3 cloudLitColor{};
    DirectX::XMFLOAT3 cloudShadeColor{};
    DirectX::XMFLOAT3 towardSun{0.0f, 1.0f, 0.0f}; // length one
  };

  explicit SkyPipeline(GraphicsDevice& _graphics);

  /// Fill in the sky behind everything solid that this frame has drawn: after the last of it, so that no
  /// pixel of sky is shaded that something covers, and before the effects, which are blended over it.
  void Draw(ID3D12GraphicsCommandList* _commandList, const Camera& _camera, float _aspect, const SkyDesc& _sky) const;

private:
  Microsoft::WRL::ComPtr<ID3D12RootSignature> m_rootSignature;
  Microsoft::WRL::ComPtr<ID3D12PipelineState> m_pipelineState;
};

} // namespace Neuron
