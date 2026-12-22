#pragma once

#include <DirectXMath.h>

#include "CmoModel.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace Neuron
{

/// The most bones one skinned mesh may have. The skinned pipeline's shader declares a palette this long.
inline constexpr std::size_t MAX_SKIN_BONES = 32;

/// One corner of a skinned mesh as the GPU reads it (ADR-019). It is moved by up to four bones.
struct SkinnedVertex
{
  DirectX::XMFLOAT3 position{};        // in meters, in the pose the mesh was made in
  DirectX::XMFLOAT3 normal{};          // length one
  std::array<std::uint8_t, 4> bones{}; // each below MAX_SKIN_BONES; an unused slot is bone 0
  std::array<float, 4> weights{};      // they add up to one
};

// The pipeline's input layout names these offsets, so the layout of this struct is load-bearing.
static_assert(sizeof(SkinnedVertex) == 44);

/// How one part of a skinned mesh answers light, as the pixel shader reads it. Colors are sRGB.
struct SkinnedMaterial
{
  DirectX::XMFLOAT3 diffuse{};
  float specularPower = 1.0f;
  DirectX::XMFLOAT3 specular{};
  float unused0 = 0.0f;
  DirectX::XMFLOAT3 emissive{};
  float unused1 = 0.0f;
};

static_assert(sizeof(SkinnedMaterial) == 48);

/// A run of indices drawn with one material.
struct SkinnedPart
{
  std::uint32_t firstIndex = 0;
  std::uint32_t indexCount = 0;
  SkinnedMaterial material;
};

/// A skinned mesh ready for the GPU: one list of vertices, one of indices, and the parts that share them.
struct SkinnedMeshData
{
  std::vector<SkinnedVertex> vertices;
  std::vector<std::uint16_t> indices; // three to a triangle, clockwise seen from the front
  std::vector<SkinnedPart> parts;
  std::uint32_t boneCount = 0; // how long a palette this mesh is drawn with; at least one
};

/// Lay a mesh out for the skinned pipeline. A mesh without a skeleton hangs whole from one bone, so a
/// palette of one matrix places it. False, leaving `_outData` empty, for a mesh with more bones than
/// MAX_SKIN_BONES or more vertices than a 16-bit index reaches.
[[nodiscard]] bool MakeSkinnedMeshData(const CmoMesh& _mesh, SkinnedMeshData& _outData);

} // namespace Neuron
