#pragma once

#include <DirectXMath.h>

#include "BoneTransform.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <string_view>
#include <vector>

namespace NeuronClientTests
{

/// The bytes of a small .cmo file, and where in them the values are that a test wants to spoil.
///
/// It holds one mesh: a square of two triangles in the plane z = 0, from x = 1 to 2 and y = 0 to 1,
/// facing -Z as the file's right-handed, counter-clockwise convention has it. Two bones, `Root` at the
/// origin and `Tip` one meter above it, each carrying the two corners at its own height. One material,
/// and one clip, `Wave`, a second long, that turns `Tip` a quarter turn about Z and leaves `Root` alone.
struct TestCmo
{
  struct Desc
  {
    bool skeleton = true;
    bool skinning = true;
  };

  std::vector<std::byte> bytes;
  std::size_t subMeshMaterialAt = 0;
  std::size_t subMeshStartIndexAt = 0;
  std::size_t subMeshTriangleCountAt = 0;
  std::size_t firstIndexAt = 0;
  std::size_t firstPositionAt = 0;
  std::size_t skinningBufferCountAt = 0;
  std::size_t firstSkinBoneAt = 0;
  std::size_t firstSkinWeightAt = 0;
  std::size_t rootParentAt = 0;
  std::size_t tipParentAt = 0;
  std::size_t tipLocalMatrixAt = 0;
  std::size_t clipStartAt = 0;
  std::size_t firstKeyBoneAt = 0;
  std::size_t firstKeyTimeAt = 0;
  std::size_t firstKeyMatrixAt = 0;

  template <typename T> void Put(const T& _value)
  {
    const auto* const first = reinterpret_cast<const std::byte*>(&_value);
    bytes.insert(bytes.end(), first, first + sizeof(T));
  }
  template <typename T> void Patch(std::size_t _at, const T& _value)
  {
    std::memcpy(bytes.data() + _at, &_value, sizeof(T));
  }
  void PutFloats(std::size_t _count, float _value)
  {
    for (std::size_t index = 0; index < _count; ++index)
    {
      Put(_value);
    }
  }
  void PutString(std::wstring_view _text)
  {
    Put(static_cast<std::uint32_t>(_text.size() + 1));
    for (const wchar_t unit : _text)
    {
      Put(static_cast<std::uint16_t>(unit));
    }
    Put(std::uint16_t{0});
  }
  void XM_CALLCONV PutMatrix(DirectX::FXMMATRIX _matrix)
  {
    DirectX::XMFLOAT4X4 stored;
    DirectX::XMStoreFloat4x4(&stored, _matrix);
    for (const auto& row : stored.m)
    {
      for (const float value : row)
      {
        Put(value);
      }
    }
  }
  void PutVertex(float _x, float _y)
  {
    Put(_x);
    Put(_y);
    Put(0.0f);
    Put(0.0f); // the normal: toward -Z
    Put(0.0f);
    Put(-1.0f);
    PutFloats(4, 0.0f); // tangent
    Put(std::uint32_t{0xFFFFFFFFU});
    PutFloats(2, 0.0f); // texture coordinate
  }
  void PutSkin(std::uint32_t _bone)
  {
    Put(_bone);
    Put(std::uint32_t{0});
    Put(std::uint32_t{0});
    Put(std::uint32_t{0});
    Put(1.0f);
    PutFloats(3, 0.0f);
  }
};

[[nodiscard]] inline DirectX::XMMATRIX XM_CALLCONV Translation(float _x, float _y, float _z)
{
  return DirectX::XMMatrixTranslation(_x, _y, _z);
}

/// A quarter turn about +Z that takes +X to +Y, in the file's own right-handed space.
inline constexpr DirectX::XMFLOAT4 QUARTER_TURN_ABOUT_Z{0.0f, 0.0f, 0.70710678f, 0.70710678f};

[[nodiscard]] inline TestCmo MakeTestCmo(const TestCmo::Desc& _desc = {})
{
  TestCmo cmo;
  cmo.Put(std::uint32_t{1}); // meshes
  cmo.PutString(L"Square");

  cmo.Put(std::uint32_t{1}); // materials
  cmo.PutString(L"Paint");
  cmo.PutFloats(4, 0.1f); // ambient
  cmo.Put(0.2f);          // diffuse
  cmo.Put(0.4f);
  cmo.Put(0.6f);
  cmo.Put(1.0f);
  cmo.PutFloats(4, 0.5f);                     // specular
  cmo.Put(32.0f);                             // its power
  cmo.PutFloats(4, 0.25f);                    // emissive
  cmo.PutMatrix(DirectX::XMMatrixIdentity()); // texture transform
  cmo.PutString(L"Phong.dgsl");
  for (int texture = 0; texture < 8; ++texture)
  {
    cmo.Put(std::uint32_t{0}); // an empty string
  }

  cmo.Put(static_cast<std::uint8_t>(_desc.skeleton ? 1 : 0));

  cmo.Put(std::uint32_t{1}); // parts
  cmo.subMeshMaterialAt = cmo.bytes.size();
  cmo.Put(std::uint32_t{0}); // material
  cmo.Put(std::uint32_t{0}); // index buffer
  cmo.Put(std::uint32_t{0}); // vertex buffer
  cmo.subMeshStartIndexAt = cmo.bytes.size();
  cmo.Put(std::uint32_t{0});
  cmo.subMeshTriangleCountAt = cmo.bytes.size();
  cmo.Put(std::uint32_t{2});

  cmo.Put(std::uint32_t{1}); // index buffers
  cmo.Put(std::uint32_t{6});
  cmo.firstIndexAt = cmo.bytes.size();
  // Counter-clockwise seen from -Z, with +Y up: there +X runs to the left.
  for (const std::uint16_t index : std::initializer_list<std::uint16_t>{0, 3, 2, 0, 2, 1})
  {
    cmo.Put(index);
  }

  cmo.Put(std::uint32_t{1}); // vertex buffers
  cmo.Put(std::uint32_t{4});
  cmo.firstPositionAt = cmo.bytes.size();
  cmo.PutVertex(1.0f, 0.0f);
  cmo.PutVertex(2.0f, 0.0f);
  cmo.PutVertex(2.0f, 1.0f);
  cmo.PutVertex(1.0f, 1.0f);

  cmo.skinningBufferCountAt = cmo.bytes.size();
  cmo.Put(static_cast<std::uint32_t>(_desc.skinning ? 1 : 0));
  if (_desc.skinning)
  {
    cmo.Put(std::uint32_t{4});
    cmo.firstSkinBoneAt = cmo.bytes.size();
    cmo.firstSkinWeightAt = cmo.bytes.size() + 4 * sizeof(std::uint32_t);
    cmo.PutSkin(0);
    cmo.PutSkin(0);
    cmo.PutSkin(1);
    cmo.PutSkin(1);
  }

  cmo.Put(1.5f); // bounding sphere
  cmo.Put(0.5f);
  cmo.Put(0.0f);
  cmo.Put(0.8f);
  cmo.Put(1.0f); // box minimum
  cmo.Put(0.0f);
  cmo.Put(0.0f);
  cmo.Put(2.0f); // box maximum
  cmo.Put(1.0f);
  cmo.Put(0.0f);

  if (_desc.skeleton)
  {
    cmo.Put(std::uint32_t{2}); // bones
    cmo.PutString(L"Root");
    cmo.rootParentAt = cmo.bytes.size();
    cmo.Put(std::int32_t{-1});
    cmo.PutMatrix(DirectX::XMMatrixIdentity());
    cmo.PutMatrix(DirectX::XMMatrixIdentity());
    cmo.PutMatrix(DirectX::XMMatrixIdentity());
    cmo.PutString(L"Tip");
    cmo.tipParentAt = cmo.bytes.size();
    cmo.Put(std::int32_t{0});
    cmo.PutMatrix(Translation(0.0f, -1.0f, 0.0f));
    cmo.PutMatrix(Translation(0.0f, 1.0f, 0.0f));
    cmo.tipLocalMatrixAt = cmo.bytes.size();
    cmo.PutMatrix(Translation(0.0f, 1.0f, 0.0f));

    cmo.Put(std::uint32_t{1}); // clips
    cmo.PutString(L"Wave");
    cmo.clipStartAt = cmo.bytes.size();
    cmo.Put(0.0f);
    cmo.Put(1.0f);
    cmo.Put(std::uint32_t{2}); // keys, the later one first: a reader has to put them in order
    cmo.firstKeyBoneAt = cmo.bytes.size();
    cmo.Put(std::uint32_t{1});
    cmo.firstKeyTimeAt = cmo.bytes.size();
    cmo.Put(1.0f);
    cmo.firstKeyMatrixAt = cmo.bytes.size();
    cmo.PutMatrix(Neuron::ToMatrix({.translation = {0.0f, 1.0f, 0.0f}, .rotation = QUARTER_TURN_ABOUT_Z}));
    cmo.Put(std::uint32_t{1});
    cmo.Put(0.0f);
    cmo.PutMatrix(Translation(0.0f, 1.0f, 0.0f));
  }
  return cmo;
}

} // namespace NeuronClientTests
