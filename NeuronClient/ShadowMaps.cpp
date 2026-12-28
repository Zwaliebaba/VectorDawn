#include "pch.h"

#include "ShadowMaps.h"

#include "FacePipeline.h"
#include "GraphicsFault.h"

#include "CompiledShader/ShadowCopiesVS.h"
#include "CompiledShader/ShadowMeshVS.h"
#include "CompiledShader/ShadowSkinnedVS.h"

#include <cstring>

using namespace DirectX;

using Microsoft::WRL::ComPtr;

namespace Neuron
{

namespace
{

// One resource is written as depth and read as a number, so it is made with a format that is neither.
constexpr DXGI_FORMAT MAP_FORMAT = DXGI_FORMAT_R16_TYPELESS;
constexpr DXGI_FORMAT DEPTH_VIEW_FORMAT = DXGI_FORMAT_D16_UNORM;
constexpr DXGI_FORMAT READ_VIEW_FORMAT = DXGI_FORMAT_R16_UNORM;
// Nothing is farther from the sun than zero, and what is in line with nothing is lit.
constexpr float FARTHEST_FROM_SUN = 0.0f;

constexpr UINT VIEW_PARAMETER = 0;
constexpr UINT WORLD_PARAMETER = 1;
constexpr UINT BONES_PARAMETER = 2;
constexpr UINT MATRIX_VALUES = 16;
static_assert(sizeof(XMFLOAT4X4) == MATRIX_VALUES * sizeof(float));

// What the skinned vertex shader declares as `cbuffer Bones`.
constexpr std::uint64_t PALETTE_BYTES = MAX_SKIN_BONES * sizeof(XMFLOAT4X4);
static_assert(PALETTE_BYTES % 256 == 0);
constexpr std::uint64_t PALETTES_PER_FRAME_BYTES = PALETTE_BYTES * ShadowMaps::MAX_SKINNED_DRAWS_PER_FRAME;

constexpr D3D12_RENDER_TARGET_BLEND_DESC NO_TARGET{.BlendEnable = FALSE,
                                                   .LogicOpEnable = FALSE,
                                                   .SrcBlend = D3D12_BLEND_ONE,
                                                   .DestBlend = D3D12_BLEND_ZERO,
                                                   .BlendOp = D3D12_BLEND_OP_ADD,
                                                   .SrcBlendAlpha = D3D12_BLEND_ONE,
                                                   .DestBlendAlpha = D3D12_BLEND_ZERO,
                                                   .BlendOpAlpha = D3D12_BLEND_OP_ADD,
                                                   .LogicOp = D3D12_LOGIC_OP_NOOP,
                                                   .RenderTargetWriteMask = 0};

constexpr D3D12_DEPTH_STENCILOP_DESC NO_STENCIL{.StencilFailOp = D3D12_STENCIL_OP_KEEP,
                                                .StencilDepthFailOp = D3D12_STENCIL_OP_KEEP,
                                                .StencilPassOp = D3D12_STENCIL_OP_KEEP,
                                                .StencilFunc = D3D12_COMPARISON_FUNC_ALWAYS};

// The fields of Neuron::MeshVertex and Neuron::SkinnedVertex that a depth needs.
constexpr D3D12_INPUT_ELEMENT_DESC MESH_ELEMENTS[] = {
  {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
};
// A mesh in many copies (ADR-078): a place, and once for each copy a Neuron::MeshCopy from a second buffer.
constexpr D3D12_INPUT_ELEMENT_DESC COPIES_ELEMENTS[] = {
  {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
  {"COPYPLACE", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 0, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
  {"COPYTURN", 0, DXGI_FORMAT_R32_FLOAT, 1, 16, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
};
constexpr D3D12_INPUT_ELEMENT_DESC SKINNED_ELEMENTS[] = {
  {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
  {"BLENDINDICES", 0, DXGI_FORMAT_R8G8B8A8_UINT, 0, 24, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
  {"BLENDWEIGHT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 28, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
};

[[nodiscard]] ComPtr<ID3D12RootSignature> CreateRootSignature(ID3D12Device* _device)
{
  // The map's matrix and a mesh's own as values in the signature, and the bones of a draw as a buffer.
  D3D12_ROOT_PARAMETER parameters[3] = {};
  parameters[VIEW_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
  parameters[VIEW_PARAMETER].Constants.ShaderRegister = 0;
  parameters[VIEW_PARAMETER].Constants.Num32BitValues = MATRIX_VALUES;
  parameters[VIEW_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
  parameters[WORLD_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
  parameters[WORLD_PARAMETER].Constants.ShaderRegister = 1;
  parameters[WORLD_PARAMETER].Constants.Num32BitValues = MATRIX_VALUES;
  parameters[WORLD_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
  parameters[BONES_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
  parameters[BONES_PARAMETER].Descriptor.ShaderRegister = 2;
  parameters[BONES_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;

  const D3D12_ROOT_SIGNATURE_DESC signatureDesc{.NumParameters = 3,
                                                .pParameters = parameters,
                                                .NumStaticSamplers = 0,
                                                .pStaticSamplers = nullptr,
                                                .Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT};
  ComPtr<ID3DBlob> serialized;
  ComPtr<ID3DBlob> errors;
  RequireSuccess(D3D12SerializeRootSignature(&signatureDesc, D3D_ROOT_SIGNATURE_VERSION_1_0, &serialized, &errors),
                 "The shadow maps' root signature could not be serialized.");

  ComPtr<ID3D12RootSignature> rootSignature;
  RequireSuccess(_device->CreateRootSignature(0, serialized->GetBufferPointer(), serialized->GetBufferSize(), IID_PPV_ARGS(&rootSignature)),
                 "The shadow maps' root signature could not be created.");
  return rootSignature;
}

[[nodiscard]] ComPtr<ID3D12PipelineState> CreatePipelineState(ID3D12Device* _device, ID3D12RootSignature* _rootSignature,
                                                              std::span<const BYTE> _vertexShader,
                                                              std::span<const D3D12_INPUT_ELEMENT_DESC> _elements)
{
  // Every state is spelled out. Several of these enumerations have no zero value, so a field left to
  // default would hold a value that names nothing. There is no pixel stage: a map is depth alone.
  const D3D12_GRAPHICS_PIPELINE_STATE_DESC pipelineDesc{
    .pRootSignature = _rootSignature,
    .VS = {.pShaderBytecode = _vertexShader.data(), .BytecodeLength = _vertexShader.size()},
    .BlendState = {.AlphaToCoverageEnable = FALSE,
                   .IndependentBlendEnable = FALSE,
                   .RenderTarget = {NO_TARGET, NO_TARGET, NO_TARGET, NO_TARGET, NO_TARGET, NO_TARGET, NO_TARGET, NO_TARGET}},
    .SampleMask = 0xFFFFFFFFU, // every sample; there is one
    // Both sides of a triangle cast. The land has only one side, and a ridge is also lit from behind it.
    .RasterizerState = {.FillMode = D3D12_FILL_MODE_SOLID,
                        .CullMode = D3D12_CULL_MODE_NONE,
                        .FrontCounterClockwise = FALSE,
                        .DepthBias = 0, // the pixel stages step away from the face instead
                        .DepthBiasClamp = 0.0f,
                        .SlopeScaledDepthBias = 0.0f,
                        .DepthClipEnable = TRUE,
                        .MultisampleEnable = FALSE,
                        .AntialiasedLineEnable = FALSE,
                        .ForcedSampleCount = 0,
                        .ConservativeRaster = D3D12_CONSERVATIVE_RASTERIZATION_MODE_OFF},
    .DepthStencilState = {.DepthEnable = TRUE,
                          .DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL,
                          .DepthFunc = D3D12_COMPARISON_FUNC_GREATER, // nearer the sun is more
                          .StencilEnable = FALSE,
                          .StencilReadMask = D3D12_DEFAULT_STENCIL_READ_MASK,
                          .StencilWriteMask = D3D12_DEFAULT_STENCIL_WRITE_MASK,
                          .FrontFace = NO_STENCIL,
                          .BackFace = NO_STENCIL},
    .InputLayout = {.pInputElementDescs = _elements.data(), .NumElements = static_cast<UINT>(_elements.size())},
    .IBStripCutValue = D3D12_INDEX_BUFFER_STRIP_CUT_VALUE_DISABLED,
    .PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE,
    .NumRenderTargets = 0,
    .DSVFormat = DEPTH_VIEW_FORMAT,
    .SampleDesc = {.Count = 1, .Quality = 0},
  };

  ComPtr<ID3D12PipelineState> pipelineState;
  RequireSuccess(_device->CreateGraphicsPipelineState(&pipelineDesc, IID_PPV_ARGS(&pipelineState)),
                 "The state of a shadow map's pipeline could not be created.");
  return pipelineState;
}

/// An empty map, ready to be drawn into.
[[nodiscard]] ComPtr<ID3D12Resource> CreateMap(ID3D12Device* _device, std::uint32_t _widthTexels, std::uint32_t _heightTexels)
{
  const D3D12_HEAP_PROPERTIES heap{.Type = D3D12_HEAP_TYPE_DEFAULT,
                                   .CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_UNKNOWN,
                                   .MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN,
                                   .CreationNodeMask = 1,
                                   .VisibleNodeMask = 1};
  const D3D12_RESOURCE_DESC mapDesc{.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D,
                                    .Alignment = 0,
                                    .Width = _widthTexels,
                                    .Height = _heightTexels,
                                    .DepthOrArraySize = 1,
                                    .MipLevels = 1,
                                    .Format = MAP_FORMAT,
                                    .SampleDesc = {.Count = 1, .Quality = 0},
                                    .Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN,
                                    .Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL};
  D3D12_CLEAR_VALUE clear{};
  clear.Format = DEPTH_VIEW_FORMAT;
  clear.DepthStencil.Depth = FARTHEST_FROM_SUN;
  ComPtr<ID3D12Resource> map;
  RequireSuccess(
    _device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &mapDesc, D3D12_RESOURCE_STATE_DEPTH_WRITE, &clear, IID_PPV_ARGS(&map)),
    "A shadow map could not be created.");
  return map;
}

void Transition(ID3D12GraphicsCommandList* _commandList, ID3D12Resource* _map, D3D12_RESOURCE_STATES _before, D3D12_RESOURCE_STATES _after)
{
  D3D12_RESOURCE_BARRIER barrier{};
  barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
  barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
  barrier.Transition.pResource = _map;
  barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
  barrier.Transition.StateBefore = _before;
  barrier.Transition.StateAfter = _after;
  _commandList->ResourceBarrier(1, &barrier);
}

} // namespace

ShadowMaps::ShadowMaps(GraphicsDevice& _graphics)
  : m_rootSignature(CreateRootSignature(_graphics.Device())),
    m_meshState(CreatePipelineState(_graphics.Device(), m_rootSignature.Get(), g_ShadowMeshVS, MESH_ELEMENTS)),
    m_copiesState(CreatePipelineState(_graphics.Device(), m_rootSignature.Get(), g_ShadowCopiesVS, COPIES_ELEMENTS)),
    m_skinnedState(CreatePipelineState(_graphics.Device(), m_rootSignature.Get(), g_ShadowSkinnedVS, SKINNED_ELEMENTS)),
    m_still(CreateMap(_graphics.Device(), STILL_WIDTH_TEXELS, STILL_HEIGHT_TEXELS)),
    m_moving(CreateMap(_graphics.Device(), MOVING_SIZE_TEXELS, MOVING_SIZE_TEXELS))
{
  ID3D12Device* const device = _graphics.Device();
  const D3D12_DESCRIPTOR_HEAP_DESC depthHeapDesc{
    .Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV, .NumDescriptors = 2, .Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE, .NodeMask = 0};
  RequireSuccess(device->CreateDescriptorHeap(&depthHeapDesc, IID_PPV_ARGS(&m_depthHeap)),
                 "The shadow maps' depth descriptor heap could not be created.");
  const D3D12_DESCRIPTOR_HEAP_DESC mapsHeapDesc{
    .Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, .NumDescriptors = 2, .Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, .NodeMask = 0};
  RequireSuccess(device->CreateDescriptorHeap(&mapsHeapDesc, IID_PPV_ARGS(&m_mapsHeap)),
                 "The shadow maps' descriptor heap could not be created.");
  m_depthViewBytes = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);

  // The still map first, the moving one after it, in both heaps.
  D3D12_DEPTH_STENCIL_VIEW_DESC depthViewDesc{};
  depthViewDesc.Format = DEPTH_VIEW_FORMAT;
  depthViewDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
  D3D12_CPU_DESCRIPTOR_HANDLE depthView = m_depthHeap->GetCPUDescriptorHandleForHeapStart();
  for (ID3D12Resource* const map : {m_still.Get(), m_moving.Get()})
  {
    device->CreateDepthStencilView(map, &depthViewDesc, depthView);
    depthView.ptr += m_depthViewBytes;
  }
  Show(device, m_mapsHeap->GetCPUDescriptorHandleForHeapStart());

  // A run of palettes for each frame the CPU may record while the GPU still reads the one before.
  const D3D12_HEAP_PROPERTIES uploadHeap{.Type = D3D12_HEAP_TYPE_UPLOAD,
                                         .CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_UNKNOWN,
                                         .MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN,
                                         .CreationNodeMask = 1,
                                         .VisibleNodeMask = 1};
  const D3D12_RESOURCE_DESC palettesDesc{.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER,
                                         .Alignment = 0,
                                         .Width = PALETTES_PER_FRAME_BYTES * GraphicsDevice::FRAME_COUNT,
                                         .Height = 1,
                                         .DepthOrArraySize = 1,
                                         .MipLevels = 1,
                                         .Format = DXGI_FORMAT_UNKNOWN,
                                         .SampleDesc = {.Count = 1, .Quality = 0},
                                         .Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR,
                                         .Flags = D3D12_RESOURCE_FLAG_NONE};
  RequireSuccess(device->CreateCommittedResource(&uploadHeap, D3D12_HEAP_FLAG_NONE, &palettesDesc, D3D12_RESOURCE_STATE_GENERIC_READ,
                                                 nullptr, IID_PPV_ARGS(&m_palettes)),
                 "The shadow maps' constant buffer could not be created.");
  const D3D12_RANGE nothingRead{.Begin = 0, .End = 0};
  void* mapped = nullptr;
  RequireSuccess(m_palettes->Map(0, &nothingRead, &mapped), "The shadow maps' constant buffer could not be mapped.");
  m_palettesMapped = static_cast<std::byte*>(mapped);
}

void ShadowMaps::BeginStill(ID3D12GraphicsCommandList* _commandList, const XMFLOAT4X4& _view)
{
  m_constants.worldToStill = _view;
  if (m_hasStill)
  {
    Transition(_commandList, m_still.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_DEPTH_WRITE);
  }
  Begin(_commandList, Map::Still, _view);
}

void ShadowMaps::BeginMoving(ID3D12GraphicsCommandList* _commandList, std::uint32_t _frameIndex, const XMFLOAT4X4& _view)
{
  m_constants.worldToMoving = _view;
  m_frameSlot = _frameIndex % GraphicsDevice::FRAME_COUNT;
  m_skinnedDrawsThisFrame = 0;
  if (m_movingWasRead)
  {
    Transition(_commandList, m_moving.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_DEPTH_WRITE);
  }
  Begin(_commandList, Map::Moving, _view);
}

void ShadowMaps::Begin(ID3D12GraphicsCommandList* _commandList, Map _map, const XMFLOAT4X4& _view)
{
  m_begun = _map;
  const bool still = _map == Map::Still;
  const std::uint32_t widthTexels = still ? STILL_WIDTH_TEXELS : MOVING_SIZE_TEXELS;
  const std::uint32_t heightTexels = still ? STILL_HEIGHT_TEXELS : MOVING_SIZE_TEXELS;
  D3D12_CPU_DESCRIPTOR_HANDLE depthView = m_depthHeap->GetCPUDescriptorHandleForHeapStart();
  depthView.ptr += still ? 0 : m_depthViewBytes;
  _commandList->OMSetRenderTargets(0, nullptr, FALSE, &depthView);
  _commandList->ClearDepthStencilView(depthView, D3D12_CLEAR_FLAG_DEPTH, FARTHEST_FROM_SUN, 0, 0, nullptr);

  const D3D12_VIEWPORT viewport{.TopLeftX = 0.0f,
                                .TopLeftY = 0.0f,
                                .Width = static_cast<float>(widthTexels),
                                .Height = static_cast<float>(heightTexels),
                                .MinDepth = 0.0f,
                                .MaxDepth = 1.0f};
  const D3D12_RECT scissor{0, 0, static_cast<LONG>(widthTexels), static_cast<LONG>(heightTexels)};
  _commandList->RSSetViewports(1, &viewport);
  _commandList->RSSetScissorRects(1, &scissor);

  _commandList->SetGraphicsRootSignature(m_rootSignature.Get());
  _commandList->SetGraphicsRoot32BitConstants(VIEW_PARAMETER, MATRIX_VALUES, &_view, 0);
  _commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
}

void ShadowMaps::Draw(ID3D12GraphicsCommandList* _commandList, const Mesh& _mesh, const XMFLOAT4X4& _world)
{
  _commandList->SetPipelineState(m_meshState.Get());
  _commandList->SetGraphicsRoot32BitConstants(WORLD_PARAMETER, MATRIX_VALUES, &_world, 0);
  _mesh.Draw(_commandList);
}

void ShadowMaps::Draw(ID3D12GraphicsCommandList* _commandList, const FaceMesh& _mesh, const XMFLOAT4X4& _world)
{
  // The mesh state reads a place and nothing else, which is all a mesh with shared corners has for a vertex.
  _commandList->SetPipelineState(m_meshState.Get());
  _commandList->SetGraphicsRoot32BitConstants(WORLD_PARAMETER, MATRIX_VALUES, &_world, 0);
  _mesh.DrawPlaces(_commandList);
}

void ShadowMaps::Draw(ID3D12GraphicsCommandList* _commandList, const FaceMesh& _mesh, const FaceCopies& _copies)
{
  // Each copy says where it stands, so there is no world matrix to set.
  _commandList->SetPipelineState(m_copiesState.Get());
  _mesh.DrawPlaces(_commandList, _copies);
}

bool ShadowMaps::Draw(ID3D12GraphicsCommandList* _commandList, const SkinnedMesh& _mesh, std::span<const XMFLOAT4X4> _palette)
{
  if (m_begun != Map::Moving || m_skinnedDrawsThisFrame >= MAX_SKINNED_DRAWS_PER_FRAME || _palette.empty() ||
      _palette.size() > MAX_SKIN_BONES || _palette.size() < _mesh.BoneCount())
  {
    return false;
  }
  const std::uint64_t slotBytes = PALETTES_PER_FRAME_BYTES * m_frameSlot + PALETTE_BYTES * m_skinnedDrawsThisFrame;
  std::memcpy(m_palettesMapped + slotBytes, _palette.data(), _palette.size_bytes());
  ++m_skinnedDrawsThisFrame;

  _commandList->SetPipelineState(m_skinnedState.Get());
  _commandList->SetGraphicsRootConstantBufferView(BONES_PARAMETER, m_palettes->GetGPUVirtualAddress() + slotBytes);
  _mesh.Bind(_commandList);
  for (const SkinnedPart& part : _mesh.Parts())
  {
    _commandList->DrawIndexedInstanced(part.indexCount, 1, part.firstIndex, 0, 0);
  }
  return true;
}

void ShadowMaps::End(ID3D12GraphicsCommandList* _commandList)
{
  const bool still = m_begun == Map::Still;
  Transition(_commandList, still ? m_still.Get() : m_moving.Get(), D3D12_RESOURCE_STATE_DEPTH_WRITE,
             D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
  (still ? m_hasStill : m_movingWasRead) = true;
}

void ShadowMaps::Show(ID3D12Device* _device, D3D12_CPU_DESCRIPTOR_HANDLE _view) const
{
  D3D12_SHADER_RESOURCE_VIEW_DESC viewDesc{};
  viewDesc.Format = READ_VIEW_FORMAT;
  viewDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
  viewDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
  viewDesc.Texture2D.MipLevels = 1;
  for (ID3D12Resource* const map : {m_still.Get(), m_moving.Get()})
  {
    _device->CreateShaderResourceView(map, &viewDesc, _view);
    _view.ptr += _device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
  }
}

void ShadowMaps::Bind(ID3D12GraphicsCommandList* _commandList, UINT _parameter) const
{
  ID3D12DescriptorHeap* const heaps[] = {m_mapsHeap.Get()};
  _commandList->SetDescriptorHeaps(1, heaps);
  _commandList->SetGraphicsRootDescriptorTable(_parameter, m_mapsHeap->GetGPUDescriptorHandleForHeapStart());
}

} // namespace Neuron
