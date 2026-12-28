#pragma once

#include "GraphicsDevice.h"
#include "Mesh.h"
#include "SkinnedMesh.h"

#include <DirectXMath.h>

#include <cstddef>
#include <cstdint>
#include <span>

namespace Neuron
{

class FaceCopies;
class FaceMesh;

/// What the sun does not reach (ADR-048). Two depth maps, both drawn from the sun: one of what never
/// moves around the camera, drawn when the camera has left the land it was drawn for (ADR-092), and one of the bodies near the camera, drawn every frame. The flat and the
/// skinned pipeline read both.
///
/// A map is Begin, the draws, End, on a frame's command list before the device's BeginPicture. The still
/// map is drawn in the first frame and again whenever it is to be another, the moving one in every frame, also when nothing moves.
class ShadowMaps
{
public:
  static constexpr std::uint32_t STILL_WIDTH_TEXELS = 8192;
  static constexpr std::uint32_t STILL_HEIGHT_TEXELS = 4096;
  static constexpr std::uint32_t MOVING_SIZE_TEXELS = 2048;
  /// How many skinned meshes one frame may draw into the moving map. Each takes a slot of bones that the GPU reads later.
  static constexpr std::uint32_t MAX_SKINNED_DRAWS_PER_FRAME = 128;

  /// What a pipeline that reads the maps puts in its root signature: the two maps as t0 and t1, for a
  /// table of the pixel stage, and the sampler that compares a depth with them, as s0.
  static constexpr D3D12_DESCRIPTOR_RANGE MAPS_RANGE{.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV,
                                                     .NumDescriptors = 2,
                                                     .BaseShaderRegister = 0,
                                                     .RegisterSpace = 0,
                                                     .OffsetInDescriptorsFromTableStart = 0};
  static constexpr D3D12_STATIC_SAMPLER_DESC SAMPLER{.Filter = D3D12_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT,
                                                     .AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP,
                                                     .AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP,
                                                     .AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP,
                                                     .MipLODBias = 0.0f,
                                                     .MaxAnisotropy = 1,
                                                     // Lit is what is as near to the sun as the map's depth, or nearer.
                                                     .ComparisonFunc = D3D12_COMPARISON_FUNC_GREATER_EQUAL,
                                                     .BorderColor = D3D12_STATIC_BORDER_COLOR_OPAQUE_BLACK,
                                                     .MinLOD = 0.0f,
                                                     .MaxLOD = 0.0f,
                                                     .ShaderRegister = 0,
                                                     .RegisterSpace = 0,
                                                     .ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL};

  /// What the pixel stages declare at the end of `cbuffer Frame`, field for field.
  struct Constants
  {
    DirectX::XMFLOAT4X4 worldToStill{};
    DirectX::XMFLOAT4X4 worldToMoving{};
    DirectX::XMFLOAT2 stillTexel{1.0f / static_cast<float>(STILL_WIDTH_TEXELS), 1.0f / static_cast<float>(STILL_HEIGHT_TEXELS)};
    DirectX::XMFLOAT2 movingTexel{1.0f / static_cast<float>(MOVING_SIZE_TEXELS), 1.0f / static_cast<float>(MOVING_SIZE_TEXELS)};
  };

  explicit ShadowMaps(GraphicsDevice& _graphics);

  [[nodiscard]] bool HasStill() const noexcept
  {
    return m_hasStill;
  }
  [[nodiscard]] const Constants& Current() const noexcept
  {
    return m_constants;
  }

  /// Start the map of what never moves, seen through `_view` from MakeStillShadowView. At most
  /// once per frame. The frames before this one keep what they read: they are ahead of it in the queue.
  void BeginStill(ID3D12GraphicsCommandList* _commandList, const DirectX::XMFLOAT4X4& _view);
  /// Start this frame's map of what moves, seen through `_view` from MakeMovingShadowView. Once per frame:
  /// a second call would overwrite bones the first one's draws still read.
  void BeginMoving(ID3D12GraphicsCommandList* _commandList, std::uint32_t _frameIndex, const DirectX::XMFLOAT4X4& _view);

  /// Let a mesh cast. `_world` takes the mesh's space to the world's, as a row-vector matrix.
  void Draw(ID3D12GraphicsCommandList* _commandList, const Mesh& _mesh, const DirectX::XMFLOAT4X4& _world);
  /// The same for a mesh with shared corners (ADR-066), which casts by its places.
  void Draw(ID3D12GraphicsCommandList* _commandList, const FaceMesh& _mesh, const DirectX::XMFLOAT4X4& _world);
  /// And for a mesh that stands in many copies (ADR-078), all of them in one draw.
  void Draw(ID3D12GraphicsCommandList* _commandList, const FaceMesh& _mesh, const FaceCopies& _copies);
  /// Let a mesh cast in a pose, in the moving map, with the palette it is drawn with. False, with nothing
  /// drawn, when the frame has made its draws already or the palette is not the one the mesh needs.
  [[nodiscard]] bool Draw(ID3D12GraphicsCommandList* _commandList, const SkinnedMesh& _mesh, std::span<const DirectX::XMFLOAT4X4> _palette);

  /// End the map that was begun last: from here a pixel stage may read it.
  void End(ID3D12GraphicsCommandList* _commandList);

  /// Show both maps in another descriptor heap as well: two views, the first at `_view`. It is for a pipeline that reads more
  /// textures than these, because only one heap can be bound at a time.
  void Show(ID3D12Device* _device, D3D12_CPU_DESCRIPTOR_HANDLE _view) const;

  /// Hand both maps to the pipeline that is bound, as the table at `_parameter` of its root signature.
  void Bind(ID3D12GraphicsCommandList* _commandList, UINT _parameter) const;

private:
  enum class Map : std::uint8_t
  {
    Still,
    Moving
  };

  void Begin(ID3D12GraphicsCommandList* _commandList, Map _map, const DirectX::XMFLOAT4X4& _view);

  Microsoft::WRL::ComPtr<ID3D12RootSignature> m_rootSignature;
  Microsoft::WRL::ComPtr<ID3D12PipelineState> m_meshState;
  Microsoft::WRL::ComPtr<ID3D12PipelineState> m_copiesState;
  Microsoft::WRL::ComPtr<ID3D12PipelineState> m_skinnedState;
  Microsoft::WRL::ComPtr<ID3D12Resource> m_still;
  Microsoft::WRL::ComPtr<ID3D12Resource> m_moving;
  Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> m_depthHeap;
  Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> m_mapsHeap;
  Microsoft::WRL::ComPtr<ID3D12Resource> m_palettes;
  std::byte* m_palettesMapped = nullptr; // stays mapped for as long as the buffer lives
  Constants m_constants;
  UINT m_depthViewBytes = 0;
  std::uint32_t m_frameSlot = 0;
  std::uint32_t m_skinnedDrawsThisFrame = 0;
  Map m_begun = Map::Still;
  bool m_hasStill = false;
  bool m_movingWasRead = false; // since it was last drawn, so that it is the pixel stage's to give back
};

} // namespace Neuron
