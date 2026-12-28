#include "pch.h"

#include "SkinnedPipeline.h"

#include "GraphicsFault.h"

#include "CompiledShader/BreakVS.h"
#include "CompiledShader/SkinnedPS.h"
#include "CompiledShader/SkinnedVS.h"

#include <cstring>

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
  XMFLOAT4 unused4; // where the flat pipeline has the light of the lamps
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

// What the vertex shader declares as `cbuffer Bones`: MAX_SKIN_BONES matrices, one slot for each draw of a frame.
constexpr std::uint64_t PALETTE_BYTES = MAX_SKIN_BONES * sizeof(XMFLOAT4X4);
static_assert(PALETTE_BYTES % 256 == 0);
constexpr std::uint64_t PALETTES_PER_FRAME_BYTES = PALETTE_BYTES * SkinnedPipeline::MAX_DRAWS_PER_FRAME;

constexpr UINT FRAME_PARAMETER = 0;
constexpr UINT BONES_PARAMETER = 1;
constexpr UINT MATERIAL_PARAMETER = 2;
constexpr UINT SHADOW_MAPS_PARAMETER = 3;
constexpr UINT BREAK_PARAMETER = 4;
constexpr UINT VERTICES_PARAMETER = 5;
constexpr UINT INDICES_PARAMETER = 6;
constexpr UINT PARAMETER_COUNT = 7;
constexpr UINT MATERIAL_VALUES = 12;
static_assert(sizeof(SkinnedMaterial) == MATERIAL_VALUES * sizeof(float));

// What the breaking vertex shader declares as `cbuffer Break`: SkinnedBreak, and then the first index of the part.
constexpr UINT BREAK_VALUES = 11;
static_assert(sizeof(SkinnedBreak) == BREAK_VALUES * sizeof(float));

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
  // The frame's constants as a buffer every stage reads, the bones of the draw as a buffer for the vertex
  // stage, the material of the part as values in the signature itself, and the shadow maps for the pixel stage.
  // The last three are for a body that comes apart: how, and the mesh's buffers for the vertex stage to read.
  D3D12_ROOT_PARAMETER parameters[PARAMETER_COUNT] = {};
  parameters[FRAME_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
  parameters[FRAME_PARAMETER].Descriptor.ShaderRegister = 0;
  parameters[FRAME_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
  parameters[BONES_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
  parameters[BONES_PARAMETER].Descriptor.ShaderRegister = 1;
  parameters[BONES_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
  parameters[MATERIAL_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
  parameters[MATERIAL_PARAMETER].Constants.ShaderRegister = 2;
  parameters[MATERIAL_PARAMETER].Constants.Num32BitValues = MATERIAL_VALUES;
  parameters[MATERIAL_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
  parameters[SHADOW_MAPS_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
  parameters[SHADOW_MAPS_PARAMETER].DescriptorTable.NumDescriptorRanges = 1;
  parameters[SHADOW_MAPS_PARAMETER].DescriptorTable.pDescriptorRanges = &ShadowMaps::MAPS_RANGE;
  parameters[SHADOW_MAPS_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
  parameters[BREAK_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
  parameters[BREAK_PARAMETER].Constants.ShaderRegister = 3;
  parameters[BREAK_PARAMETER].Constants.Num32BitValues = BREAK_VALUES + 1;
  parameters[BREAK_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
  parameters[VERTICES_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
  parameters[VERTICES_PARAMETER].Descriptor.ShaderRegister = 2;
  parameters[VERTICES_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
  parameters[INDICES_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
  parameters[INDICES_PARAMETER].Descriptor.ShaderRegister = 3;
  parameters[INDICES_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;

  const D3D12_ROOT_SIGNATURE_DESC signatureDesc{.NumParameters = PARAMETER_COUNT,
                                                .pParameters = parameters,
                                                .NumStaticSamplers = 1,
                                                .pStaticSamplers = &ShadowMaps::SAMPLER,
                                                .Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT};
  ComPtr<ID3DBlob> serialized;
  ComPtr<ID3DBlob> errors;
  RequireSuccess(D3D12SerializeRootSignature(&signatureDesc, D3D_ROOT_SIGNATURE_VERSION_1_0, &serialized, &errors),
                 "The skinned pipeline's root signature could not be serialized.");

  ComPtr<ID3D12RootSignature> rootSignature;
  RequireSuccess(_device->CreateRootSignature(0, serialized->GetBufferPointer(), serialized->GetBufferSize(), IID_PPV_ARGS(&rootSignature)),
                 "The skinned pipeline's root signature could not be created.");
  return rootSignature;
}

[[nodiscard]] ComPtr<ID3D12PipelineState> CreatePipelineState(ID3D12Device* _device, ID3D12RootSignature* _rootSignature, bool _breaking)
{
  // Neuron::SkinnedVertex, field for field.
  const D3D12_INPUT_ELEMENT_DESC inputElements[] = {
    {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    {"BLENDINDICES", 0, DXGI_FORMAT_R8G8B8A8_UINT, 0, 24, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    {"BLENDWEIGHT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 28, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
  };

  const D3D12_SHADER_BYTECODE whole{.pShaderBytecode = g_SkinnedVS, .BytecodeLength = sizeof(g_SkinnedVS)};
  const D3D12_SHADER_BYTECODE breaking{.pShaderBytecode = g_BreakVS, .BytecodeLength = sizeof(g_BreakVS)};
  const D3D12_INPUT_LAYOUT_DESC fromAssembler{.pInputElementDescs = inputElements,
                                              .NumElements = static_cast<UINT>(std::size(inputElements))};
  // The breaking stage reads the mesh itself.
  const D3D12_INPUT_LAYOUT_DESC nothing{.pInputElementDescs = nullptr, .NumElements = 0};

  // Every state is spelled out. Several of these enumerations have no zero value, so a field left to
  // default would hold a value that names nothing.
  const D3D12_GRAPHICS_PIPELINE_STATE_DESC pipelineDesc{
    .pRootSignature = _rootSignature,
    .VS = _breaking ? breaking : whole,
    .PS = {.pShaderBytecode = g_SkinnedPS, .BytecodeLength = sizeof(g_SkinnedPS)},
    .BlendState = {.AlphaToCoverageEnable = FALSE,
                   .IndependentBlendEnable = FALSE,
                   .RenderTarget = {OPAQUE_TARGET, OPAQUE_TARGET, OPAQUE_TARGET, OPAQUE_TARGET, OPAQUE_TARGET, OPAQUE_TARGET, OPAQUE_TARGET,
                                    OPAQUE_TARGET}},
    .SampleMask = 0xFFFFFFFFU, // every sample
    // A triangle is seen from the side on which its corners run clockwise, and its other side is not drawn. A piece that has come off turns, and is seen from both.
    .RasterizerState = {.FillMode = D3D12_FILL_MODE_SOLID,
                        .CullMode = _breaking ? D3D12_CULL_MODE_NONE : D3D12_CULL_MODE_BACK,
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
    .InputLayout = _breaking ? nothing : fromAssembler,
    .IBStripCutValue = D3D12_INDEX_BUFFER_STRIP_CUT_VALUE_DISABLED,
    .PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE,
    .NumRenderTargets = 1,
    .RTVFormats = {GraphicsDevice::RENDER_TARGET_FORMAT},
    .DSVFormat = GraphicsDevice::DEPTH_FORMAT,
    .SampleDesc = GraphicsDevice::PICTURE_SAMPLING,
  };

  ComPtr<ID3D12PipelineState> pipelineState;
  RequireSuccess(_device->CreateGraphicsPipelineState(&pipelineDesc, IID_PPV_ARGS(&pipelineState)),
                 "The skinned pipeline's state could not be created.");
  return pipelineState;
}

/// A buffer the CPU writes every frame and the GPU reads, mapped for as long as it lives.
[[nodiscard]] ComPtr<ID3D12Resource> CreateMappedBuffer(ID3D12Device* _device, std::uint64_t _byteCount, std::byte*& _outMapped)
{
  const D3D12_HEAP_PROPERTIES heap{.Type = D3D12_HEAP_TYPE_UPLOAD,
                                   .CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_UNKNOWN,
                                   .MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN,
                                   .CreationNodeMask = 1,
                                   .VisibleNodeMask = 1};
  const D3D12_RESOURCE_DESC bufferDesc{.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER,
                                       .Alignment = 0,
                                       .Width = _byteCount,
                                       .Height = 1,
                                       .DepthOrArraySize = 1,
                                       .MipLevels = 1,
                                       .Format = DXGI_FORMAT_UNKNOWN,
                                       .SampleDesc = {.Count = 1, .Quality = 0},
                                       .Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR,
                                       .Flags = D3D12_RESOURCE_FLAG_NONE};
  ComPtr<ID3D12Resource> buffer;
  RequireSuccess(_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &bufferDesc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                                  IID_PPV_ARGS(&buffer)),
                 "The skinned pipeline's constant buffer could not be created.");

  const D3D12_RANGE nothingRead{.Begin = 0, .End = 0};
  void* mapped = nullptr;
  RequireSuccess(buffer->Map(0, &nothingRead, &mapped), "The skinned pipeline's constant buffer could not be mapped.");
  _outMapped = static_cast<std::byte*>(mapped);
  return buffer;
}

} // namespace

SkinnedPipeline::SkinnedPipeline(GraphicsDevice& _graphics)
  : m_rootSignature(CreateRootSignature(_graphics.Device())),
    m_pipelineState(CreatePipelineState(_graphics.Device(), m_rootSignature.Get(), false)),
    m_breakingState(CreatePipelineState(_graphics.Device(), m_rootSignature.Get(), true))
{
  // One slot of constants, and one run of palettes, for each frame the CPU may record while the GPU
  // still reads the one before.
  m_frameConstants = CreateMappedBuffer(_graphics.Device(), FRAME_CONSTANTS_BYTES * GraphicsDevice::FRAME_COUNT, m_frameConstantsMapped);
  m_palettes = CreateMappedBuffer(_graphics.Device(), PALETTES_PER_FRAME_BYTES * GraphicsDevice::FRAME_COUNT, m_palettesMapped);
}

void SkinnedPipeline::Begin(ID3D12GraphicsCommandList* _commandList, std::uint32_t _frameIndex, const FlatPipeline::FrameDesc& _frame,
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
                                 .unused4 = {},
                                 .lights = _frame.lights,
                                 .zenithColor = _frame.zenithColor,
                                 .lightCount = _frame.lightCount,
                                 .shades = _frame.shades,
                                 .shadeCount = _frame.shadeCount};
  m_frameSlot = _frameIndex % GraphicsDevice::FRAME_COUNT;
  m_drawsThisFrame = 0;
  const std::uint64_t slotBytes = FRAME_CONSTANTS_BYTES * m_frameSlot;
  std::memcpy(m_frameConstantsMapped + slotBytes, &constants, sizeof(constants));

  _commandList->SetPipelineState(m_pipelineState.Get());
  _commandList->SetGraphicsRootSignature(m_rootSignature.Get());
  _commandList->SetGraphicsRootConstantBufferView(FRAME_PARAMETER, m_frameConstants->GetGPUVirtualAddress() + slotBytes);
  _shadows.Bind(_commandList, SHADOW_MAPS_PARAMETER);
  _commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
}

bool SkinnedPipeline::TakeDraw(ID3D12GraphicsCommandList* _commandList, const SkinnedMesh& _mesh, std::span<const XMFLOAT4X4> _palette,
                               std::span<const SkinnedMaterial> _materials)
{
  if (m_drawsThisFrame >= MAX_DRAWS_PER_FRAME || _palette.empty() || _palette.size() > MAX_SKIN_BONES ||
      _palette.size() < _mesh.BoneCount() || (!_materials.empty() && _materials.size() != _mesh.Parts().size()))
  {
    return false;
  }
  if (_mesh.Parts().empty())
  {
    return true;
  }

  // The shader reads no further than the bones the mesh's vertices name, so the rest of the slot is left as it was.
  const std::uint64_t slotBytes = PALETTES_PER_FRAME_BYTES * m_frameSlot + PALETTE_BYTES * m_drawsThisFrame;
  std::memcpy(m_palettesMapped + slotBytes, _palette.data(), _palette.size_bytes());
  ++m_drawsThisFrame;
  _commandList->SetGraphicsRootConstantBufferView(BONES_PARAMETER, m_palettes->GetGPUVirtualAddress() + slotBytes);
  return true;
}

bool SkinnedPipeline::Draw(ID3D12GraphicsCommandList* _commandList, const SkinnedMesh& _mesh, std::span<const XMFLOAT4X4> _palette,
                           std::span<const SkinnedMaterial> _materials)
{
  if (!TakeDraw(_commandList, _mesh, _palette, _materials))
  {
    return false;
  }
  const std::span<const SkinnedPart> parts = _mesh.Parts();
  _mesh.Bind(_commandList);
  for (std::size_t part = 0; part < parts.size(); ++part)
  {
    const SkinnedMaterial& material = _materials.empty() ? parts[part].material : _materials[part];
    _commandList->SetGraphicsRoot32BitConstants(MATERIAL_PARAMETER, MATERIAL_VALUES, &material, 0);
    _commandList->DrawIndexedInstanced(parts[part].indexCount, 1, parts[part].firstIndex, 0, 0);
  }
  return true;
}

bool SkinnedPipeline::DrawBreaking(ID3D12GraphicsCommandList* _commandList, const SkinnedMesh& _mesh, std::span<const XMFLOAT4X4> _palette,
                                   const SkinnedBreak& _break, std::span<const SkinnedMaterial> _materials)
{
  if (!TakeDraw(_commandList, _mesh, _palette, _materials))
  {
    return false;
  }
  const std::span<const SkinnedPart> parts = _mesh.Parts();
  if (parts.empty())
  {
    return true;
  }
  _commandList->SetPipelineState(m_breakingState.Get());
  _commandList->SetGraphicsRoot32BitConstants(BREAK_PARAMETER, BREAK_VALUES, &_break, 0);
  _commandList->SetGraphicsRootShaderResourceView(VERTICES_PARAMETER, _mesh.VertexAddress());
  _commandList->SetGraphicsRootShaderResourceView(INDICES_PARAMETER, _mesh.IndexAddress());
  for (std::size_t part = 0; part < parts.size(); ++part)
  {
    const SkinnedMaterial& material = _materials.empty() ? parts[part].material : _materials[part];
    _commandList->SetGraphicsRoot32BitConstants(MATERIAL_PARAMETER, MATERIAL_VALUES, &material, 0);
    _commandList->SetGraphicsRoot32BitConstant(BREAK_PARAMETER, parts[part].firstIndex, BREAK_VALUES);
    _commandList->DrawInstanced(parts[part].indexCount, 1, 0, 0);
  }
  _commandList->SetPipelineState(m_pipelineState.Get());
  return true;
}

} // namespace Neuron
