#pragma once

#include "DdsImage.h"
#include "GraphicsDevice.h"

#include <initializer_list>
#include <span>
#include <vector>

namespace Neuron
{

/// Show `_texture`, made from `_layers` by `GraphicsDevice::CreateStaticTextureArray`, to a shader: a view of all of its
/// layers and mips at `_view`, a place in a descriptor heap.
void ShowLayers(ID3D12Device* _device, ID3D12Resource* _texture, std::span<const DdsImage> _layers, D3D12_CPU_DESCRIPTOR_HANDLE _view);

/// The one-channel images a pipeline draws with, as the layers of a texture for each set of them (ADR-027, ADR-050,
/// ADR-051), and the descriptor heap that shows them to a pixel shader. The sets are together because only one such heap
/// can be bound at a time. What each layer is for is the caller's business.
class TextureLayers
{
public:
  /// The images of a set must have one shape (`SameShape`), or its texture cannot be made. A set of none is one
  /// layer that is full everywhere, so that a shader always has something to read.
  TextureLayers(GraphicsDevice& _graphics, std::initializer_list<std::span<const DdsImage>> _sets);

  /// Bind the sets, in their order, to a descriptor table of the root signature that is set. Any other heap is no longer bound after it.
  void Bind(ID3D12GraphicsCommandList* _commandList, UINT _rootParameter) const;

private:
  std::vector<Microsoft::WRL::ComPtr<ID3D12Resource>> m_textures;
  Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> m_heap; // one view for each set: all its layers
};

} // namespace Neuron
