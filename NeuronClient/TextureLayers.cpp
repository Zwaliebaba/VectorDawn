#include "pch.h"

#include "TextureLayers.h"

#include "GraphicsFault.h"

namespace Neuron
{

namespace
{

// One block of four by four texels that are all one. A BC4 block is its two ends and then sixteen picks
// between them, and every pick here is the first end.
[[nodiscard]] DdsImage FullEverywhere()
{
  DdsImage image{.widthTexels = BLOCK_SIDE_TEXELS, .heightTexels = BLOCK_SIDE_TEXELS, .mipCount = 1, .format = TextureFormat::Bc4Unorm};
  image.blocks.assign(BlockBytesOf(image.format), std::byte{0});
  image.blocks[0] = std::byte{0xFF};
  image.blocks[1] = std::byte{0xFF};
  return image;
}

} // namespace

void ShowLayers(ID3D12Device* _device, ID3D12Resource* _texture, std::span<const DdsImage> _layers, D3D12_CPU_DESCRIPTOR_HANDLE _view)
{
  D3D12_SHADER_RESOURCE_VIEW_DESC viewDesc{};
  viewDesc.Format = GraphicsDevice::FormatOf(_layers.front().format);
  viewDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2DARRAY;
  viewDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
  viewDesc.Texture2DArray.MostDetailedMip = 0;
  viewDesc.Texture2DArray.MipLevels = _layers.front().mipCount;
  viewDesc.Texture2DArray.FirstArraySlice = 0;
  viewDesc.Texture2DArray.ArraySize = static_cast<UINT>(_layers.size());
  viewDesc.Texture2DArray.PlaneSlice = 0;
  viewDesc.Texture2DArray.ResourceMinLODClamp = 0.0f;
  _device->CreateShaderResourceView(_texture, &viewDesc, _view);
}

TextureLayers::TextureLayers(GraphicsDevice& _graphics, std::initializer_list<std::span<const DdsImage>> _sets)
{
  const D3D12_DESCRIPTOR_HEAP_DESC heapDesc{.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,
                                            .NumDescriptors = static_cast<UINT>(_sets.size()),
                                            .Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE,
                                            .NodeMask = 0};
  RequireSuccess(_graphics.Device()->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&m_heap)), "A texture view heap could not be created.");
  const UINT viewBytes = _graphics.Device()->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
  D3D12_CPU_DESCRIPTOR_HANDLE view = m_heap->GetCPUDescriptorHandleForHeapStart();

  const DdsImage full = FullEverywhere();
  m_textures.reserve(_sets.size());
  for (const std::span<const DdsImage>& set : _sets)
  {
    const std::span<const DdsImage> images = set.empty() ? std::span<const DdsImage>(&full, 1) : set;
    m_textures.push_back(_graphics.CreateStaticTextureArray(images));
    ShowLayers(_graphics.Device(), m_textures.back().Get(), images, view);
    view.ptr += viewBytes;
  }
}

void TextureLayers::Bind(ID3D12GraphicsCommandList* _commandList, UINT _rootParameter) const
{
  ID3D12DescriptorHeap* const heaps[] = {m_heap.Get()};
  _commandList->SetDescriptorHeaps(1, heaps);
  _commandList->SetGraphicsRootDescriptorTable(_rootParameter, m_heap->GetGPUDescriptorHandleForHeapStart());
}

} // namespace Neuron
