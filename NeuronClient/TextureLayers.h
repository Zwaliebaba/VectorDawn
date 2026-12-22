#pragma once

#include "DdsImage.h"
#include "GraphicsDevice.h"

#include <span>

namespace Neuron
{

/// The one-channel images a pipeline draws with, as the layers of one texture (ADR-027, ADR-050), and the
/// descriptor heap that shows them to a pixel shader. What each layer is for is the caller's business.
class TextureLayers
{
public:
  /// The images must have one shape (`SameShape`), or the texture cannot be made. With none there is one
  /// layer that is full everywhere, so that a shader always has something to read.
  TextureLayers(GraphicsDevice& _graphics, std::span<const DdsImage> _images);

  /// Bind the layers to a descriptor table of the root signature that is set. Any other heap is no longer bound after it.
  void Bind(ID3D12GraphicsCommandList* _commandList, UINT _rootParameter) const;

private:
  Microsoft::WRL::ComPtr<ID3D12Resource> m_texture;
  Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> m_heap; // one view: all the layers
};

} // namespace Neuron
