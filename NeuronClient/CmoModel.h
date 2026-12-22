#pragma once

#include <DirectXMath.h>

#include "BoneTransform.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Neuron
{

// A Visual Studio .cmo mesh file as the engine keeps it in memory (ADR-019). The file is somebody else's
// bytes, so reading it trusts nothing: every count is held against the bytes that are left, and every
// index against the thing it indexes, before anything is kept. A model that comes back from `ParseCmo`
// can be indexed by its own numbers without another check.

/// Why a .cmo file was refused.
enum class CmoFault : std::uint8_t
{
  None,
  CannotOpen,          // the file could not be read from disk
  Truncated,           // the bytes end before the file says they do
  TrailingBytes,       // there are bytes after the last mesh
  SubMeshOutOfRange,   // a part names a buffer, a material or a run of indices that is not there
  IndexOutOfRange,     // an index points past the vertices of its part
  SkinningMismatch,    // the skin weights do not pair up with the vertices, or there is no skeleton for them
  BoneIndexOutOfRange, // a vertex or a key names a bone that is not there
  BadHierarchy,        // a bone's parent is not a bone, or the parents run in a circle
  BadTransform,        // a matrix holds something that is not a number, or flattens an axis
  BadClip,             // a clip's times are not numbers, or run backward
  BadWeights           // a skin weight is not a number from 0 to 1
};

/// The colors of one material. They are authored as sRGB, with alpha last.
struct CmoMaterial
{
  std::wstring name;
  std::array<float, 4> ambient{};
  std::array<float, 4> diffuse{};
  std::array<float, 4> specular{};
  float specularPower = 1.0f;
  std::array<float, 4> emissive{};
};

/// A run of triangles drawn with one material.
struct CmoSubMesh
{
  std::uint32_t materialIndex = 0;
  std::uint32_t indexBufferIndex = 0;
  std::uint32_t vertexBufferIndex = 0;
  std::uint32_t startIndex = 0; // a multiple of three
  std::uint32_t triangleCount = 0;
};

/// What the engine keeps of a vertex. The file also carries a tangent, a color and a texture coordinate,
/// which nothing here draws with (ADR-012: no textures).
struct CmoVertex
{
  DirectX::XMFLOAT3 position{}; // in meters
  DirectX::XMFLOAT3 normal{};   // length one
};

/// The bones that move one vertex. An unused slot is bone 0 at weight 0.
struct CmoSkinWeights
{
  std::array<std::uint32_t, 4> bones{};
  std::array<float, 4> weights{};
};

struct CmoBone
{
  std::wstring name;
  std::int32_t parent = -1;        // -1 for a bone with no parent
  DirectX::XMFLOAT4X4 inverseBind; // from the model to the bone, in the pose the mesh was made in
  BoneTransform local;             // from the bone to its parent, in that pose
};

struct CmoKey
{
  float seconds = 0.0f;
  BoneTransform transform; // from the bone to its parent at that moment
};

struct CmoClip
{
  std::wstring name;
  float startSeconds = 0.0f;
  float endSeconds = 0.0f;
  std::vector<std::vector<CmoKey>> tracks; // one for each bone, in order of time; empty where the clip leaves a bone alone
};

struct CmoMesh
{
  std::wstring name;
  std::vector<CmoMaterial> materials;
  std::vector<CmoSubMesh> subMeshes;
  std::vector<std::vector<std::uint16_t>> indexBuffers;
  std::vector<std::vector<CmoVertex>> vertexBuffers;
  std::vector<std::vector<CmoSkinWeights>> skinning; // empty, or one for each vertex buffer and as long
  DirectX::XMFLOAT3 boundsMin{};                     // of the pose the mesh was made in
  DirectX::XMFLOAT3 boundsMax{};
  std::vector<CmoBone> bones;
  std::vector<std::uint32_t> boneOrder; // every bone once, each after its parent
  std::vector<CmoClip> clips;
};

struct CmoModel
{
  std::vector<CmoMesh> meshes;
};

/// Read a model from the bytes of a .cmo file. On any fault `_outModel` is left empty.
[[nodiscard]] CmoFault ParseCmo(std::span<const std::byte> _bytes, CmoModel& _outModel);

/// Read a model from a .cmo file on disk.
[[nodiscard]] CmoFault LoadCmo(const std::filesystem::path& _path, CmoModel& _outModel);

/// Turn a mesh authored right-handed into the left-handed world (ADR-007) by mirroring it across X.
/// What faced +Z still faces +Z, its left and right change places, and a triangle is then seen from the
/// side on which its corners run clockwise, as the pipelines expect.
void MirrorX(CmoMesh& _mesh) noexcept;

/// The index of the bone with this name, or -1.
[[nodiscard]] std::int32_t FindBone(const CmoMesh& _mesh, std::wstring_view _name) noexcept;

/// The clip with this name, or null.
[[nodiscard]] const CmoClip* FindClip(const CmoMesh& _mesh, std::wstring_view _name) noexcept;

} // namespace Neuron
