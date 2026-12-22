#include "pch.h"

#include "HaloPipeline.h"

#include "GraphicsFault.h"

#include "CompiledShader/HaloComposePS.h"
#include "CompiledShader/HaloShrinkPS.h"
#include "CompiledShader/HaloSpreadPS.h"
#include "CompiledShader/HaloVS.h"

#include <algorithm>
#include <span>

using Microsoft::WRL::ComPtr;

namespace Neuron
{

namespace
{

// Light without a sign and without an alpha, in half the bytes of a format that has them.
constexpr DXGI_FORMAT HALO_FORMAT = DXGI_FORMAT_R11G11B10_FLOAT;

constexpr UINT VALUES_PARAMETER = 0;
constexpr UINT SOURCE_PARAMETER = 1;
constexpr UINT HALO_PARAMETER = 2;

// What the shaders declare as `cbuffer Halo`.
struct HaloConstants
{
  float sourceTexelWidth;
  float sourceTexelHeight;
  std::uint32_t sourceIsPicture;
};
constexpr UINT HALO_VALUES = 3;
static_assert(sizeof(HaloConstants) == HALO_VALUES * sizeof(float));

constexpr D3D12_RENDER_TARGET_BLEND_DESC OPAQUE_TARGET{.BlendEnable = FALSE,
                                                       .LogicOpEnable = FALSE,
                                                       .SrcBlend = D3D12_BLEND_ONE,
                                                       .DestBlend = D3D12_BLEND_ZERO,
                                                       .BlendOp = D3D12_BLEND_OP_ADD,
                                                       .SrcBlendAlpha = D3D12_BLEND_ONE,
                                                       .DestBlendAlpha = D3D12_BLEND_ZERO,
                                                       .BlendOpAlpha = D3D12_BLEND_OP_ADD,
                                                       .LogicOp = D3D12_LOGIC_OP_NOOP,
                                                       .RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL};

// Adds to what is there.
constexpr D3D12_RENDER_TARGET_BLEND_DESC ADDED_TARGET{.BlendEnable = TRUE,
                                                      .LogicOpEnable = FALSE,
                                                      .SrcBlend = D3D12_BLEND_ONE,
                                                      .DestBlend = D3D12_BLEND_ONE,
                                                      .BlendOp = D3D12_BLEND_OP_ADD,
                                                      .SrcBlendAlpha = D3D12_BLEND_ONE,
                                                      .DestBlendAlpha = D3D12_BLEND_ONE,
                                                      .BlendOpAlpha = D3D12_BLEND_OP_ADD,
                                                      .LogicOp = D3D12_LOGIC_OP_NOOP,
                                                      .RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL};

constexpr D3D12_DEPTH_STENCILOP_DESC NO_STENCIL{.StencilFailOp = D3D12_STENCIL_OP_KEEP,
                                                .StencilDepthFailOp = D3D12_STENCIL_OP_KEEP,
                                                .StencilPassOp = D3D12_STENCIL_OP_KEEP,
                                                .StencilFunc = D3D12_COMPARISON_FUNC_ALWAYS};

[[nodiscard]] ComPtr<ID3D12RootSignature> CreateRootSignature(ID3D12Device* _device)
{
  // One view for what is read, and one more for the halo when the picture is what is read.
  const D3D12_DESCRIPTOR_RANGE source{.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV,
                                      .NumDescriptors = 1,
                                      .BaseShaderRegister = 0,
                                      .RegisterSpace = 0,
                                      .OffsetInDescriptorsFromTableStart = 0};
  const D3D12_DESCRIPTOR_RANGE halo{.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV,
                                    .NumDescriptors = 1,
                                    .BaseShaderRegister = 1,
                                    .RegisterSpace = 0,
                                    .OffsetInDescriptorsFromTableStart = 0};
  D3D12_ROOT_PARAMETER parameters[3] = {};
  parameters[VALUES_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
  parameters[VALUES_PARAMETER].Constants.ShaderRegister = 0;
  parameters[VALUES_PARAMETER].Constants.Num32BitValues = HALO_VALUES;
  parameters[VALUES_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
  parameters[SOURCE_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
  parameters[SOURCE_PARAMETER].DescriptorTable.NumDescriptorRanges = 1;
  parameters[SOURCE_PARAMETER].DescriptorTable.pDescriptorRanges = &source;
  parameters[SOURCE_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
  parameters[HALO_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
  parameters[HALO_PARAMETER].DescriptorTable.NumDescriptorRanges = 1;
  parameters[HALO_PARAMETER].DescriptorTable.pDescriptorRanges = &halo;
  parameters[HALO_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

  const D3D12_STATIC_SAMPLER_DESC smooth{.Filter = D3D12_FILTER_MIN_MAG_LINEAR_MIP_POINT,
                                         .AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP,
                                         .AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP,
                                         .AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP,
                                         .MipLODBias = 0.0f,
                                         .MaxAnisotropy = 1,
                                         .ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER,
                                         .BorderColor = D3D12_STATIC_BORDER_COLOR_OPAQUE_BLACK,
                                         .MinLOD = 0.0f,
                                         .MaxLOD = 0.0f,
                                         .ShaderRegister = 0,
                                         .RegisterSpace = 0,
                                         .ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL};
  const D3D12_ROOT_SIGNATURE_DESC signatureDesc{.NumParameters = 3,
                                                .pParameters = parameters,
                                                .NumStaticSamplers = 1,
                                                .pStaticSamplers = &smooth,
                                                .Flags = D3D12_ROOT_SIGNATURE_FLAG_NONE};
  ComPtr<ID3DBlob> serialized;
  ComPtr<ID3DBlob> errors;
  RequireSuccess(D3D12SerializeRootSignature(&signatureDesc, D3D_ROOT_SIGNATURE_VERSION_1_0, &serialized, &errors),
                 "The halo pipeline's root signature could not be serialized.");

  ComPtr<ID3D12RootSignature> rootSignature;
  RequireSuccess(_device->CreateRootSignature(0, serialized->GetBufferPointer(), serialized->GetBufferSize(), IID_PPV_ARGS(&rootSignature)),
                 "The halo pipeline's root signature could not be created.");
  return rootSignature;
}

[[nodiscard]] ComPtr<ID3D12PipelineState> CreatePipelineState(ID3D12Device* _device, ID3D12RootSignature* _rootSignature,
                                                              std::span<const BYTE> _pixelShader,
                                                              const D3D12_RENDER_TARGET_BLEND_DESC& _blend, DXGI_FORMAT _target,
                                                              DXGI_FORMAT _depth)
{
  // Every state is spelled out. Several of these enumerations have no zero value, so a field left to
  // default would hold a value that names nothing.
  const D3D12_GRAPHICS_PIPELINE_STATE_DESC pipelineDesc{
    .pRootSignature = _rootSignature,
    .VS = {.pShaderBytecode = g_HaloVS, .BytecodeLength = sizeof(g_HaloVS)},
    .PS = {.pShaderBytecode = _pixelShader.data(), .BytecodeLength = _pixelShader.size()},
    .BlendState = {.AlphaToCoverageEnable = FALSE,
                   .IndependentBlendEnable = FALSE,
                   .RenderTarget = {_blend, _blend, _blend, _blend, _blend, _blend, _blend, _blend}},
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
    .DepthStencilState = {.DepthEnable = FALSE,
                          .DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO,
                          .DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS,
                          .StencilEnable = FALSE,
                          .StencilReadMask = D3D12_DEFAULT_STENCIL_READ_MASK,
                          .StencilWriteMask = D3D12_DEFAULT_STENCIL_WRITE_MASK,
                          .FrontFace = NO_STENCIL,
                          .BackFace = NO_STENCIL},
    .InputLayout = {.pInputElementDescs = nullptr, .NumElements = 0},
    .IBStripCutValue = D3D12_INDEX_BUFFER_STRIP_CUT_VALUE_DISABLED,
    .PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE,
    .NumRenderTargets = 1,
    .RTVFormats = {_target},
    .DSVFormat = _depth,
    .SampleDesc = {.Count = 1, .Quality = 0},
  };

  ComPtr<ID3D12PipelineState> pipelineState;
  RequireSuccess(_device->CreateGraphicsPipelineState(&pipelineDesc, IID_PPV_ARGS(&pipelineState)),
                 "The state of a halo pipeline could not be created.");
  return pipelineState;
}

} // namespace

HaloPipeline::HaloPipeline(GraphicsDevice& _graphics)
  : m_rootSignature(CreateRootSignature(_graphics.Device())),
    m_shrinkState(
      CreatePipelineState(_graphics.Device(), m_rootSignature.Get(), g_HaloShrinkPS, OPAQUE_TARGET, HALO_FORMAT, DXGI_FORMAT_UNKNOWN)),
    m_spreadState(
      CreatePipelineState(_graphics.Device(), m_rootSignature.Get(), g_HaloSpreadPS, ADDED_TARGET, HALO_FORMAT, DXGI_FORMAT_UNKNOWN)),
    m_composeState(CreatePipelineState(_graphics.Device(), m_rootSignature.Get(), g_HaloComposePS, OPAQUE_TARGET,
                                       GraphicsDevice::RENDER_TARGET_FORMAT, GraphicsDevice::DEPTH_FORMAT))
{
  ID3D12Device* const device = _graphics.Device();
  const D3D12_DESCRIPTOR_HEAP_DESC targetHeapDesc{
    .Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV, .NumDescriptors = MOST_STEPS, .Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE, .NodeMask = 0};
  RequireSuccess(device->CreateDescriptorHeap(&targetHeapDesc, IID_PPV_ARGS(&m_targetHeap)),
                 "The halo's render target descriptor heap could not be created.");
  const D3D12_DESCRIPTOR_HEAP_DESC readHeapDesc{.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,
                                                .NumDescriptors = MOST_STEPS + 1,
                                                .Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE,
                                                .NodeMask = 0};
  RequireSuccess(device->CreateDescriptorHeap(&readHeapDesc, IID_PPV_ARGS(&m_readHeap)),
                 "The halo's descriptor heap could not be created.");
  m_targetViewBytes = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
  m_readViewBytes = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
  Resize(_graphics);
}

void HaloPipeline::Resize(const GraphicsDevice& _graphics)
{
  if (_graphics.WidthPixels() == m_widthPixels && _graphics.HeightPixels() == m_heightPixels)
  {
    return;
  }
  // The device has waited for the GPU to change its own targets, so nothing is drawing with the old halo.
  m_widthPixels = _graphics.WidthPixels();
  m_heightPixels = _graphics.HeightPixels();
  const std::uint32_t width = std::max(m_widthPixels / 2, 1U);
  const std::uint32_t height = std::max(m_heightPixels / 2, 1U);
  m_stepCount = 1;
  while (m_stepCount < MOST_STEPS && (std::max(width, height) >> m_stepCount) > 0)
  {
    ++m_stepCount;
  }

  ID3D12Device* const device = _graphics.Device();
  const D3D12_HEAP_PROPERTIES heap{.Type = D3D12_HEAP_TYPE_DEFAULT,
                                   .CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_UNKNOWN,
                                   .MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN,
                                   .CreationNodeMask = 1,
                                   .VisibleNodeMask = 1};
  const D3D12_RESOURCE_DESC haloDesc{.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D,
                                     .Alignment = 0,
                                     .Width = width,
                                     .Height = height,
                                     .DepthOrArraySize = 1,
                                     .MipLevels = static_cast<UINT16>(m_stepCount),
                                     .Format = HALO_FORMAT,
                                     .SampleDesc = {.Count = 1, .Quality = 0},
                                     .Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN,
                                     .Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET};
  RequireSuccess(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &haloDesc, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
                                                 nullptr, IID_PPV_ARGS(m_halo.ReleaseAndGetAddressOf())),
                 "The halo could not be created.");

  D3D12_SHADER_RESOURCE_VIEW_DESC readViewDesc{};
  readViewDesc.Format = GraphicsDevice::RENDER_TARGET_FORMAT;
  readViewDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
  readViewDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
  readViewDesc.Texture2D.MipLevels = 1;
  D3D12_CPU_DESCRIPTOR_HANDLE readView = m_readHeap->GetCPUDescriptorHandleForHeapStart();
  device->CreateShaderResourceView(_graphics.Picture(), &readViewDesc, readView);
  readViewDesc.Format = HALO_FORMAT;
  D3D12_RENDER_TARGET_VIEW_DESC targetViewDesc{};
  targetViewDesc.Format = HALO_FORMAT;
  targetViewDesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
  for (std::uint32_t step = 0; step < m_stepCount; ++step)
  {
    readView.ptr += m_readViewBytes;
    readViewDesc.Texture2D.MostDetailedMip = step;
    device->CreateShaderResourceView(m_halo.Get(), &readViewDesc, readView);
    targetViewDesc.Texture2D.MipSlice = step;
    device->CreateRenderTargetView(m_halo.Get(), &targetViewDesc, TargetView(step));
  }
}

void HaloPipeline::Build(ID3D12GraphicsCommandList* _commandList)
{
  ID3D12DescriptorHeap* const heaps[] = {m_readHeap.Get()};
  _commandList->SetDescriptorHeaps(1, heaps);
  _commandList->SetGraphicsRootSignature(m_rootSignature.Get());
  _commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  // Every table a signature names is set, whether the shader that is bound reads it or not.
  Read(_commandList, HALO_PARAMETER, 0);

  // Down: each step from the one before it, the first from the picture.
  _commandList->SetPipelineState(m_shrinkState.Get());
  for (std::uint32_t step = 0; step < m_stepCount; ++step)
  {
    const std::uint32_t sourceWidth = std::max(m_widthPixels >> step, 1U);
    const std::uint32_t sourceHeight = std::max(m_heightPixels >> step, 1U);
    const HaloConstants constants{.sourceTexelWidth = 1.0f / static_cast<float>(sourceWidth),
                                  .sourceTexelHeight = 1.0f / static_cast<float>(sourceHeight),
                                  .sourceIsPicture = step == 0 ? 1U : 0U};
    _commandList->SetGraphicsRoot32BitConstants(VALUES_PARAMETER, HALO_VALUES, &constants, 0);
    Step(_commandList, step, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
    Cover(_commandList, step);
    // All of it is drawn over, so what an earlier frame left in it need not be read back.
    const D3D12_DISCARD_REGION whole{.NumRects = 0, .pRects = nullptr, .FirstSubresource = step, .NumSubresources = 1};
    _commandList->DiscardResource(m_halo.Get(), &whole);
    Read(_commandList, SOURCE_PARAMETER, step);
    _commandList->DrawInstanced(3, 1, 0, 0);
    Step(_commandList, step, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
  }

  // And up again: the wider light added to the narrower, until the first step holds all of them.
  _commandList->SetPipelineState(m_spreadState.Get());
  for (std::uint32_t step = m_stepCount - 1; step > 0; --step)
  {
    Step(_commandList, step - 1, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
    Cover(_commandList, step - 1);
    Read(_commandList, SOURCE_PARAMETER, step + 1);
    _commandList->DrawInstanced(3, 1, 0, 0);
    Step(_commandList, step - 1, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
  }
}

void HaloPipeline::Compose(ID3D12GraphicsCommandList* _commandList) const
{
  ID3D12DescriptorHeap* const heaps[] = {m_readHeap.Get()};
  _commandList->SetDescriptorHeaps(1, heaps);
  _commandList->SetPipelineState(m_composeState.Get());
  _commandList->SetGraphicsRootSignature(m_rootSignature.Get());
  _commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  Read(_commandList, SOURCE_PARAMETER, 0);
  Read(_commandList, HALO_PARAMETER, 1);
  _commandList->DrawInstanced(3, 1, 0, 0);
}

D3D12_CPU_DESCRIPTOR_HANDLE HaloPipeline::TargetView(std::uint32_t _step) const noexcept
{
  D3D12_CPU_DESCRIPTOR_HANDLE view = m_targetHeap->GetCPUDescriptorHandleForHeapStart();
  view.ptr += static_cast<SIZE_T>(_step) * m_targetViewBytes;
  return view;
}

void HaloPipeline::Read(ID3D12GraphicsCommandList* _commandList, UINT _parameter, std::uint32_t _view) const
{
  D3D12_GPU_DESCRIPTOR_HANDLE view = m_readHeap->GetGPUDescriptorHandleForHeapStart();
  view.ptr += static_cast<UINT64>(_view) * m_readViewBytes;
  _commandList->SetGraphicsRootDescriptorTable(_parameter, view);
}

void HaloPipeline::Step(ID3D12GraphicsCommandList* _commandList, std::uint32_t _step, D3D12_RESOURCE_STATES _before,
                        D3D12_RESOURCE_STATES _after) const
{
  D3D12_RESOURCE_BARRIER barrier{};
  barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
  barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
  barrier.Transition.pResource = m_halo.Get();
  barrier.Transition.Subresource = _step;
  barrier.Transition.StateBefore = _before;
  barrier.Transition.StateAfter = _after;
  _commandList->ResourceBarrier(1, &barrier);
}

void HaloPipeline::Cover(ID3D12GraphicsCommandList* _commandList, std::uint32_t _step) const
{
  const std::uint32_t width = std::max(std::max(m_widthPixels / 2, 1U) >> _step, 1U);
  const std::uint32_t height = std::max(std::max(m_heightPixels / 2, 1U) >> _step, 1U);
  const D3D12_CPU_DESCRIPTOR_HANDLE target = TargetView(_step);
  _commandList->OMSetRenderTargets(1, &target, FALSE, nullptr);
  const D3D12_VIEWPORT viewport{.TopLeftX = 0.0f,
                                .TopLeftY = 0.0f,
                                .Width = static_cast<float>(width),
                                .Height = static_cast<float>(height),
                                .MinDepth = 0.0f,
                                .MaxDepth = 1.0f};
  const D3D12_RECT scissor{0, 0, static_cast<LONG>(width), static_cast<LONG>(height)};
  _commandList->RSSetViewports(1, &viewport);
  _commandList->RSSetScissorRects(1, &scissor);
}

} // namespace Neuron
