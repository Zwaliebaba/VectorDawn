#include "pch.h"

#include "EffectPipeline.h"

#include "GraphicsFault.h"

#include "CompiledShader/EffectPS.h"
#include "CompiledShader/EffectVS.h"

#include <cstring>

using Microsoft::WRL::ComPtr;

namespace Neuron
{

namespace
{

// What the vertex shader declares as `cbuffer View`, field for field. A float3 and the float after it share a register.
struct ViewConstants
{
  DirectX::XMFLOAT4X4 viewProjection;
  DirectX::XMFLOAT3 cameraPosition;
  float fogPerMeter;
};

constexpr UINT VIEW_PARAMETER = 0;
constexpr UINT LAYERS_PARAMETER = 1;
constexpr UINT VIEW_VALUES = 20;
static_assert(sizeof(ViewConstants) == VIEW_VALUES * sizeof(float));

// One slot of vertices for each frame the CPU may record while the GPU still reads the one before.
constexpr std::uint64_t SLOT_BYTES = MAX_EFFECT_VERTICES * sizeof(EffectVertex);

// What is behind is dimmed by the triangle's cover and the triangle's light is added to it. The picture's
// alpha stays what it was.
constexpr D3D12_RENDER_TARGET_BLEND_DESC LIGHT_TARGET{.BlendEnable = TRUE,
                                                      .LogicOpEnable = FALSE,
                                                      .SrcBlend = D3D12_BLEND_ONE,
                                                      .DestBlend = D3D12_BLEND_INV_SRC_ALPHA,
                                                      .BlendOp = D3D12_BLEND_OP_ADD,
                                                      .SrcBlendAlpha = D3D12_BLEND_ZERO,
                                                      .DestBlendAlpha = D3D12_BLEND_ONE,
                                                      .BlendOpAlpha = D3D12_BLEND_OP_ADD,
                                                      .LogicOp = D3D12_LOGIC_OP_NOOP,
                                                      .RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL};

constexpr D3D12_DEPTH_STENCILOP_DESC NO_STENCIL{.StencilFailOp = D3D12_STENCIL_OP_KEEP,
                                                .StencilDepthFailOp = D3D12_STENCIL_OP_KEEP,
                                                .StencilPassOp = D3D12_STENCIL_OP_KEEP,
                                                .StencilFunc = D3D12_COMPARISON_FUNC_ALWAYS};

// The texture every triangle is its own light all over with: one block of four by four texels that are
// all one. A BC4 block is its two ends and then sixteen picks between them, and every pick here is the first end.
[[nodiscard]] DdsImage AllLight()
{
  DdsImage image{.widthTexels = BLOCK_SIDE_TEXELS, .heightTexels = BLOCK_SIDE_TEXELS, .mipCount = 1, .format = TextureFormat::Bc4Unorm};
  image.blocks.assign(BlockBytesOf(image.format), std::byte{0});
  image.blocks[0] = std::byte{0xFF};
  image.blocks[1] = std::byte{0xFF};
  return image;
}

[[nodiscard]] ComPtr<ID3D12RootSignature> CreateRootSignature(ID3D12Device* _device)
{
  const D3D12_DESCRIPTOR_RANGE layers{.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV,
                                      .NumDescriptors = 1,
                                      .BaseShaderRegister = 0,
                                      .RegisterSpace = 0,
                                      .OffsetInDescriptorsFromTableStart = 0};

  D3D12_ROOT_PARAMETER parameters[2] = {};
  parameters[VIEW_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
  parameters[VIEW_PARAMETER].Constants.ShaderRegister = 0;
  parameters[VIEW_PARAMETER].Constants.Num32BitValues = VIEW_VALUES;
  parameters[VIEW_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
  parameters[LAYERS_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
  parameters[LAYERS_PARAMETER].DescriptorTable.NumDescriptorRanges = 1;
  parameters[LAYERS_PARAMETER].DescriptorTable.pDescriptorRanges = &layers;
  parameters[LAYERS_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

  // Smooth between texels and between mips, and the texel at the edge for anything past it: every
  // texture is dark at its rim or ends there on purpose.
  const D3D12_STATIC_SAMPLER_DESC smooth{.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR,
                                         .AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP,
                                         .AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP,
                                         .AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP,
                                         .MipLODBias = 0.0f,
                                         .MaxAnisotropy = 1,
                                         .ComparisonFunc = D3D12_COMPARISON_FUNC_ALWAYS,
                                         .BorderColor = D3D12_STATIC_BORDER_COLOR_TRANSPARENT_BLACK,
                                         .MinLOD = 0.0f,
                                         .MaxLOD = D3D12_FLOAT32_MAX,
                                         .ShaderRegister = 0,
                                         .RegisterSpace = 0,
                                         .ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL};

  const D3D12_ROOT_SIGNATURE_DESC signatureDesc{.NumParameters = static_cast<UINT>(std::size(parameters)),
                                                .pParameters = parameters,
                                                .NumStaticSamplers = 1,
                                                .pStaticSamplers = &smooth,
                                                .Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT};
  ComPtr<ID3DBlob> serialized;
  ComPtr<ID3DBlob> errors;
  RequireSuccess(D3D12SerializeRootSignature(&signatureDesc, D3D_ROOT_SIGNATURE_VERSION_1_0, &serialized, &errors),
                 "The effect pipeline's root signature could not be serialized.");

  ComPtr<ID3D12RootSignature> rootSignature;
  RequireSuccess(_device->CreateRootSignature(0, serialized->GetBufferPointer(), serialized->GetBufferSize(), IID_PPV_ARGS(&rootSignature)),
                 "The effect pipeline's root signature could not be created.");
  return rootSignature;
}

[[nodiscard]] ComPtr<ID3D12PipelineState> CreatePipelineState(ID3D12Device* _device, ID3D12RootSignature* _rootSignature)
{
  // Neuron::EffectVertex, field for field.
  const D3D12_INPUT_ELEMENT_DESC inputElements[] = {
    {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    {"TEXCOORD", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 28, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
  };

  // Every state is spelled out, as in the flat pipeline. Depth is tested and not written, so that light is
  // hidden by what is solid and hides nothing, and a triangle is drawn whichever way round its corners run.
  const D3D12_GRAPHICS_PIPELINE_STATE_DESC pipelineDesc{
    .pRootSignature = _rootSignature,
    .VS = {.pShaderBytecode = g_EffectVS, .BytecodeLength = sizeof(g_EffectVS)},
    .PS = {.pShaderBytecode = g_EffectPS, .BytecodeLength = sizeof(g_EffectPS)},
    .BlendState = {.AlphaToCoverageEnable = FALSE,
                   .IndependentBlendEnable = FALSE,
                   .RenderTarget = {LIGHT_TARGET, LIGHT_TARGET, LIGHT_TARGET, LIGHT_TARGET, LIGHT_TARGET, LIGHT_TARGET, LIGHT_TARGET,
                                    LIGHT_TARGET}},
    .SampleMask = 0xFFFFFFFFU, // every sample; there is one
    .RasterizerState = {.FillMode = D3D12_FILL_MODE_SOLID,
                        .CullMode = D3D12_CULL_MODE_NONE,
                        .FrontCounterClockwise = FALSE,
                        .DepthBias = 0,
                        .DepthBiasClamp = 0.0f,
                        .SlopeScaledDepthBias = 0.0f,
                        .DepthClipEnable = TRUE,
                        .MultisampleEnable = FALSE,
                        .AntialiasedLineEnable = FALSE,
                        .ForcedSampleCount = 0,
                        .ConservativeRaster = D3D12_CONSERVATIVE_RASTERIZATION_MODE_OFF},
    .DepthStencilState = {.DepthEnable = TRUE,
                          .DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO,
                          .DepthFunc = D3D12_COMPARISON_FUNC_GREATER, // reversed depth: nearer is more
                          .StencilEnable = FALSE,
                          .StencilReadMask = D3D12_DEFAULT_STENCIL_READ_MASK,
                          .StencilWriteMask = D3D12_DEFAULT_STENCIL_WRITE_MASK,
                          .FrontFace = NO_STENCIL,
                          .BackFace = NO_STENCIL},
    .InputLayout = {.pInputElementDescs = inputElements, .NumElements = static_cast<UINT>(std::size(inputElements))},
    .IBStripCutValue = D3D12_INDEX_BUFFER_STRIP_CUT_VALUE_DISABLED,
    .PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE,
    .NumRenderTargets = 1,
    .RTVFormats = {GraphicsDevice::RENDER_TARGET_FORMAT},
    .DSVFormat = GraphicsDevice::DEPTH_FORMAT,
    .SampleDesc = {.Count = 1, .Quality = 0},
  };

  ComPtr<ID3D12PipelineState> pipelineState;
  RequireSuccess(_device->CreateGraphicsPipelineState(&pipelineDesc, IID_PPV_ARGS(&pipelineState)),
                 "The effect pipeline's state could not be created.");
  return pipelineState;
}

} // namespace

EffectPipeline::EffectPipeline(GraphicsDevice& _graphics, std::span<const DdsImage> _layers)
  : m_rootSignature(CreateRootSignature(_graphics.Device())),
    m_pipelineState(CreatePipelineState(_graphics.Device(), m_rootSignature.Get()))
{
  // The shader always has a texture to read, so that there is one pipeline state and one draw.
  const DdsImage allLight = AllLight();
  const std::span<const DdsImage> layers = _layers.empty() ? std::span<const DdsImage>(&allLight, 1) : _layers;
  m_layers = _graphics.CreateStaticTextureArray(layers);

  const D3D12_DESCRIPTOR_HEAP_DESC heapDesc{
    .Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, .NumDescriptors = 1, .Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, .NodeMask = 0};
  RequireSuccess(_graphics.Device()->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&m_layersHeap)),
                 "The effect pipeline's texture view heap could not be created.");
  D3D12_SHADER_RESOURCE_VIEW_DESC viewDesc{};
  viewDesc.Format = GraphicsDevice::FormatOf(layers.front().format);
  viewDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2DARRAY;
  viewDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
  viewDesc.Texture2DArray.MostDetailedMip = 0;
  viewDesc.Texture2DArray.MipLevels = layers.front().mipCount;
  viewDesc.Texture2DArray.FirstArraySlice = 0;
  viewDesc.Texture2DArray.ArraySize = static_cast<UINT>(layers.size());
  viewDesc.Texture2DArray.PlaneSlice = 0;
  viewDesc.Texture2DArray.ResourceMinLODClamp = 0.0f;
  _graphics.Device()->CreateShaderResourceView(m_layers.Get(), &viewDesc, m_layersHeap->GetCPUDescriptorHandleForHeapStart());

  // The vertices change every frame, so they live where the CPU can write them.
  const D3D12_HEAP_PROPERTIES heap{.Type = D3D12_HEAP_TYPE_UPLOAD,
                                   .CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_UNKNOWN,
                                   .MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN,
                                   .CreationNodeMask = 1,
                                   .VisibleNodeMask = 1};
  const D3D12_RESOURCE_DESC bufferDesc{.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER,
                                       .Alignment = 0,
                                       .Width = SLOT_BYTES * GraphicsDevice::FRAME_COUNT,
                                       .Height = 1,
                                       .DepthOrArraySize = 1,
                                       .MipLevels = 1,
                                       .Format = DXGI_FORMAT_UNKNOWN,
                                       .SampleDesc = {.Count = 1, .Quality = 0},
                                       .Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR,
                                       .Flags = D3D12_RESOURCE_FLAG_NONE};
  RequireSuccess(_graphics.Device()->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &bufferDesc, D3D12_RESOURCE_STATE_GENERIC_READ,
                                                             nullptr, IID_PPV_ARGS(&m_vertices)),
                 "The effect pipeline's vertex buffer could not be created.");

  const D3D12_RANGE nothingRead{.Begin = 0, .End = 0};
  void* mapped = nullptr;
  RequireSuccess(m_vertices->Map(0, &nothingRead, &mapped), "The effect pipeline's vertex buffer could not be mapped.");
  m_verticesMapped = static_cast<std::byte*>(mapped);
}

void EffectPipeline::Draw(ID3D12GraphicsCommandList* _commandList, std::uint32_t _frameIndex, const FlatPipeline::FrameDesc& _frame,
                          std::span<const EffectVertex> _vertices)
{
  const std::size_t vertexCount = DrawnEffectVertices(_vertices.size());
  if (vertexCount == 0)
  {
    return;
  }
  const std::uint64_t slotBytes = SLOT_BYTES * (_frameIndex % GraphicsDevice::FRAME_COUNT);
  const std::size_t vertexBytes = vertexCount * sizeof(EffectVertex);
  std::memcpy(m_verticesMapped + slotBytes, _vertices.data(), vertexBytes);

  const ViewConstants view{
    .viewProjection = _frame.viewProjection, .cameraPosition = _frame.cameraPositionMeters, .fogPerMeter = _frame.fogPerMeter};
  const D3D12_VERTEX_BUFFER_VIEW vertices{.BufferLocation = m_vertices->GetGPUVirtualAddress() + slotBytes,
                                          .SizeInBytes = static_cast<UINT>(vertexBytes),
                                          .StrideInBytes = sizeof(EffectVertex)};

  _commandList->SetPipelineState(m_pipelineState.Get());
  _commandList->SetGraphicsRootSignature(m_rootSignature.Get());
  _commandList->SetGraphicsRoot32BitConstants(VIEW_PARAMETER, VIEW_VALUES, &view, 0);
  ID3D12DescriptorHeap* const heaps[] = {m_layersHeap.Get()};
  _commandList->SetDescriptorHeaps(1, heaps);
  _commandList->SetGraphicsRootDescriptorTable(LAYERS_PARAMETER, m_layersHeap->GetGPUDescriptorHandleForHeapStart());
  _commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  _commandList->IASetVertexBuffers(0, 1, &vertices);
  _commandList->DrawInstanced(static_cast<UINT>(vertexCount), 1, 0, 0);
}

} // namespace Neuron
