#pragma once

#include "GraphicsDevice.h"
#include "Mesh.h"
#include "Vec3.h"

#include <DirectXMath.h>

#include <cstddef>
#include <cstdint>

namespace Neuron
{

/// The first look (ADR-012): untextured, faceted triangles under a sun and a sky, fading into fog.
/// A frame binds it once with Begin and then draws meshes with it.
class FlatPipeline
{
public:
  /// What every draw of a frame shares. Colors are in linear light.
  struct FrameDesc
  {
    DirectX::XMFLOAT4X4 viewProjection{};
    Vec3 cameraPositionMeters;
    Vec3 towardSun{0.0f, 1.0f, 0.0f}; // length one
    Vec3 sunColor{1.0f, 1.0f, 1.0f};
    Vec3 skyColor;    // the light a face gets from above
    Vec3 groundColor; // and from below
    Vec3 fogColor;
    float fogPerMeter = 0.0f; // zero is no fog
  };

  explicit FlatPipeline(GraphicsDevice& _graphics);

  /// Bind the pipeline and the frame's constants. Once per frame: a second call in the same frame
  /// would overwrite constants the first one's draws still read.
  void Begin(ID3D12GraphicsCommandList* _commandList, std::uint32_t _frameIndex, const FrameDesc& _frame);

  /// Draw a mesh. `_world` takes the mesh's space to the world's, as a row-vector matrix.
  void Draw(ID3D12GraphicsCommandList* _commandList, const Mesh& _mesh, const DirectX::XMFLOAT4X4& _world) const;

private:
  Microsoft::WRL::ComPtr<ID3D12RootSignature> m_rootSignature;
  Microsoft::WRL::ComPtr<ID3D12PipelineState> m_pipelineState;
  Microsoft::WRL::ComPtr<ID3D12Resource> m_frameConstants;
  std::byte* m_frameConstantsMapped = nullptr; // stays mapped for as long as the buffer lives
};

} // namespace Neuron
