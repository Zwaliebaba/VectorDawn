#include "pch.h"

#include "TilePipeline.h"

#include "GraphicsFault.h"

#include "CompiledShader/TilePS.h"
#include "CompiledShader/TileVS.h"

#include <iterator>
#include <stdexcept>

using namespace DirectX;

using Microsoft::WRL::ComPtr;

namespace Neuron
{

namespace
{

// What the shaders declare as `cbuffer Tile`, field for field.
struct TileConstants
{
  XMFLOAT2 first;
  std::uint32_t firstFace;
  std::uint32_t unused;
};

constexpr UINT FRAME_PARAMETER = 0;
constexpr UINT TILE_PARAMETER = 1;
constexpr UINT SHADOW_MAPS_PARAMETER = 2;
constexpr UINT GROUND_LIGHT_PARAMETER = 3;
constexpr UINT FACES_PARAMETER = 4;
constexpr UINT TILE_VALUES = 4;
static_assert(sizeof(TileConstants) == TILE_VALUES * sizeof(std::uint32_t));

constexpr UINT PLACES_SLOT = 0;
constexpr UINT HEIGHTS_SLOT = 1;
constexpr UINT CORNERS_PER_TRIANGLE = 3;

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
  // and of the tile's own: where it is and which records this draw starts at, as values in the signature
  // itself, and its records for the pixel stage.
  D3D12_ROOT_PARAMETER parameters[5] = {};
  parameters[FRAME_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
  parameters[FRAME_PARAMETER].Descriptor.ShaderRegister = 0;
  parameters[FRAME_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
  parameters[TILE_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
  parameters[TILE_PARAMETER].Constants.ShaderRegister = 1;
  parameters[TILE_PARAMETER].Constants.Num32BitValues = TILE_VALUES;
  parameters[TILE_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
  parameters[SHADOW_MAPS_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
  parameters[SHADOW_MAPS_PARAMETER].DescriptorTable.NumDescriptorRanges = 1;
  parameters[SHADOW_MAPS_PARAMETER].DescriptorTable.pDescriptorRanges = &ShadowMaps::MAPS_RANGE;
  parameters[SHADOW_MAPS_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
  parameters[GROUND_LIGHT_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
  parameters[GROUND_LIGHT_PARAMETER].Descriptor.ShaderRegister = 2;
  parameters[GROUND_LIGHT_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
  parameters[FACES_PARAMETER].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
  parameters[FACES_PARAMETER].Descriptor.ShaderRegister = 3;
  parameters[FACES_PARAMETER].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

  const D3D12_ROOT_SIGNATURE_DESC signatureDesc{.NumParameters = static_cast<UINT>(std::size(parameters)),
                                                .pParameters = parameters,
                                                .NumStaticSamplers = 1,
                                                .pStaticSamplers = &ShadowMaps::SAMPLER,
                                                .Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT};
  ComPtr<ID3DBlob> serialized;
  ComPtr<ID3DBlob> errors;
  RequireSuccess(D3D12SerializeRootSignature(&signatureDesc, D3D_ROOT_SIGNATURE_VERSION_1_0, &serialized, &errors),
                 "The tile pipeline's root signature could not be serialized.");

  ComPtr<ID3D12RootSignature> rootSignature;
  RequireSuccess(_device->CreateRootSignature(0, serialized->GetBufferPointer(), serialized->GetBufferSize(), IID_PPV_ARGS(&rootSignature)),
                 "The tile pipeline's root signature could not be created.");
  return rootSignature;
}

[[nodiscard]] ComPtr<ID3D12PipelineState> CreatePipelineState(ID3D12Device* _device, ID3D12RootSignature* _rootSignature)
{
  // Where a vertex is within its tile comes from one buffer, the same for every tile, and its height from the tile's own.
  const D3D12_INPUT_ELEMENT_DESC inputElements[] = {
    {"PLACE", 0, DXGI_FORMAT_R32G32_FLOAT, PLACES_SLOT, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    {"HEIGHT", 0, DXGI_FORMAT_R32_FLOAT, HEIGHTS_SLOT, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
  };

  // Every state is spelled out. Several of these enumerations have no zero value, so a field left to
  // default would hold a value that names nothing.
  const D3D12_GRAPHICS_PIPELINE_STATE_DESC pipelineDesc{
    .pRootSignature = _rootSignature,
    .VS = {.pShaderBytecode = g_TileVS, .BytecodeLength = sizeof(g_TileVS)},
    .PS = {.pShaderBytecode = g_TilePS, .BytecodeLength = sizeof(g_TilePS)},
    .BlendState = {.AlphaToCoverageEnable = FALSE,
                   .IndependentBlendEnable = FALSE,
                   .RenderTarget = {OPAQUE_TARGET, OPAQUE_TARGET, OPAQUE_TARGET, OPAQUE_TARGET, OPAQUE_TARGET, OPAQUE_TARGET, OPAQUE_TARGET,
                                    OPAQUE_TARGET}},
    .SampleMask = 0xFFFFFFFFU, // every sample; there is one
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
    .SampleDesc = {.Count = 1, .Quality = 0},
  };

  ComPtr<ID3D12PipelineState> pipelineState;
  RequireSuccess(_device->CreateGraphicsPipelineState(&pipelineDesc, IID_PPV_ARGS(&pipelineState)),
                 "The tile pipeline's state could not be created.");
  return pipelineState;
}

} // namespace

TilePipeline::TilePipeline(GraphicsDevice& _graphics, std::span<const XMFLOAT2> _places, std::span<const std::uint16_t> _indices)
  : m_rootSignature(CreateRootSignature(_graphics.Device())),
    m_pipelineState(CreatePipelineState(_graphics.Device(), m_rootSignature.Get())),
    m_vertexCount(static_cast<std::uint32_t>(_places.size())),
    m_triangleCount(static_cast<std::uint32_t>(_indices.size() / CORNERS_PER_TRIANGLE))
{
  if (_places.empty() || _indices.empty() || _indices.size() % CORNERS_PER_TRIANGLE != 0)
  {
    throw std::invalid_argument("A tile needs vertices, and three corners for each of its triangles.");
  }
  m_places = _graphics.CreateStaticBuffer(std::as_bytes(_places));
  m_placesView = {.BufferLocation = m_places->GetGPUVirtualAddress(),
                  .SizeInBytes = static_cast<UINT>(_places.size_bytes()),
                  .StrideInBytes = sizeof(XMFLOAT2)};
  m_indices = _graphics.CreateStaticBuffer(std::as_bytes(_indices));
  m_indicesView = {.BufferLocation = m_indices->GetGPUVirtualAddress(),
                   .SizeInBytes = static_cast<UINT>(_indices.size_bytes()),
                   .Format = DXGI_FORMAT_R16_UINT};
}

TilePipeline::Tile TilePipeline::MakeTile(GraphicsDevice& _graphics, std::span<const float> _heightsMeters,
                                          std::span<const std::byte> _faces) const
{
  // The GPU reads a height for every vertex and a record for every triangle, whatever it was given.
  if (_heightsMeters.size() != m_vertexCount || _faces.size() != std::size_t{m_triangleCount} * FACE_BYTES)
  {
    throw std::invalid_argument("A tile needs a height for each vertex and a record for each triangle.");
  }
  Tile tile;
  tile.heights = _graphics.CreateStaticBuffer(std::as_bytes(_heightsMeters));
  tile.heightsView = {.BufferLocation = tile.heights->GetGPUVirtualAddress(),
                      .SizeInBytes = static_cast<UINT>(_heightsMeters.size_bytes()),
                      .StrideInBytes = sizeof(float)};
  tile.faces = _graphics.CreateStaticBuffer(_faces);
  return tile;
}

void TilePipeline::Begin(ID3D12GraphicsCommandList* _commandList, std::uint32_t _frameIndex, const FlatPipeline& _light,
                         const ShadowMaps& _shadows) const
{
  _commandList->SetPipelineState(m_pipelineState.Get());
  _commandList->SetGraphicsRootSignature(m_rootSignature.Get());
  _commandList->SetGraphicsRootConstantBufferView(FRAME_PARAMETER, _light.FrameConstantsOnGpu(_frameIndex));
  _shadows.Bind(_commandList, SHADOW_MAPS_PARAMETER);
  _commandList->SetGraphicsRootShaderResourceView(GROUND_LIGHT_PARAMETER, _light.GroundLightSamples());
  _commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  _commandList->IASetVertexBuffers(PLACES_SLOT, 1, &m_placesView);
  _commandList->IASetIndexBuffer(&m_indicesView);
}

void TilePipeline::Draw(ID3D12GraphicsCommandList* _commandList, const Tile& _tile, const DrawDesc& _draw) const
{
  // A triangle's number starts at zero in every draw, so the draw says which record that is.
  const TileConstants constants{.first = _draw.firstMeters, .firstFace = _draw.firstTriangle, .unused = 0};
  _commandList->SetGraphicsRoot32BitConstants(TILE_PARAMETER, TILE_VALUES, &constants, 0);
  _commandList->SetGraphicsRootShaderResourceView(FACES_PARAMETER, _tile.faces->GetGPUVirtualAddress());
  _commandList->IASetVertexBuffers(HEIGHTS_SLOT, 1, &_tile.heightsView);
  _commandList->DrawIndexedInstanced(_draw.triangleCount * CORNERS_PER_TRIANGLE, 1, _draw.firstTriangle * CORNERS_PER_TRIANGLE, 0, 0);
}

} // namespace Neuron
