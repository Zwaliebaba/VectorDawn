#include "pch.h"

#include "RiverPipeline.h"

#include "GraphicsFault.h"

#include "CompiledShader/RiverPS.h"
#include "CompiledShader/RiverVS.h"

#include <algorithm>
#include <cmath>
#include <iterator>

using Microsoft::WRL::ComPtr;

namespace Neuron
{

namespace
{

// What the shaders declare as `cbuffer River`, field for field.
struct RiverConstants
{
  float seconds;
  std::uint32_t fallCount;
  float cliffTopMeters;
  float unused;
};

constexpr UINT FRAME_PARAMETER = 0;
constexpr UINT RIVER_PARAMETER = 1;
constexpr UINT SHADOW_MAPS_PARAMETER = 2;
constexpr UINT CORNERS_PARAMETER = 3;
constexpr UINT TRIANGLES_PARAMETER = 4;
constexpr UINT FALLS_PARAMETER = 5;
constexpr UINT RIVER_VALUES = 4;
static_assert(sizeof(RiverConstants) == RIVER_VALUES * sizeof(float));

// The rock behind the falls stands this much over the highest lip.
constexpr float ROCK_OVER_LIP_METERS = 1.5f;

// The clock starts over after this long, while a float still counts it finely. The water jumps once when it does.
constexpr double CLOCK_SECONDS = 4096.0;

// What lies behind the water comes through it by as much of each color as the pixel stage's second output says (ADR-110), and
// a light's own glow (ADR-049) by the mean of them.
constexpr D3D12_RENDER_TARGET_BLEND_DESC CLEAR_TARGET{.BlendEnable = TRUE,
                                                      .LogicOpEnable = FALSE,
                                                      .SrcBlend = D3D12_BLEND_ONE,
                                                      .DestBlend = D3D12_BLEND_SRC1_COLOR,
                                                      .BlendOp = D3D12_BLEND_OP_ADD,
                                                      .SrcBlendAlpha = D3D12_BLEND_ZERO,
                                                      .DestBlendAlpha = D3D12_BLEND_SRC1_ALPHA,
                                                      .BlendOpAlpha = D3D12_BLEND_OP_ADD,
                                                      .LogicOp = D3D12_LOGIC_OP_NOOP,
                                                      .RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL};

constexpr D3D12_DEPTH_STENCILOP_DESC NO_STENCIL{.StencilFailOp = D3D12_STENCIL_OP_KEEP,
                                                .StencilDepthFailOp = D3D12_STENCIL_OP_KEEP,
                                                .StencilPassOp = D3D12_STENCIL_OP_KEEP,
                                                .StencilFunc = D3D12_COMPARISON_FUNC_ALWAYS};

[[nodiscard]] ComPtr<ID3D12RootSignature> CreateRootSignature(ID3D12Device* _device)
{
  // The flat pipeline's frame constants and shadow maps in the registers it has them, and of the river's own its time in
  // the command list, and its corners, its triangles and the falls behind it as buffers.
  D3D12_ROOT_PARAMETER parameters[6] = {};
  parameters[FRAME_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
  parameters[FRAME_PARAMETER].Descriptor.ShaderRegister = 0;
  parameters[FRAME_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
  parameters[RIVER_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
  parameters[RIVER_PARAMETER].Constants.ShaderRegister = 1;
  parameters[RIVER_PARAMETER].Constants.Num32BitValues = RIVER_VALUES;
  parameters[RIVER_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
  parameters[SHADOW_MAPS_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
  parameters[SHADOW_MAPS_PARAMETER].DescriptorTable.NumDescriptorRanges = 1;
  parameters[SHADOW_MAPS_PARAMETER].DescriptorTable.pDescriptorRanges = &ShadowMaps::MAPS_RANGE;
  parameters[SHADOW_MAPS_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
  parameters[CORNERS_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
  parameters[CORNERS_PARAMETER].Descriptor.ShaderRegister = 2;
  parameters[CORNERS_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
  parameters[TRIANGLES_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
  parameters[TRIANGLES_PARAMETER].Descriptor.ShaderRegister = 3;
  parameters[TRIANGLES_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
  parameters[FALLS_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
  parameters[FALLS_PARAMETER].Descriptor.ShaderRegister = 4;
  parameters[FALLS_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

  const D3D12_ROOT_SIGNATURE_DESC signatureDesc{.NumParameters = static_cast<UINT>(std::size(parameters)),
                                                .pParameters = parameters,
                                                .NumStaticSamplers = 1,
                                                .pStaticSamplers = &ShadowMaps::SAMPLER,
                                                .Flags = D3D12_ROOT_SIGNATURE_FLAG_NONE};
  ComPtr<ID3DBlob> serialized;
  ComPtr<ID3DBlob> errors;
  RequireSuccess(D3D12SerializeRootSignature(&signatureDesc, D3D_ROOT_SIGNATURE_VERSION_1_0, &serialized, &errors),
                 "The river pipeline's root signature could not be serialized.");

  ComPtr<ID3D12RootSignature> rootSignature;
  RequireSuccess(_device->CreateRootSignature(0, serialized->GetBufferPointer(), serialized->GetBufferSize(), IID_PPV_ARGS(&rootSignature)),
                 "The river pipeline's root signature could not be created.");
  return rootSignature;
}

[[nodiscard]] ComPtr<ID3D12PipelineState> CreatePipelineState(ID3D12Device* _device, ID3D12RootSignature* _rootSignature)
{
  // Every state is spelled out. Several of these enumerations have no zero value, so a field left to
  // default would hold a value that names nothing.
  const D3D12_GRAPHICS_PIPELINE_STATE_DESC pipelineDesc{
    .pRootSignature = _rootSignature,
    .VS = {.pShaderBytecode = g_RiverVS, .BytecodeLength = sizeof(g_RiverVS)},
    .PS = {.pShaderBytecode = g_RiverPS, .BytecodeLength = sizeof(g_RiverPS)},
    .BlendState = {.AlphaToCoverageEnable = FALSE,
                   .IndependentBlendEnable = FALSE,
                   .RenderTarget = {CLEAR_TARGET, CLEAR_TARGET, CLEAR_TARGET, CLEAR_TARGET, CLEAR_TARGET, CLEAR_TARGET, CLEAR_TARGET,
                                    CLEAR_TARGET}},
    .SampleMask = 0xFFFFFFFFU, // every sample
    .RasterizerState = {.FillMode = D3D12_FILL_MODE_SOLID,
                        .CullMode = D3D12_CULL_MODE_NONE, // whoever wades sees no underside, and a wave may lean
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
                          .DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL,
                          .DepthFunc = D3D12_COMPARISON_FUNC_GREATER, // reversed depth: nearer is more
                          .StencilEnable = FALSE,
                          .StencilReadMask = D3D12_DEFAULT_STENCIL_READ_MASK,
                          .StencilWriteMask = D3D12_DEFAULT_STENCIL_WRITE_MASK,
                          .FrontFace = NO_STENCIL,
                          .BackFace = NO_STENCIL},
    .InputLayout = {.pInputElementDescs = nullptr, .NumElements = 0},
    .IBStripCutValue = D3D12_INDEX_BUFFER_STRIP_CUT_VALUE_DISABLED,
    .PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE,
    .NumRenderTargets = 1,
    .RTVFormats = {GraphicsDevice::RENDER_TARGET_FORMAT},
    .DSVFormat = GraphicsDevice::DEPTH_FORMAT,
    .SampleDesc = GraphicsDevice::PICTURE_SAMPLING,
  };

  ComPtr<ID3D12PipelineState> pipelineState;
  RequireSuccess(_device->CreateGraphicsPipelineState(&pipelineDesc, IID_PPV_ARGS(&pipelineState)),
                 "The river pipeline's state could not be created.");
  return pipelineState;
}

} // namespace

RiverPipeline::RiverPipeline(GraphicsDevice& _graphics, std::span<const RiverCorner> _corners, std::span<const std::uint32_t> _triangles,
                             std::span<const Cascade> _falls)
{
  if (_corners.empty() || _triangles.size() < 3)
  {
    return;
  }
  m_rootSignature = CreateRootSignature(_graphics.Device());
  m_pipelineState = CreatePipelineState(_graphics.Device(), m_rootSignature.Get());
  m_corners = _graphics.CreateStaticBuffer(std::as_bytes(_corners));
  m_triangles = _graphics.CreateStaticBuffer(std::as_bytes(_triangles));
  // Without any falls there is one that nobody reads: a buffer has to have something in it.
  const Cascade none;
  const std::span<const Cascade> falls =
    _falls.empty() ? std::span<const Cascade>(&none, 1) : _falls.first(std::min(_falls.size(), MOST_FALLS));
  m_falls = _graphics.CreateStaticBuffer(std::as_bytes(falls));
  m_triangleCount = static_cast<std::uint32_t>(_triangles.size() / 3);
  m_fallCount = _falls.empty() ? 0U : static_cast<std::uint32_t>(falls.size());
  m_cliffTopMeters = falls.front().lipMeters.y;
  for (const Cascade& fall : falls)
  {
    m_cliffTopMeters = std::max(m_cliffTopMeters, fall.lipMeters.y);
  }
  m_cliffTopMeters += ROCK_OVER_LIP_METERS;
}

void RiverPipeline::Draw(ID3D12GraphicsCommandList* _commandList, D3D12_GPU_VIRTUAL_ADDRESS _frameConstants, const ShadowMaps& _shadows,
                         double _seconds) const
{
  if (m_triangleCount == 0)
  {
    return;
  }
  const RiverConstants constants{.seconds = static_cast<float>(std::fmod(_seconds, CLOCK_SECONDS)),
                                 .fallCount = m_fallCount,
                                 .cliffTopMeters = m_cliffTopMeters,
                                 .unused = 0.0f};
  _commandList->SetPipelineState(m_pipelineState.Get());
  _commandList->SetGraphicsRootSignature(m_rootSignature.Get());
  _commandList->SetGraphicsRootConstantBufferView(FRAME_PARAMETER, _frameConstants);
  _commandList->SetGraphicsRoot32BitConstants(RIVER_PARAMETER, RIVER_VALUES, &constants, 0);
  _shadows.Bind(_commandList, SHADOW_MAPS_PARAMETER);
  _commandList->SetGraphicsRootShaderResourceView(CORNERS_PARAMETER, m_corners->GetGPUVirtualAddress());
  _commandList->SetGraphicsRootShaderResourceView(TRIANGLES_PARAMETER, m_triangles->GetGPUVirtualAddress());
  _commandList->SetGraphicsRootShaderResourceView(FALLS_PARAMETER, m_falls->GetGPUVirtualAddress());
  _commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  _commandList->DrawInstanced(m_triangleCount * 3, 1, 0, 0);
}

} // namespace Neuron
