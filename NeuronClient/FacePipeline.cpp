#include "pch.h"

#include "FacePipeline.h"

#include "GraphicsFault.h"
#include "TextureLayers.h"

#include "CompiledShader/FaceCopiesVS.h"
#include "CompiledShader/FacePS.h"
#include "CompiledShader/FaceVS.h"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <iterator>
#include <span>
#include <vector>

using namespace DirectX;

using Microsoft::WRL::ComPtr;

namespace Neuron
{

namespace
{

constexpr UINT FRAME_PARAMETER = 0;
constexpr UINT WORLD_PARAMETER = 1;
constexpr UINT TEXTURES_PARAMETER = 2;
constexpr UINT GROUND_LIGHT_PARAMETER = 3;
constexpr UINT FACES_PARAMETER = 4;
constexpr UINT WORLD_MATRIX_VALUES = 16;
static_assert(sizeof(XMFLOAT4X4) == WORLD_MATRIX_VALUES * sizeof(float));

constexpr UINT CORNERS_PER_TRIANGLE = 3;

// What the pixel stage samples: the shadow maps in the registers they always have, and the tiles behind them in one table.
constexpr UINT SHADOW_MAP_COUNT = ShadowMaps::MAPS_RANGE.NumDescriptors;
constexpr D3D12_DESCRIPTOR_RANGE TEXTURE_RANGES[] = {ShadowMaps::MAPS_RANGE,
                                                     {.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV,
                                                      .NumDescriptors = 1,
                                                      .BaseShaderRegister = 4,
                                                      .RegisterSpace = 0,
                                                      .OffsetInDescriptorsFromTableStart = SHADOW_MAP_COUNT}};
// Ground is mostly looked at from low above it, where a tile without this would go soft a few meters away.
constexpr D3D12_STATIC_SAMPLER_DESC TILE_SAMPLER{.Filter = D3D12_FILTER_ANISOTROPIC,
                                                 .AddressU = D3D12_TEXTURE_ADDRESS_MODE_WRAP,
                                                 .AddressV = D3D12_TEXTURE_ADDRESS_MODE_WRAP,
                                                 .AddressW = D3D12_TEXTURE_ADDRESS_MODE_WRAP,
                                                 .MipLODBias = 0.0f,
                                                 .MaxAnisotropy = 8,
                                                 .ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER,
                                                 .BorderColor = D3D12_STATIC_BORDER_COLOR_OPAQUE_BLACK,
                                                 .MinLOD = 0.0f,
                                                 .MaxLOD = D3D12_FLOAT32_MAX,
                                                 .ShaderRegister = 1,
                                                 .RegisterSpace = 0,
                                                 .ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL};

// One block whose every texel is the middle of both channels, which FacePS.hlsl reads as no change. Whatever layer the
// shader asks for, a texture of one layer gives this one.
[[nodiscard]] DdsImage PlainTile()
{
  constexpr std::byte MIDDLE{128};
  DdsImage image{.widthTexels = BLOCK_SIDE_TEXELS, .heightTexels = BLOCK_SIDE_TEXELS, .mipCount = 1, .format = TextureFormat::Bc5Unorm};
  image.blocks.assign(BlockBytesOf(image.format), std::byte{0});
  // Each channel is eight bytes, and the first two of them are its two ends.
  const std::size_t channelBytes = image.blocks.size() / 2;
  image.blocks[0] = image.blocks[1] = MIDDLE;
  image.blocks[channelBytes] = image.blocks[channelBytes + 1] = MIDDLE;
  return image;
}

// With more places than this an index needs four bytes.
constexpr std::size_t MOST_PLACES_IN_TWO_BYTES = 65536;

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
  // The flat pipeline's frame constants, shadow maps and light on the ground, in the registers it has them,
  // and of the mesh's own: its world matrix as values in the signature itself, for both stages because the
  // pixel stage turns the face's normal by it, and the records of its faces for the pixel stage.
  D3D12_ROOT_PARAMETER parameters[5] = {};
  parameters[FRAME_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
  parameters[FRAME_PARAMETER].Descriptor.ShaderRegister = 0;
  parameters[FRAME_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
  parameters[WORLD_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
  parameters[WORLD_PARAMETER].Constants.ShaderRegister = 1;
  parameters[WORLD_PARAMETER].Constants.Num32BitValues = WORLD_MATRIX_VALUES;
  parameters[WORLD_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
  parameters[TEXTURES_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
  parameters[TEXTURES_PARAMETER].DescriptorTable.NumDescriptorRanges = static_cast<UINT>(std::size(TEXTURE_RANGES));
  parameters[TEXTURES_PARAMETER].DescriptorTable.pDescriptorRanges = TEXTURE_RANGES;
  parameters[TEXTURES_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
  parameters[GROUND_LIGHT_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
  parameters[GROUND_LIGHT_PARAMETER].Descriptor.ShaderRegister = 2;
  parameters[GROUND_LIGHT_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
  parameters[FACES_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
  parameters[FACES_PARAMETER].Descriptor.ShaderRegister = 3;
  parameters[FACES_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

  const D3D12_STATIC_SAMPLER_DESC samplers[] = {ShadowMaps::SAMPLER, TILE_SAMPLER};
  const D3D12_ROOT_SIGNATURE_DESC signatureDesc{.NumParameters = static_cast<UINT>(std::size(parameters)),
                                                .pParameters = parameters,
                                                .NumStaticSamplers = static_cast<UINT>(std::size(samplers)),
                                                .pStaticSamplers = samplers,
                                                .Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT};
  ComPtr<ID3DBlob> serialized;
  ComPtr<ID3DBlob> errors;
  RequireSuccess(D3D12SerializeRootSignature(&signatureDesc, D3D_ROOT_SIGNATURE_VERSION_1_0, &serialized, &errors),
                 "The face pipeline's root signature could not be serialized.");

  ComPtr<ID3D12RootSignature> rootSignature;
  RequireSuccess(_device->CreateRootSignature(0, serialized->GetBufferPointer(), serialized->GetBufferSize(), IID_PPV_ARGS(&rootSignature)),
                 "The face pipeline's root signature could not be created.");
  return rootSignature;
}

// A corner is a place and nothing more.
constexpr D3D12_INPUT_ELEMENT_DESC MESH_ELEMENTS[] = {
  {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
};
// And with it, once for each copy, a Neuron::MeshCopy from a second buffer.
constexpr D3D12_INPUT_ELEMENT_DESC COPIES_ELEMENTS[] = {
  {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
  {"COPYPLACE", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 0, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
  {"COPYTURN", 0, DXGI_FORMAT_R32_FLOAT, 1, 16, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
};
static_assert(offsetof(MeshCopy, scale) == 12 && offsetof(MeshCopy, turnRadians) == 16);

constexpr XMFLOAT4X4 NO_MOVE{1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f};

[[nodiscard]] ComPtr<ID3D12PipelineState> CreatePipelineState(ID3D12Device* _device, ID3D12RootSignature* _rootSignature,
                                                              std::span<const BYTE> _vertexShader,
                                                              std::span<const D3D12_INPUT_ELEMENT_DESC> _elements)
{
  // Every state is spelled out. Several of these enumerations have no zero value, so a field left to
  // default would hold a value that names nothing.
  const D3D12_GRAPHICS_PIPELINE_STATE_DESC pipelineDesc{
    .pRootSignature = _rootSignature,
    .VS = {.pShaderBytecode = _vertexShader.data(), .BytecodeLength = _vertexShader.size()},
    .PS = {.pShaderBytecode = g_FacePS, .BytecodeLength = sizeof(g_FacePS)},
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
    .InputLayout = {.pInputElementDescs = _elements.data(), .NumElements = static_cast<UINT>(_elements.size())},
    .IBStripCutValue = D3D12_INDEX_BUFFER_STRIP_CUT_VALUE_DISABLED,
    .PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE,
    .NumRenderTargets = 1,
    .RTVFormats = {GraphicsDevice::RENDER_TARGET_FORMAT},
    .DSVFormat = GraphicsDevice::DEPTH_FORMAT,
    .SampleDesc = GraphicsDevice::PICTURE_SAMPLING,
  };

  ComPtr<ID3D12PipelineState> pipelineState;
  RequireSuccess(_device->CreateGraphicsPipelineState(&pipelineDesc, IID_PPV_ARGS(&pipelineState)),
                 "The face pipeline's state could not be created.");
  return pipelineState;
}

} // namespace

FaceMesh::FaceMesh(GraphicsDevice& _graphics, const IndexedMesh& _mesh)
  : m_bounds(BoundsOf(std::span<const XMFLOAT3>(_mesh.positions))),
    m_triangleCount(static_cast<std::uint32_t>(_mesh.faces.size()))
{
  // A buffer of no bytes cannot be created, and a mesh of no triangles draws nothing. Neither does one
  // whose parts do not fit one another.
  if (_mesh.positions.empty() || _mesh.faces.empty() || _mesh.indices.size() != _mesh.faces.size() * CORNERS_PER_TRIANGLE)
  {
    m_triangleCount = 0;
    return;
  }
  const std::span<const XMFLOAT3> places(_mesh.positions);
  m_places = _graphics.CreateStaticBuffer(std::as_bytes(places));
  m_placesView = {.BufferLocation = m_places->GetGPUVirtualAddress(),
                  .SizeInBytes = static_cast<UINT>(places.size_bytes()),
                  .StrideInBytes = sizeof(XMFLOAT3)};
  m_bytes = places.size_bytes();

  if (_mesh.positions.size() <= MOST_PLACES_IN_TWO_BYTES)
  {
    std::vector<std::uint16_t> narrow;
    narrow.reserve(_mesh.indices.size());
    for (const std::uint32_t index : _mesh.indices)
    {
      narrow.push_back(static_cast<std::uint16_t>(index));
    }
    const std::span<const std::uint16_t> indices(narrow);
    m_indices = _graphics.CreateStaticBuffer(std::as_bytes(indices));
    m_indicesView = {.BufferLocation = m_indices->GetGPUVirtualAddress(),
                     .SizeInBytes = static_cast<UINT>(indices.size_bytes()),
                     .Format = DXGI_FORMAT_R16_UINT};
  }
  else
  {
    const std::span<const std::uint32_t> indices(_mesh.indices);
    m_indices = _graphics.CreateStaticBuffer(std::as_bytes(indices));
    m_indicesView = {.BufferLocation = m_indices->GetGPUVirtualAddress(),
                     .SizeInBytes = static_cast<UINT>(indices.size_bytes()),
                     .Format = DXGI_FORMAT_R32_UINT};
  }
  m_bytes += m_indicesView.SizeInBytes;

  const std::span<const MeshFace> faces(_mesh.faces);
  m_faces = _graphics.CreateStaticBuffer(std::as_bytes(faces));
  m_bytes += faces.size_bytes();
}

FaceCopies::FaceCopies(GraphicsDevice& _graphics, std::span<const MeshCopy> _copies)
  : m_count(static_cast<std::uint32_t>(_copies.size()))
{
  // A buffer of no bytes cannot be created, and no copies draw nothing.
  if (_copies.empty())
  {
    return;
  }
  m_buffer = _graphics.CreateStaticBuffer(std::as_bytes(_copies));
  m_view = {.BufferLocation = m_buffer->GetGPUVirtualAddress(),
            .SizeInBytes = static_cast<UINT>(_copies.size_bytes()),
            .StrideInBytes = sizeof(MeshCopy)};
}

MovingCopies::MovingCopies(GraphicsDevice& _graphics, std::uint32_t _mostCopies)
  : m_mostCopies(_mostCopies)
{
  // A buffer of no bytes cannot be created, and no copies draw nothing.
  if (_mostCopies == 0)
  {
    return;
  }
  // The copies change every frame, so they live where the CPU can write them.
  const D3D12_HEAP_PROPERTIES heap{.Type = D3D12_HEAP_TYPE_UPLOAD,
                                   .CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_UNKNOWN,
                                   .MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN,
                                   .CreationNodeMask = 1,
                                   .VisibleNodeMask = 1};
  const D3D12_RESOURCE_DESC bufferDesc{.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER,
                                       .Alignment = 0,
                                       .Width = Bytes(),
                                       .Height = 1,
                                       .DepthOrArraySize = 1,
                                       .MipLevels = 1,
                                       .Format = DXGI_FORMAT_UNKNOWN,
                                       .SampleDesc = {.Count = 1, .Quality = 0},
                                       .Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR,
                                       .Flags = D3D12_RESOURCE_FLAG_NONE};
  RequireSuccess(_graphics.Device()->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &bufferDesc, D3D12_RESOURCE_STATE_GENERIC_READ,
                                                             nullptr, IID_PPV_ARGS(&m_buffer)),
                 "The buffer of copies that move could not be created.");
  const D3D12_RANGE nothingRead{.Begin = 0, .End = 0};
  void* mapped = nullptr;
  RequireSuccess(m_buffer->Map(0, &nothingRead, &mapped), "The buffer of copies that move could not be mapped.");
  m_mapped = static_cast<std::byte*>(mapped);
}

void MovingCopies::Set(std::uint32_t _frameIndex, std::span<const MeshCopy> _copies) noexcept
{
  const std::span<const MeshCopy> kept = _copies.first(std::min<std::size_t>(_copies.size(), m_mostCopies));
  if (m_mapped == nullptr || kept.empty())
  {
    m_view = {};
    return;
  }
  const std::uint64_t slotBytes = std::uint64_t{m_mostCopies} * sizeof(MeshCopy) * (_frameIndex % GraphicsDevice::FRAME_COUNT);
  std::memcpy(m_mapped + slotBytes, kept.data(), kept.size_bytes());
  m_view = {.BufferLocation = m_buffer->GetGPUVirtualAddress() + slotBytes,
            .SizeInBytes = static_cast<UINT>(kept.size_bytes()),
            .StrideInBytes = sizeof(MeshCopy)};
}

FacePipeline::FacePipeline(GraphicsDevice& _graphics, const ShadowMaps& _shadows, std::span<const DdsImage> _tiles)
  : m_rootSignature(CreateRootSignature(_graphics.Device())),
    m_pipelineState(CreatePipelineState(_graphics.Device(), m_rootSignature.Get(), g_FaceVS, MESH_ELEMENTS)),
    m_copiesState(CreatePipelineState(_graphics.Device(), m_rootSignature.Get(), g_FaceCopiesVS, COPIES_ELEMENTS))
{
  const DdsImage plain = PlainTile();
  const std::span<const DdsImage> tiles = _tiles.empty() ? std::span<const DdsImage>(&plain, 1) : _tiles;
  m_tiles = _graphics.CreateStaticTextureArray(tiles);

  ID3D12Device* const device = _graphics.Device();
  const D3D12_DESCRIPTOR_HEAP_DESC heapDesc{.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,
                                            .NumDescriptors = SHADOW_MAP_COUNT + 1,
                                            .Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE,
                                            .NodeMask = 0};
  RequireSuccess(device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&m_heap)),
                 "The face pipeline's descriptor heap could not be created.");
  D3D12_CPU_DESCRIPTOR_HANDLE view = m_heap->GetCPUDescriptorHandleForHeapStart();
  _shadows.Show(device, view);
  view.ptr += static_cast<SIZE_T>(SHADOW_MAP_COUNT) * device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
  ShowLayers(device, m_tiles.Get(), tiles, view);
}

void FacePipeline::Begin(ID3D12GraphicsCommandList* _commandList, std::uint32_t _frameIndex, const FlatPipeline& _light) const
{
  _commandList->SetPipelineState(m_pipelineState.Get());
  _commandList->SetGraphicsRootSignature(m_rootSignature.Get());
  _commandList->SetGraphicsRootConstantBufferView(FRAME_PARAMETER, _light.FrameConstantsOnGpu(_frameIndex));
  ID3D12DescriptorHeap* const heaps[] = {m_heap.Get()};
  _commandList->SetDescriptorHeaps(1, heaps);
  _commandList->SetGraphicsRootDescriptorTable(TEXTURES_PARAMETER, m_heap->GetGPUDescriptorHandleForHeapStart());
  _commandList->SetGraphicsRootShaderResourceView(GROUND_LIGHT_PARAMETER, _light.GroundLightSamples());
  _commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
}

void FaceMesh::DrawPlaces(ID3D12GraphicsCommandList* _commandList) const
{
  if (m_triangleCount == 0)
  {
    return;
  }
  _commandList->IASetVertexBuffers(0, 1, &m_placesView);
  _commandList->IASetIndexBuffer(&m_indicesView);
  _commandList->DrawIndexedInstanced(m_triangleCount * CORNERS_PER_TRIANGLE, 1, 0, 0, 0);
}

void FaceMesh::DrawPlaces(ID3D12GraphicsCommandList* _commandList, const FaceCopies& _copies) const
{
  DrawCopies(_commandList, _copies.m_view, _copies.m_count);
}

void FaceMesh::DrawPlaces(ID3D12GraphicsCommandList* _commandList, const MovingCopies& _copies) const
{
  DrawCopies(_commandList, _copies.m_view, _copies.Count());
}

void FaceMesh::DrawCopies(ID3D12GraphicsCommandList* _commandList, const D3D12_VERTEX_BUFFER_VIEW& _copies, std::uint32_t _count) const
{
  if (m_triangleCount == 0 || _count == 0)
  {
    return;
  }
  _commandList->IASetVertexBuffers(0, 1, &m_placesView);
  _commandList->IASetVertexBuffers(1, 1, &_copies);
  _commandList->IASetIndexBuffer(&m_indicesView);
  _commandList->DrawIndexedInstanced(m_triangleCount * CORNERS_PER_TRIANGLE, _count, 0, 0, 0);
}

void FacePipeline::Draw(ID3D12GraphicsCommandList* _commandList, const FaceMesh& _mesh, const FaceCopies& _copies) const
{
  if (_mesh.m_triangleCount == 0 || _copies.m_count == 0)
  {
    return;
  }
  // The copies say where they stand, so the mesh's own matrix moves nothing: the pixel stage still turns by it.
  _commandList->SetPipelineState(m_copiesState.Get());
  _commandList->SetGraphicsRoot32BitConstants(WORLD_PARAMETER, WORLD_MATRIX_VALUES, &NO_MOVE, 0);
  _commandList->SetGraphicsRootShaderResourceView(FACES_PARAMETER, _mesh.m_faces->GetGPUVirtualAddress());
  // A triangle's number starts again with every copy, so it is the number of its record in each of them.
  _mesh.DrawPlaces(_commandList, _copies);
}

void FacePipeline::Draw(ID3D12GraphicsCommandList* _commandList, const FaceMesh& _mesh, const MovingCopies& _copies) const
{
  if (_mesh.m_triangleCount == 0 || _copies.Count() == 0)
  {
    return;
  }
  _commandList->SetPipelineState(m_copiesState.Get());
  _commandList->SetGraphicsRoot32BitConstants(WORLD_PARAMETER, WORLD_MATRIX_VALUES, &NO_MOVE, 0);
  _commandList->SetGraphicsRootShaderResourceView(FACES_PARAMETER, _mesh.m_faces->GetGPUVirtualAddress());
  _mesh.DrawPlaces(_commandList, _copies);
}

void FacePipeline::Draw(ID3D12GraphicsCommandList* _commandList, const FaceMesh& _mesh, const XMFLOAT4X4& _world) const
{
  if (_mesh.m_triangleCount == 0)
  {
    return;
  }
  _commandList->SetPipelineState(m_pipelineState.Get());
  _commandList->SetGraphicsRoot32BitConstants(WORLD_PARAMETER, WORLD_MATRIX_VALUES, &_world, 0);
  _commandList->SetGraphicsRootShaderResourceView(FACES_PARAMETER, _mesh.m_faces->GetGPUVirtualAddress());
  _commandList->IASetVertexBuffers(0, 1, &_mesh.m_placesView);
  _commandList->IASetIndexBuffer(&_mesh.m_indicesView);
  // One draw for the whole mesh, so a triangle's number is the number of its record.
  _commandList->DrawIndexedInstanced(_mesh.m_triangleCount * CORNERS_PER_TRIANGLE, 1, 0, 0, 0);
}

} // namespace Neuron
