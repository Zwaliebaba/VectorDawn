#include "pch.h"

#include "CascadePipeline.h"

#include "GraphicsFault.h"

#include "CompiledShader/CascadePS.h"
#include "CompiledShader/CascadeVS.h"
#include "CompiledShader/MistPS.h"
#include "CompiledShader/MistVS.h"

#include <cmath>

using Microsoft::WRL::ComPtr;

namespace Neuron
{

namespace
{

// What the shaders declare as `cbuffer Cascade`, field for field.
struct CascadeConstants
{
  Cascade cascade;
  float seconds;
  std::uint32_t columns;
  std::uint32_t part;
};

constexpr UINT FRAME_PARAMETER = 0;
constexpr UINT CASCADE_PARAMETER = 1;
constexpr UINT CASCADE_VALUES = 16;
static_assert(sizeof(CascadeConstants) == CASCADE_VALUES * sizeof(float));

// What a draw is of, as CascadeVS.hlsl numbers it.
constexpr std::uint32_t PART_SHEETS = 0;
constexpr std::uint32_t PART_LUMPS = 1;
constexpr std::uint32_t PART_DROPS = 2;
constexpr std::uint32_t PART_FLAKES = 3;
constexpr UINT CORNERS = 3;

// The clock starts over after this long, while a float still counts it finely. The water jumps once when it does.
constexpr double CLOCK_SECONDS = 4096.0;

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

// The mist lies over what is behind it, and covers as much of a light's own glow (ADR-049). Its color is multiplied
// by its cover already, because the rainbow in it adds light without covering anything.
constexpr D3D12_RENDER_TARGET_BLEND_DESC MIST_TARGET{.BlendEnable = TRUE,
                                                     .LogicOpEnable = FALSE,
                                                     .SrcBlend = D3D12_BLEND_ONE,
                                                     .DestBlend = D3D12_BLEND_INV_SRC_ALPHA,
                                                     .BlendOp = D3D12_BLEND_OP_ADD,
                                                     .SrcBlendAlpha = D3D12_BLEND_ZERO,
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
  // The frame's constants as a buffer, and the fall's in the command list: there are only a few falls.
  D3D12_ROOT_PARAMETER parameters[2] = {};
  parameters[FRAME_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
  parameters[FRAME_PARAMETER].Descriptor.ShaderRegister = 0;
  parameters[FRAME_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
  parameters[CASCADE_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
  parameters[CASCADE_PARAMETER].Constants.ShaderRegister = 1;
  parameters[CASCADE_PARAMETER].Constants.Num32BitValues = CASCADE_VALUES;
  parameters[CASCADE_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

  const D3D12_ROOT_SIGNATURE_DESC signatureDesc{.NumParameters = 2,
                                                .pParameters = parameters,
                                                .NumStaticSamplers = 0,
                                                .pStaticSamplers = nullptr,
                                                .Flags = D3D12_ROOT_SIGNATURE_FLAG_NONE};
  ComPtr<ID3DBlob> serialized;
  ComPtr<ID3DBlob> errors;
  RequireSuccess(D3D12SerializeRootSignature(&signatureDesc, D3D_ROOT_SIGNATURE_VERSION_1_0, &serialized, &errors),
                 "The cascade pipeline's root signature could not be serialized.");

  ComPtr<ID3D12RootSignature> rootSignature;
  RequireSuccess(_device->CreateRootSignature(0, serialized->GetBufferPointer(), serialized->GetBufferSize(), IID_PPV_ARGS(&rootSignature)),
                 "The cascade pipeline's root signature could not be created.");
  return rootSignature;
}

[[nodiscard]] ComPtr<ID3D12PipelineState> CreatePipelineState(ID3D12Device* _device, ID3D12RootSignature* _rootSignature,
                                                              const D3D12_SHADER_BYTECODE& _vertexStage,
                                                              const D3D12_SHADER_BYTECODE& _pixelStage,
                                                              const D3D12_RENDER_TARGET_BLEND_DESC& _target,
                                                              D3D12_DEPTH_WRITE_MASK _depthWrites)
{
  // Every state is spelled out. Several of these enumerations have no zero value, so a field left to
  // default would hold a value that names nothing.
  const D3D12_GRAPHICS_PIPELINE_STATE_DESC pipelineDesc{
    .pRootSignature = _rootSignature,
    .VS = _vertexStage,
    .PS = _pixelStage,
    .BlendState = {.AlphaToCoverageEnable = FALSE,
                   .IndependentBlendEnable = FALSE,
                   .RenderTarget = {_target, _target, _target, _target, _target, _target, _target, _target}},
    .SampleMask = 0xFFFFFFFFU, // every sample
    .RasterizerState = {.FillMode = D3D12_FILL_MODE_SOLID,
                        .CullMode = D3D12_CULL_MODE_NONE, // a sheet of water has no back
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
                          .DepthWriteMask = _depthWrites,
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
                 "The cascade pipeline's state could not be created.");
  return pipelineState;
}

} // namespace

CascadePipeline::CascadePipeline(GraphicsDevice& _graphics)
  : m_rootSignature(CreateRootSignature(_graphics.Device())),
    m_waterState(CreatePipelineState(
      _graphics.Device(), m_rootSignature.Get(), {.pShaderBytecode = g_CascadeVS, .BytecodeLength = sizeof(g_CascadeVS)},
      {.pShaderBytecode = g_CascadePS, .BytecodeLength = sizeof(g_CascadePS)}, OPAQUE_TARGET, D3D12_DEPTH_WRITE_MASK_ALL)),
    m_mistState(
      CreatePipelineState(_graphics.Device(), m_rootSignature.Get(), {.pShaderBytecode = g_MistVS, .BytecodeLength = sizeof(g_MistVS)},
                          {.pShaderBytecode = g_MistPS, .BytecodeLength = sizeof(g_MistPS)}, MIST_TARGET, D3D12_DEPTH_WRITE_MASK_ZERO))
{
}

void CascadePipeline::DrawWater(ID3D12GraphicsCommandList* _commandList, D3D12_GPU_VIRTUAL_ADDRESS _frameConstants,
                                std::span<const Cascade> _cascades, double _seconds) const
{
  if (_cascades.empty())
  {
    return;
  }
  Begin(_commandList, m_waterState.Get(), _frameConstants);
  const auto seconds = static_cast<float>(std::fmod(_seconds, CLOCK_SECONDS));
  for (const Cascade& cascade : _cascades)
  {
    const CascadePieces pieces = PiecesOf(cascade);
    const auto draw = [&](std::uint32_t _part, std::uint32_t _triangles, std::uint32_t _instances)
    {
      if (_triangles == 0 || _instances == 0)
      {
        return;
      }
      const CascadeConstants constants{.cascade = cascade, .seconds = seconds, .columns = pieces.columns, .part = _part};
      _commandList->SetGraphicsRoot32BitConstants(CASCADE_PARAMETER, CASCADE_VALUES, &constants, 0);
      _commandList->DrawInstanced(_triangles * CORNERS, _instances, 0, 0);
    };
    draw(PART_SHEETS, pieces.columns * pieces.rows * 2, CASCADE_SHEETS);
    draw(PART_LUMPS, CASCADE_LUMP_TRIANGLES, pieces.lumps);
    draw(PART_DROPS, CASCADE_DROP_TRIANGLES, pieces.drops);
    draw(PART_FLAKES, CASCADE_FLAKE_TRIANGLES, pieces.flakes);
  }
}

void CascadePipeline::DrawMist(ID3D12GraphicsCommandList* _commandList, D3D12_GPU_VIRTUAL_ADDRESS _frameConstants,
                               std::span<const Cascade> _cascades, double _seconds) const
{
  if (_cascades.empty())
  {
    return;
  }
  Begin(_commandList, m_mistState.Get(), _frameConstants);
  const auto seconds = static_cast<float>(std::fmod(_seconds, CLOCK_SECONDS));
  for (const Cascade& cascade : _cascades)
  {
    const CascadePieces pieces = PiecesOf(cascade);
    if (pieces.veils == 0)
    {
      continue;
    }
    const CascadeConstants constants{.cascade = cascade, .seconds = seconds, .columns = pieces.columns, .part = 0};
    _commandList->SetGraphicsRoot32BitConstants(CASCADE_PARAMETER, CASCADE_VALUES, &constants, 0);
    _commandList->DrawInstanced(CASCADE_VEIL_TRIANGLES * CORNERS, pieces.veils, 0, 0);
  }
}

void CascadePipeline::Begin(ID3D12GraphicsCommandList* _commandList, ID3D12PipelineState* _state,
                            D3D12_GPU_VIRTUAL_ADDRESS _frameConstants) const
{
  _commandList->SetPipelineState(_state);
  _commandList->SetGraphicsRootSignature(m_rootSignature.Get());
  _commandList->SetGraphicsRootConstantBufferView(FRAME_PARAMETER, _frameConstants);
  _commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
}

} // namespace Neuron
