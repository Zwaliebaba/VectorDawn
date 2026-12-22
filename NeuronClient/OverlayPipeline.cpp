#include "pch.h"

#include "OverlayPipeline.h"

#include "GraphicsFault.h"

#include "CompiledShader/OverlayPS.h"
#include "CompiledShader/OverlayVS.h"

#include <cstring>

using Microsoft::WRL::ComPtr;

namespace Neuron
{

namespace
{

// What the vertex shader declares as `cbuffer Picture`: what to multiply a pixel position by to get clip space.
struct PictureConstants
{
  float clipPerPixelX;
  float clipPerPixelY;
};

constexpr UINT PICTURE_PARAMETER = 0;
constexpr UINT TEXTURES_PARAMETER = 1;
constexpr UINT PICTURE_VALUES = 2;
static_assert(sizeof(PictureConstants) == PICTURE_VALUES * sizeof(float));

// One slot of vertices for each frame the CPU may record while the GPU still reads the one before.
constexpr std::uint64_t SLOT_BYTES = MAX_OVERLAY_VERTICES * sizeof(OverlayVertex);

// A color covers what is behind it by its own alpha.
constexpr D3D12_RENDER_TARGET_BLEND_DESC BLENDED_TARGET{.BlendEnable = TRUE,
                                                        .LogicOpEnable = FALSE,
                                                        .SrcBlend = D3D12_BLEND_SRC_ALPHA,
                                                        .DestBlend = D3D12_BLEND_INV_SRC_ALPHA,
                                                        .BlendOp = D3D12_BLEND_OP_ADD,
                                                        .SrcBlendAlpha = D3D12_BLEND_ONE,
                                                        .DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA,
                                                        .BlendOpAlpha = D3D12_BLEND_OP_ADD,
                                                        .LogicOp = D3D12_LOGIC_OP_NOOP,
                                                        .RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL};

constexpr D3D12_DEPTH_STENCILOP_DESC NO_STENCIL{.StencilFailOp = D3D12_STENCIL_OP_KEEP,
                                                .StencilDepthFailOp = D3D12_STENCIL_OP_KEEP,
                                                .StencilPassOp = D3D12_STENCIL_OP_KEEP,
                                                .StencilFunc = D3D12_COMPARISON_FUNC_ALWAYS};

[[nodiscard]] ComPtr<ID3D12RootSignature> CreateRootSignature(ID3D12Device* _device)
{
  // The icons and the picture.
  const D3D12_DESCRIPTOR_RANGE textures{.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV,
                                        .NumDescriptors = 2,
                                        .BaseShaderRegister = 0,
                                        .RegisterSpace = 0,
                                        .OffsetInDescriptorsFromTableStart = 0};

  D3D12_ROOT_PARAMETER parameters[2] = {};
  parameters[PICTURE_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
  parameters[PICTURE_PARAMETER].Constants.ShaderRegister = 0;
  parameters[PICTURE_PARAMETER].Constants.Num32BitValues = PICTURE_VALUES;
  parameters[PICTURE_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
  parameters[TEXTURES_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
  parameters[TEXTURES_PARAMETER].DescriptorTable.NumDescriptorRanges = 1;
  parameters[TEXTURES_PARAMETER].DescriptorTable.pDescriptorRanges = &textures;
  parameters[TEXTURES_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

  // Smooth between texels and between mips, because an icon is drawn at whatever size the picture's height gives it.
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
                 "The overlay pipeline's root signature could not be serialized.");

  ComPtr<ID3D12RootSignature> rootSignature;
  RequireSuccess(_device->CreateRootSignature(0, serialized->GetBufferPointer(), serialized->GetBufferSize(), IID_PPV_ARGS(&rootSignature)),
                 "The overlay pipeline's root signature could not be created.");
  return rootSignature;
}

[[nodiscard]] ComPtr<ID3D12PipelineState> CreatePipelineState(ID3D12Device* _device, ID3D12RootSignature* _rootSignature)
{
  // Neuron::OverlayVertex, field for field.
  const D3D12_INPUT_ELEMENT_DESC inputElements[] = {
    {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    {"COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 8, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    {"TEXCOORD", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
  };

  // Every state is spelled out, as in the flat pipeline. Depth is neither tested nor written, and a
  // triangle is drawn whichever way round its corners run.
  const D3D12_GRAPHICS_PIPELINE_STATE_DESC pipelineDesc{
    .pRootSignature = _rootSignature,
    .VS = {.pShaderBytecode = g_OverlayVS, .BytecodeLength = sizeof(g_OverlayVS)},
    .PS = {.pShaderBytecode = g_OverlayPS, .BytecodeLength = sizeof(g_OverlayPS)},
    .BlendState = {.AlphaToCoverageEnable = FALSE,
                   .IndependentBlendEnable = FALSE,
                   .RenderTarget = {BLENDED_TARGET, BLENDED_TARGET, BLENDED_TARGET, BLENDED_TARGET, BLENDED_TARGET, BLENDED_TARGET,
                                    BLENDED_TARGET, BLENDED_TARGET}},
    .SampleMask = 0xFFFFFFFFU, // every sample; there is one
    .RasterizerState = {.FillMode = D3D12_FILL_MODE_SOLID,
                        .CullMode = D3D12_CULL_MODE_NONE,
                        .FrontCounterClockwise = FALSE,
                        .DepthBias = 0,
                        .DepthBiasClamp = 0.0f,
                        .SlopeScaledDepthBias = 0.0f,
                        .DepthClipEnable = FALSE,
                        .MultisampleEnable = FALSE,
                        .AntialiasedLineEnable = FALSE,
                        .ForcedSampleCount = 0,
                        .ConservativeRaster = D3D12_CONSERVATIVE_RASTERIZATION_MODE_OFF},
    .DepthStencilState = {.DepthEnable = FALSE,
                          .DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO,
                          .DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS,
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
    // The frame's depth buffer stays bound while the overlay is drawn, so the pipeline names its format.
    .DSVFormat = GraphicsDevice::DEPTH_FORMAT,
    .SampleDesc = {.Count = 1, .Quality = 0},
  };

  ComPtr<ID3D12PipelineState> pipelineState;
  RequireSuccess(_device->CreateGraphicsPipelineState(&pipelineDesc, IID_PPV_ARGS(&pipelineState)),
                 "The overlay pipeline's state could not be created.");
  return pipelineState;
}

} // namespace

OverlayPipeline::OverlayPipeline(GraphicsDevice& _graphics, std::span<const DdsImage> _icons, std::span<const DdsImage> _picture)
  : m_rootSignature(CreateRootSignature(_graphics.Device())),
    m_pipelineState(CreatePipelineState(_graphics.Device(), m_rootSignature.Get())),
    m_textures(_graphics, {_icons, _picture})
{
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
                 "The overlay pipeline's vertex buffer could not be created.");

  const D3D12_RANGE nothingRead{.Begin = 0, .End = 0};
  void* mapped = nullptr;
  RequireSuccess(m_vertices->Map(0, &nothingRead, &mapped), "The overlay pipeline's vertex buffer could not be mapped.");
  m_verticesMapped = static_cast<std::byte*>(mapped);
}

void OverlayPipeline::Draw(ID3D12GraphicsCommandList* _commandList, std::uint32_t _frameIndex, std::uint32_t _widthPixels,
                           std::uint32_t _heightPixels, std::span<const OverlayVertex> _vertices)
{
  const std::size_t vertexCount = DrawnOverlayVertices(_vertices.size());
  if (vertexCount == 0 || _widthPixels == 0 || _heightPixels == 0)
  {
    return;
  }
  const std::uint64_t slotBytes = SLOT_BYTES * (_frameIndex % GraphicsDevice::FRAME_COUNT);
  const std::size_t vertexBytes = vertexCount * sizeof(OverlayVertex);
  std::memcpy(m_verticesMapped + slotBytes, _vertices.data(), vertexBytes);

  const PictureConstants picture{.clipPerPixelX = 2.0f / static_cast<float>(_widthPixels),
                                 .clipPerPixelY = 2.0f / static_cast<float>(_heightPixels)};
  const D3D12_VERTEX_BUFFER_VIEW view{.BufferLocation = m_vertices->GetGPUVirtualAddress() + slotBytes,
                                      .SizeInBytes = static_cast<UINT>(vertexBytes),
                                      .StrideInBytes = sizeof(OverlayVertex)};

  _commandList->SetPipelineState(m_pipelineState.Get());
  _commandList->SetGraphicsRootSignature(m_rootSignature.Get());
  _commandList->SetGraphicsRoot32BitConstants(PICTURE_PARAMETER, PICTURE_VALUES, &picture, 0);
  m_textures.Bind(_commandList, TEXTURES_PARAMETER);
  _commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  _commandList->IASetVertexBuffers(0, 1, &view);
  _commandList->DrawInstanced(static_cast<UINT>(vertexCount), 1, 0, 0);
}

} // namespace Neuron
