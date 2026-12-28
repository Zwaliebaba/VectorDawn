#include "pch.h"

#include "FlatPipeline.h"

#include "GraphicsFault.h"

#include "CompiledShader/FlatPS.h"
#include "CompiledShader/FlatVS.h"

#include <array>
#include <cstring>
#include <span>

using namespace DirectX;

using Microsoft::WRL::ComPtr;

namespace Neuron
{

namespace
{

// What the shaders declare as `cbuffer Frame`, field for field. A float3 and the float after it share a register.
struct FrameConstants
{
  XMFLOAT4X4 viewProjection;
  XMFLOAT3 cameraPosition;
  float fogPerMeter;
  XMFLOAT3 towardSun;
  float unused0;
  XMFLOAT3 sunColor;
  float unused1;
  XMFLOAT3 skyColor;
  float unused2;
  XMFLOAT3 groundColor;
  float unused3;
  XMFLOAT3 fogColor;
  float fogEndMeters;
  ShadowMaps::Constants shadows;
  XMFLOAT2 groundLightFirst;
  float groundLightPerMeter;
  std::uint32_t groundLightBlocks;
  std::array<PointLight, MAX_POINT_LIGHTS> lights;
  XMFLOAT3 zenithColor;
  std::uint32_t lightCount;
  std::array<GroundShade, MAX_GROUND_SHADES> shades;
  std::uint32_t shadeCount;
};

// A constant buffer view covers a multiple of 256 bytes.
constexpr std::uint64_t FRAME_CONSTANTS_BYTES = 1024;
static_assert(sizeof(FrameConstants) == 916);
static_assert(sizeof(FrameConstants) <= FRAME_CONSTANTS_BYTES);

constexpr UINT FRAME_PARAMETER = 0;
constexpr UINT WORLD_PARAMETER = 1;
constexpr UINT SHADOW_MAPS_PARAMETER = 2;
constexpr UINT GROUND_LIGHT_PARAMETER = 3;
constexpr UINT WORLD_MATRIX_VALUES = 16;
static_assert(sizeof(XMFLOAT4X4) == WORLD_MATRIX_VALUES * sizeof(float));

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
  // The frame's constants as a buffer every stage reads, the object's world matrix as values in the
  // signature itself, and the shadow maps and the light on the ground for the pixel stage.
  D3D12_ROOT_PARAMETER parameters[4] = {};
  parameters[FRAME_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
  parameters[FRAME_PARAMETER].Descriptor.ShaderRegister = 0;
  parameters[FRAME_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
  parameters[WORLD_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
  parameters[WORLD_PARAMETER].Constants.ShaderRegister = 1;
  parameters[WORLD_PARAMETER].Constants.Num32BitValues = WORLD_MATRIX_VALUES;
  parameters[WORLD_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
  parameters[SHADOW_MAPS_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
  parameters[SHADOW_MAPS_PARAMETER].DescriptorTable.NumDescriptorRanges = 1;
  parameters[SHADOW_MAPS_PARAMETER].DescriptorTable.pDescriptorRanges = &ShadowMaps::MAPS_RANGE;
  parameters[SHADOW_MAPS_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
  parameters[GROUND_LIGHT_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
  parameters[GROUND_LIGHT_PARAMETER].Descriptor.ShaderRegister = 2;
  parameters[GROUND_LIGHT_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

  const D3D12_ROOT_SIGNATURE_DESC signatureDesc{.NumParameters = 4,
                                                .pParameters = parameters,
                                                .NumStaticSamplers = 1,
                                                .pStaticSamplers = &ShadowMaps::SAMPLER,
                                                .Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT};
  ComPtr<ID3DBlob> serialized;
  ComPtr<ID3DBlob> errors;
  RequireSuccess(D3D12SerializeRootSignature(&signatureDesc, D3D_ROOT_SIGNATURE_VERSION_1_0, &serialized, &errors),
                 "The flat pipeline's root signature could not be serialized.");

  ComPtr<ID3D12RootSignature> rootSignature;
  RequireSuccess(_device->CreateRootSignature(0, serialized->GetBufferPointer(), serialized->GetBufferSize(), IID_PPV_ARGS(&rootSignature)),
                 "The flat pipeline's root signature could not be created.");
  return rootSignature;
}

[[nodiscard]] ComPtr<ID3D12PipelineState> CreatePipelineState(ID3D12Device* _device, ID3D12RootSignature* _rootSignature)
{
  // Neuron::MeshVertex, field for field.
  const D3D12_INPUT_ELEMENT_DESC inputElements[] = {
    {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    {"COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 24, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
  };

  // Every state is spelled out. Several of these enumerations have no zero value, so a field left to
  // default would hold a value that names nothing.
  const D3D12_GRAPHICS_PIPELINE_STATE_DESC pipelineDesc{
    .pRootSignature = _rootSignature,
    .VS = {.pShaderBytecode = g_FlatVS, .BytecodeLength = sizeof(g_FlatVS)},
    .PS = {.pShaderBytecode = g_FlatPS, .BytecodeLength = sizeof(g_FlatPS)},
    .BlendState = {.AlphaToCoverageEnable = FALSE,
                   .IndependentBlendEnable = FALSE,
                   .RenderTarget = {OPAQUE_TARGET, OPAQUE_TARGET, OPAQUE_TARGET, OPAQUE_TARGET, OPAQUE_TARGET, OPAQUE_TARGET, OPAQUE_TARGET,
                                    OPAQUE_TARGET}},
    .SampleMask = 0xFFFFFFFFU, // every sample
    // A triangle is seen from the side on which its corners run clockwise, and its other side is not drawn.
    .RasterizerState = {.FillMode = D3D12_FILL_MODE_SOLID,
                        .CullMode = D3D12_CULL_MODE_BACK,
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
    .InputLayout = {.pInputElementDescs = inputElements, .NumElements = static_cast<UINT>(std::size(inputElements))},
    .IBStripCutValue = D3D12_INDEX_BUFFER_STRIP_CUT_VALUE_DISABLED,
    .PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE,
    .NumRenderTargets = 1,
    .RTVFormats = {GraphicsDevice::RENDER_TARGET_FORMAT},
    .DSVFormat = GraphicsDevice::DEPTH_FORMAT,
    .SampleDesc = GraphicsDevice::PICTURE_SAMPLING,
  };

  ComPtr<ID3D12PipelineState> pipelineState;
  RequireSuccess(_device->CreateGraphicsPipelineState(&pipelineDesc, IID_PPV_ARGS(&pipelineState)),
                 "The flat pipeline's state could not be created.");
  return pipelineState;
}

} // namespace

FlatPipeline::FlatPipeline(GraphicsDevice& _graphics)
  : m_rootSignature(CreateRootSignature(_graphics.Device())),
    m_pipelineState(CreatePipelineState(_graphics.Device(), m_rootSignature.Get()))
{
  // One slot of constants for each frame the CPU may record while the GPU still reads the one before.
  const D3D12_HEAP_PROPERTIES heap{.Type = D3D12_HEAP_TYPE_UPLOAD,
                                   .CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_UNKNOWN,
                                   .MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN,
                                   .CreationNodeMask = 1,
                                   .VisibleNodeMask = 1};
  const D3D12_RESOURCE_DESC bufferDesc{.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER,
                                       .Alignment = 0,
                                       .Width = FRAME_CONSTANTS_BYTES * GraphicsDevice::FRAME_COUNT,
                                       .Height = 1,
                                       .DepthOrArraySize = 1,
                                       .MipLevels = 1,
                                       .Format = DXGI_FORMAT_UNKNOWN,
                                       .SampleDesc = {.Count = 1, .Quality = 0},
                                       .Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR,
                                       .Flags = D3D12_RESOURCE_FLAG_NONE};
  RequireSuccess(_graphics.Device()->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &bufferDesc, D3D12_RESOURCE_STATE_GENERIC_READ,
                                                             nullptr, IID_PPV_ARGS(&m_frameConstants)),
                 "The flat pipeline's constant buffer could not be created.");

  const D3D12_RANGE nothingRead{.Begin = 0, .End = 0};
  void* mapped = nullptr;
  RequireSuccess(m_frameConstants->Map(0, &nothingRead, &mapped), "The flat pipeline's constant buffer could not be mapped.");
  m_frameConstantsMapped = static_cast<std::byte*>(mapped);
  SetGroundLight(_graphics, {});
}

void FlatPipeline::SetGroundLight(GraphicsDevice& _graphics, const GroundLight& _light)
{
  const bool isWhole =
    _light.sideBlocks > 0 && _light.spacingMeters > 0.0f && _light.values.size() >= std::size_t{_light.sideBlocks} * _light.sideBlocks;
  // The shader's view has to be of some buffer, also when it reads none of it.
  constexpr std::array<std::uint32_t, 1> DARK{};
  m_groundLight = _graphics.CreateStaticBuffer(isWhole ? std::as_bytes(std::span(_light.values)) : std::as_bytes(std::span(DARK)));
  m_groundLightFirstMeters = _light.firstMeters;
  m_groundLightPerMeter = isWhole ? 1.0f / _light.spacingMeters : 0.0f;
  m_groundLightBlocks = isWhole ? _light.sideBlocks : 0;
}

void FlatPipeline::Begin(ID3D12GraphicsCommandList* _commandList, std::uint32_t _frameIndex, const FrameDesc& _frame,
                         const ShadowMaps& _shadows)
{
  const FrameConstants constants{.viewProjection = _frame.viewProjection,
                                 .cameraPosition = _frame.cameraPositionMeters,
                                 .fogPerMeter = _frame.fogPerMeter,
                                 .towardSun = _frame.towardSun,
                                 .unused0 = 0.0f,
                                 .sunColor = _frame.sunColor,
                                 .unused1 = 0.0f,
                                 .skyColor = _frame.skyColor,
                                 .unused2 = 0.0f,
                                 .groundColor = _frame.groundColor,
                                 .unused3 = 0.0f,
                                 .fogColor = _frame.fogColor,
                                 .fogEndMeters = _frame.fogEndMeters,
                                 .shadows = _shadows.Current(),
                                 .groundLightFirst = m_groundLightFirstMeters,
                                 .groundLightPerMeter = m_groundLightPerMeter,
                                 .groundLightBlocks = m_groundLightBlocks,
                                 .lights = _frame.lights,
                                 .zenithColor = _frame.zenithColor,
                                 .lightCount = _frame.lightCount,
                                 .shades = _frame.shades,
                                 .shadeCount = _frame.shadeCount};
  const std::uint64_t slotBytes = FRAME_CONSTANTS_BYTES * (_frameIndex % GraphicsDevice::FRAME_COUNT);
  std::memcpy(m_frameConstantsMapped + slotBytes, &constants, sizeof(constants));

  _commandList->SetPipelineState(m_pipelineState.Get());
  _commandList->SetGraphicsRootSignature(m_rootSignature.Get());
  _commandList->SetGraphicsRootConstantBufferView(FRAME_PARAMETER, FrameConstantsOnGpu(_frameIndex));
  _shadows.Bind(_commandList, SHADOW_MAPS_PARAMETER);
  _commandList->SetGraphicsRootShaderResourceView(GROUND_LIGHT_PARAMETER, m_groundLight->GetGPUVirtualAddress());
  _commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
}

void FlatPipeline::Draw(ID3D12GraphicsCommandList* _commandList, const Mesh& _mesh, const XMFLOAT4X4& _world) const
{
  _commandList->SetGraphicsRoot32BitConstants(WORLD_PARAMETER, WORLD_MATRIX_VALUES, &_world, 0);
  _mesh.Draw(_commandList);
}

void FlatPipeline::Draw(ID3D12GraphicsCommandList* _commandList, const MovingMesh& _mesh, const XMFLOAT4X4& _world) const
{
  _commandList->SetGraphicsRoot32BitConstants(WORLD_PARAMETER, WORLD_MATRIX_VALUES, &_world, 0);
  _mesh.Draw(_commandList);
}

D3D12_GPU_VIRTUAL_ADDRESS FlatPipeline::FrameConstantsOnGpu(std::uint32_t _frameIndex) const noexcept
{
  return m_frameConstants->GetGPUVirtualAddress() + FRAME_CONSTANTS_BYTES * (_frameIndex % GraphicsDevice::FRAME_COUNT);
}

D3D12_GPU_VIRTUAL_ADDRESS FlatPipeline::GroundLightSamples() const noexcept
{
  return m_groundLight->GetGPUVirtualAddress();
}

} // namespace Neuron
