#pragma once

#include "GraphicsDevice.h"

#include <cstdint>

namespace Neuron
{

/// The halo around lights (ADR-049). What is a light's own color in the picture is made smaller step by
/// step and laid over itself again, which spreads it, and is added to the picture on its way to the screen.
/// The light itself keeps its color: only what is around it changes.
class HaloPipeline
{
public:
  explicit HaloPipeline(GraphicsDevice& _graphics);

  /// Follow the device to a new size. After its Resize and before BeginFrame.
  void Resize(const GraphicsDevice& _graphics);

  /// Make the halo from the picture: between the device's EndPicture and BeginScreen.
  void Build(ID3D12GraphicsCommandList* _commandList);

  /// Cover the screen with the picture and its halo: the first draw after BeginScreen.
  void Compose(ID3D12GraphicsCommandList* _commandList) const;

private:
  // How often the light is halved in size. The last is a sixty-fourth of the picture's, and spreads widest.
  static constexpr std::uint32_t MOST_STEPS = 6;

  [[nodiscard]] D3D12_CPU_DESCRIPTOR_HANDLE TargetView(std::uint32_t _step) const noexcept;
  // The picture is view zero, and after it come the steps.
  void Read(ID3D12GraphicsCommandList* _commandList, UINT _parameter, std::uint32_t _view) const;
  void Step(ID3D12GraphicsCommandList* _commandList, std::uint32_t _step, D3D12_RESOURCE_STATES _before,
            D3D12_RESOURCE_STATES _after) const;
  void Cover(ID3D12GraphicsCommandList* _commandList, std::uint32_t _step) const;

  Microsoft::WRL::ComPtr<ID3D12RootSignature> m_rootSignature;
  Microsoft::WRL::ComPtr<ID3D12PipelineState> m_shrinkState;
  Microsoft::WRL::ComPtr<ID3D12PipelineState> m_spreadState;
  Microsoft::WRL::ComPtr<ID3D12PipelineState> m_composeState;
  Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> m_targetHeap;
  Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> m_readHeap;
  Microsoft::WRL::ComPtr<ID3D12Resource> m_halo; // a mip for each step
  UINT m_targetViewBytes = 0;
  UINT m_readViewBytes = 0;
  std::uint32_t m_widthPixels = 0; // of the picture
  std::uint32_t m_heightPixels = 0;
  std::uint32_t m_stepCount = 0;
};

} // namespace Neuron
