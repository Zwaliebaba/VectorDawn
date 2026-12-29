#include "pch.h"

#include "SeaPipeline.h"

#include "GraphicsFault.h"

#include "CompiledShader/SeaPS.h"
#include "CompiledShader/SeaVS.h"

#include <cmath>
#include <cstddef>
#include <iterator>

using Microsoft::WRL::ComPtr;

namespace Neuron
{

namespace
{

// What the shaders declare as `cbuffer Sea`, field for field.
struct SeaConstants
{
  float seconds;
  float seaMeters;
  float cellMeters;
  std::uint32_t ringCells;
  float depthFirstX;
  float depthFirstZ;
  float depthPerMeter;
  std::uint32_t depthSide;
};

// The cells nearest to the camera, how many a ring is wide, and how many rings there are: the last one reaches 11 km, which
// is past the end of sight.
constexpr float CELL_METERS = 1.8f;
constexpr std::uint32_t RING_CELLS = 96;
constexpr std::uint32_t RINGS = 8;

constexpr UINT FRAME_PARAMETER = 0;
constexpr UINT SEA_PARAMETER = 1;
constexpr UINT SHADOW_MAPS_PARAMETER = 2;
constexpr UINT DEPTHS_PARAMETER = 3;
constexpr UINT SEA_VALUES = 8;
static_assert(sizeof(SeaConstants) == SEA_VALUES * sizeof(float));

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
  // The flat pipeline's frame constants and shadow maps in the registers it has them, and of the sea's own its constants in
  // the command list and its depths as a buffer.
  D3D12_ROOT_PARAMETER parameters[4] = {};
  parameters[FRAME_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
  parameters[FRAME_PARAMETER].Descriptor.ShaderRegister = 0;
  parameters[FRAME_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
  parameters[SEA_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
  parameters[SEA_PARAMETER].Constants.ShaderRegister = 1;
  parameters[SEA_PARAMETER].Constants.Num32BitValues = SEA_VALUES;
  parameters[SEA_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
  parameters[SHADOW_MAPS_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
  parameters[SHADOW_MAPS_PARAMETER].DescriptorTable.NumDescriptorRanges = 1;
  parameters[SHADOW_MAPS_PARAMETER].DescriptorTable.pDescriptorRanges = &ShadowMaps::MAPS_RANGE;
  parameters[SHADOW_MAPS_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
  parameters[DEPTHS_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
  parameters[DEPTHS_PARAMETER].Descriptor.ShaderRegister = 2;
  parameters[DEPTHS_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

  const D3D12_ROOT_SIGNATURE_DESC signatureDesc{.NumParameters = static_cast<UINT>(std::size(parameters)),
                                                .pParameters = parameters,
                                                .NumStaticSamplers = 1,
                                                .pStaticSamplers = &ShadowMaps::SAMPLER,
                                                .Flags = D3D12_ROOT_SIGNATURE_FLAG_NONE};
  ComPtr<ID3DBlob> serialized;
  ComPtr<ID3DBlob> errors;
  RequireSuccess(D3D12SerializeRootSignature(&signatureDesc, D3D_ROOT_SIGNATURE_VERSION_1_0, &serialized, &errors),
                 "The sea pipeline's root signature could not be serialized.");

  ComPtr<ID3D12RootSignature> rootSignature;
  RequireSuccess(_device->CreateRootSignature(0, serialized->GetBufferPointer(), serialized->GetBufferSize(), IID_PPV_ARGS(&rootSignature)),
                 "The sea pipeline's root signature could not be created.");
  return rootSignature;
}

[[nodiscard]] ComPtr<ID3D12PipelineState> CreatePipelineState(ID3D12Device* _device, ID3D12RootSignature* _rootSignature)
{
  // Every state is spelled out. Several of these enumerations have no zero value, so a field left to
  // default would hold a value that names nothing.
  const D3D12_GRAPHICS_PIPELINE_STATE_DESC pipelineDesc{
    .pRootSignature = _rootSignature,
    .VS = {.pShaderBytecode = g_SeaVS, .BytecodeLength = sizeof(g_SeaVS)},
    .PS = {.pShaderBytecode = g_SeaPS, .BytecodeLength = sizeof(g_SeaPS)},
    .BlendState = {.AlphaToCoverageEnable = FALSE,
                   .IndependentBlendEnable = FALSE,
                   .RenderTarget = {CLEAR_TARGET, CLEAR_TARGET, CLEAR_TARGET, CLEAR_TARGET, CLEAR_TARGET, CLEAR_TARGET, CLEAR_TARGET,
                                    CLEAR_TARGET}},
    .SampleMask = 0xFFFFFFFFU, // every sample
    .RasterizerState = {.FillMode = D3D12_FILL_MODE_SOLID,
                        .CullMode = D3D12_CULL_MODE_NONE, // nobody is under it, and a crest may lean over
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
                 "The sea pipeline's state could not be created.");
  return pipelineState;
}

} // namespace

SeaPipeline::SeaPipeline(GraphicsDevice& _graphics, const SeaDepthField& _depths, float _seaMeters)
  : m_field(_depths),
    m_seaMeters(_seaMeters)
{
  m_field.depthMeters = {};
  if (_depths.side < 2 || _depths.depthMeters.size() != std::size_t{_depths.side} * _depths.side)
  {
    return;
  }
  m_rootSignature = CreateRootSignature(_graphics.Device());
  m_pipelineState = CreatePipelineState(_graphics.Device(), m_rootSignature.Get());
  m_depths = _graphics.CreateStaticBuffer(std::as_bytes(_depths.depthMeters));
}

std::uint32_t SeaPipeline::TriangleCount() const noexcept
{
  // Every ring but the innermost has a hole of half its width, where the ring inside it lies.
  constexpr std::uint32_t RING_TRIANGLES = RING_CELLS * RING_CELLS * 2;
  return m_depths == nullptr ? 0U : RING_TRIANGLES + (RINGS - 1) * (RING_TRIANGLES / 4 * 3);
}

void SeaPipeline::Draw(ID3D12GraphicsCommandList* _commandList, D3D12_GPU_VIRTUAL_ADDRESS _frameConstants, const ShadowMaps& _shadows,
                       double _seconds) const
{
  if (m_depths == nullptr)
  {
    return;
  }
  const SeaConstants constants{.seconds = static_cast<float>(std::fmod(_seconds, CLOCK_SECONDS)),
                               .seaMeters = m_seaMeters,
                               .cellMeters = CELL_METERS,
                               .ringCells = RING_CELLS,
                               .depthFirstX = m_field.firstXMeters,
                               .depthFirstZ = m_field.firstZMeters,
                               .depthPerMeter = 1.0f / m_field.stepMeters,
                               .depthSide = m_field.side};
  _commandList->SetPipelineState(m_pipelineState.Get());
  _commandList->SetGraphicsRootSignature(m_rootSignature.Get());
  _commandList->SetGraphicsRootConstantBufferView(FRAME_PARAMETER, _frameConstants);
  _commandList->SetGraphicsRoot32BitConstants(SEA_PARAMETER, SEA_VALUES, &constants, 0);
  _shadows.Bind(_commandList, SHADOW_MAPS_PARAMETER);
  _commandList->SetGraphicsRootShaderResourceView(DEPTHS_PARAMETER, m_depths->GetGPUVirtualAddress());
  _commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  _commandList->DrawInstanced(RING_CELLS * RING_CELLS * 6, RINGS, 0, 0);
}

} // namespace Neuron
