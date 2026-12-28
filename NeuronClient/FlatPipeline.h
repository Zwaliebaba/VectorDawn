#pragma once

#include <DirectXMath.h>

#include "GraphicsDevice.h"
#include "GroundLight.h"
#include "GroundShade.h"
#include "Mesh.h"
#include "PointLight.h"
#include "ShadowMaps.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace Neuron
{

/// The first look (ADR-012): untextured, faceted triangles under a sun that casts shadows (ADR-048) and
/// a sky, fading into fog.
/// A frame binds it once with Begin and then draws meshes with it.
class FlatPipeline
{
public:
  /// What every draw of a frame shares. Colors are in linear light.
  struct FrameDesc
  {
    DirectX::XMFLOAT4X4 viewProjection{};
    DirectX::XMFLOAT3 cameraPositionMeters{};
    DirectX::XMFLOAT3 towardSun{0.0f, 1.0f, 0.0f}; // length one
    DirectX::XMFLOAT3 sunColor{1.0f, 1.0f, 1.0f};
    DirectX::XMFLOAT3 skyColor{};    // the light a face gets from above
    DirectX::XMFLOAT3 groundColor{}; // and from below
    DirectX::XMFLOAT3 fogColor{};
    DirectX::XMFLOAT3 zenithColor{}; // the sky overhead, as what shines throws it back; at the horizon it is the fog's
    float fogPerMeter = 0.0f;        // zero is no fog
    // From half this distance the fog thickens until, at it, nothing is left but the fog's color: what
    // stands at the end of sight goes into the sky and has no edge. Zero is no end.
    float fogEndMeters = 0.0f;
    // The lights of this moment, of which the first `lightCount` shine.
    std::array<PointLight, MAX_POINT_LIGHTS> lights{};
    std::uint32_t lightCount = 0;
    // What stands on the ground at this moment, of which the first `shadeCount` count.
    std::array<GroundShade, MAX_GROUND_SHADES> shades{};
    std::uint32_t shadeCount = 0;
  };

  explicit FlatPipeline(GraphicsDevice& _graphics);

  /// The light that lamps throw on the ground, from now on. Not to be called between BeginFrame and
  /// EndFrame, or while the GPU may still be drawing with the light before.
  void SetGroundLight(GraphicsDevice& _graphics, const GroundLight& _light);

  /// Bind the pipeline, the frame's constants and what the sun does not reach. Once per frame: a second call in the same frame
  /// would overwrite constants the first one's draws still read.
  void Begin(ID3D12GraphicsCommandList* _commandList, std::uint32_t _frameIndex, const FrameDesc& _frame, const ShadowMaps& _shadows);

  /// Draw a mesh. `_world` takes the mesh's space to the world's, as a row-vector matrix.
  void Draw(ID3D12GraphicsCommandList* _commandList, const Mesh& _mesh, const DirectX::XMFLOAT4X4& _world) const;
  /// The same for a mesh that moves, as it was last set.
  void Draw(ID3D12GraphicsCommandList* _commandList, const MovingMesh& _mesh, const DirectX::XMFLOAT4X4& _world) const;

  /// Where the GPU reads the constants that Begin wrote for this frame: what the shaders declare as
  /// `cbuffer Frame`. For a pipeline that draws in the same light (ADR-056).
  [[nodiscard]] D3D12_GPU_VIRTUAL_ADDRESS FrameConstantsOnGpu(std::uint32_t _frameIndex) const noexcept;

  /// And where it reads the light that lamps throw on the ground.
  [[nodiscard]] D3D12_GPU_VIRTUAL_ADDRESS GroundLightSamples() const noexcept;

private:
  Microsoft::WRL::ComPtr<ID3D12RootSignature> m_rootSignature;
  Microsoft::WRL::ComPtr<ID3D12PipelineState> m_pipelineState;
  Microsoft::WRL::ComPtr<ID3D12Resource> m_frameConstants;
  Microsoft::WRL::ComPtr<ID3D12Resource> m_groundLight; // one dark sample until there is one to show
  DirectX::XMFLOAT2 m_groundLightFirstMeters{};
  float m_groundLightPerMeter = 0.0f;
  std::uint32_t m_groundLightBlocks = 0;
  std::byte* m_frameConstantsMapped = nullptr; // stays mapped for as long as the buffer lives
};

} // namespace Neuron
