#include "pch.h"

#include "SkyPipeline.h"

#include "GraphicsFault.h"

#include "CompiledShader/SkyPS.h"
#include "CompiledShader/SkyVS.h"

using namespace DirectX;

using Microsoft::WRL::ComPtr;

namespace Neuron
{

namespace
{

// What the shaders declare as `cbuffer Sky`, field for field. A float3 and the float after it share a register.
struct SkyConstants
{
  XMFLOAT3 forward;
  float unused0;
  XMFLOAT3 right;
  float unused1;
  XMFLOAT3 up;
  float unused2;
  XMFLOAT3 towardSun;
  float unused3;
  XMFLOAT3 horizonColor;
  float unused4;
  XMFLOAT3 zenithColor;
  float unused5;
  XMFLOAT3 cloudLitColor;
  float unused6;
  XMFLOAT3 cloudShadeColor;
  float unused7;
};

constexpr UINT SKY_PARAMETER = 0;
constexpr UINT SKY_VALUES = 32;
static_assert(sizeof(SkyConstants) == SKY_VALUES * sizeof(float));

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

constexpr D3D12_DEPTH_STENCILOP_DESC NO_STENCIL{.StencilFailOp = D3D12_STENCIL_OP_KEEP,
                                                .StencilDepthFailOp = D3D12_STENCIL_OP_KEEP,
                                                .StencilPassOp = D3D12_STENCIL_OP_KEEP,
                                                .StencilFunc = D3D12_COMPARISON_FUNC_ALWAYS};

[[nodiscard]] ComPtr<ID3D12RootSignature> CreateRootSignature(ID3D12Device* _device)
{
  // One draw a frame, so its constants travel in the command list and need no buffer.
  D3D12_ROOT_PARAMETER parameter{};
  parameter.ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
  parameter.Constants.ShaderRegister = 0;
  parameter.Constants.Num32BitValues = SKY_VALUES;
  parameter.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

  const D3D12_ROOT_SIGNATURE_DESC signatureDesc{.NumParameters = 1,
                                                .pParameters = &parameter,
                                                .NumStaticSamplers = 0,
                                                .pStaticSamplers = nullptr,
                                                .Flags = D3D12_ROOT_SIGNATURE_FLAG_NONE};
  ComPtr<ID3DBlob> serialized;
  ComPtr<ID3DBlob> errors;
  RequireSuccess(D3D12SerializeRootSignature(&signatureDesc, D3D_ROOT_SIGNATURE_VERSION_1_0, &serialized, &errors),
                 "The sky pipeline's root signature could not be serialized.");

  ComPtr<ID3D12RootSignature> rootSignature;
  RequireSuccess(_device->CreateRootSignature(0, serialized->GetBufferPointer(), serialized->GetBufferSize(), IID_PPV_ARGS(&rootSignature)),
                 "The sky pipeline's root signature could not be created.");
  return rootSignature;
}

[[nodiscard]] ComPtr<ID3D12PipelineState> CreatePipelineState(ID3D12Device* _device, ID3D12RootSignature* _rootSignature)
{
  // Every state is spelled out. Several of these enumerations have no zero value, so a field left to
  // default would hold a value that names nothing.
  const D3D12_GRAPHICS_PIPELINE_STATE_DESC pipelineDesc{
    .pRootSignature = _rootSignature,
    .VS = {.pShaderBytecode = g_SkyVS, .BytecodeLength = sizeof(g_SkyVS)},
    .PS = {.pShaderBytecode = g_SkyPS, .BytecodeLength = sizeof(g_SkyPS)},
    .BlendState = {.AlphaToCoverageEnable = FALSE,
                   .IndependentBlendEnable = FALSE,
                   .RenderTarget = {OPAQUE_TARGET, OPAQUE_TARGET, OPAQUE_TARGET, OPAQUE_TARGET, OPAQUE_TARGET, OPAQUE_TARGET, OPAQUE_TARGET,
                                    OPAQUE_TARGET}},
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
                          .DepthFunc = D3D12_COMPARISON_FUNC_GREATER_EQUAL, // it is as far as the cleared depth, and no nearer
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
    .SampleDesc = {.Count = 1, .Quality = 0},
  };

  ComPtr<ID3D12PipelineState> pipelineState;
  RequireSuccess(_device->CreateGraphicsPipelineState(&pipelineDesc, IID_PPV_ARGS(&pipelineState)),
                 "The sky pipeline's state could not be created.");
  return pipelineState;
}

} // namespace

SkyPipeline::SkyPipeline(GraphicsDevice& _graphics)
  : m_rootSignature(CreateRootSignature(_graphics.Device())),
    m_pipelineState(CreatePipelineState(_graphics.Device(), m_rootSignature.Get()))
{
}

void SkyPipeline::Draw(ID3D12GraphicsCommandList* _commandList, const Camera& _camera, float _aspect, const SkyDesc& _sky) const
{
  const ViewRays rays = ViewRaysOf(_camera, _aspect);
  const SkyConstants constants{.forward = rays.forward,
                               .unused0 = 0.0f,
                               .right = rays.right,
                               .unused1 = 0.0f,
                               .up = rays.up,
                               .unused2 = 0.0f,
                               .towardSun = _sky.towardSun,
                               .unused3 = 0.0f,
                               .horizonColor = _sky.horizonColor,
                               .unused4 = 0.0f,
                               .zenithColor = _sky.zenithColor,
                               .unused5 = 0.0f,
                               .cloudLitColor = _sky.cloudLitColor,
                               .unused6 = 0.0f,
                               .cloudShadeColor = _sky.cloudShadeColor,
                               .unused7 = 0.0f};
  _commandList->SetPipelineState(m_pipelineState.Get());
  _commandList->SetGraphicsRootSignature(m_rootSignature.Get());
  _commandList->SetGraphicsRoot32BitConstants(SKY_PARAMETER, SKY_VALUES, &constants, 0);
  _commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  _commandList->DrawInstanced(3, 1, 0, 0);
}

} // namespace Neuron
