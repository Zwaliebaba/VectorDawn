#include "pch.h"

#include "IndexedMesh.h"
#include "MeshVertex.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <random>
#include <vector>

using namespace DirectX;
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace NeuronClientTests
{

namespace
{

// A random sequence that is the same every time, so that a failure can be had again.
[[nodiscard]] std::mt19937 SameEveryTime(std::uint32_t _seed)
{
  return std::mt19937(_seed);
}

// A square of two triangles in the ground, facing up, with one color.
[[nodiscard]] std::vector<Neuron::MeshVertex> Square(float _x, float _z, std::uint32_t _color)
{
  const XMFLOAT3 up{0.0f, 1.0f, 0.0f};
  const XMFLOAT3 nearLeft{_x, 0.0f, _z};
  const XMFLOAT3 nearRight{_x + 1.0f, 0.0f, _z};
  const XMFLOAT3 farLeft{_x, 0.0f, _z + 1.0f};
  const XMFLOAT3 farRight{_x + 1.0f, 0.0f, _z + 1.0f};
  return {{nearLeft, up, _color}, {farLeft, up, _color},  {farRight, up, _color},
          {nearLeft, up, _color}, {farRight, up, _color}, {nearRight, up, _color}};
}

} // namespace

TEST_CLASS(IndexedMeshTests)
{
public:
  TEST_METHOD(CornersAtOnePlaceBecomeOne)
  {
    // Two squares side by side: twelve vertices, six places, four faces.
    std::vector<Neuron::MeshVertex> vertices = Square(0.0f, 0.0f, Neuron::PackColor(200, 10, 10));
    const std::vector<Neuron::MeshVertex> second = Square(1.0f, 0.0f, Neuron::PackColor(10, 200, 10));
    vertices.insert(vertices.end(), second.begin(), second.end());
    const Neuron::IndexedMesh mesh = Neuron::MakeIndexedMesh(vertices);
    Assert::AreEqual(std::size_t{6}, mesh.positions.size());
    Assert::AreEqual(std::size_t{12}, mesh.indices.size());
    Assert::AreEqual(std::size_t{4}, mesh.faces.size());
    Assert::AreEqual(0U, mesh.mixedFaces);
    // Every corner is still where it was, and every face has its own color.
    for (std::size_t corner = 0; corner < vertices.size(); ++corner)
    {
      const XMFLOAT3& place = mesh.positions[mesh.indices[corner]];
      Assert::IsTrue(place.x == vertices[corner].position.x && place.y == vertices[corner].position.y &&
                     place.z == vertices[corner].position.z);
      Assert::AreEqual(vertices[corner].colorSrgb, mesh.faces[corner / 3].colorSrgb);
    }
    // 12 vertices of 28 bytes against 6 places of 12, 12 indices of 2 and 4 faces of 8.
    Assert::AreEqual(std::size_t{336}, Neuron::ListedBytes(vertices.size()));
    Assert::AreEqual(std::size_t{128}, Neuron::IndexedBytes(mesh));
  }

  TEST_METHOD(ATriangleWhoseCornersDisagreeIsCounted)
  {
    std::vector<Neuron::MeshVertex> vertices = Square(0.0f, 0.0f, Neuron::PackColor(200, 10, 10));
    vertices[4].colorSrgb = Neuron::PackColor(1, 2, 3);
    Assert::AreEqual(1U, Neuron::MakeIndexedMesh(vertices).mixedFaces);
    vertices[4].colorSrgb = vertices[3].colorSrgb;
    vertices[1].normal = {1.0f, 0.0f, 0.0f};
    Assert::AreEqual(1U, Neuron::MakeIndexedMesh(vertices).mixedFaces);
  }

  TEST_METHOD(NormalsThatDifferInTheirLastBitsAreTheSame)
  {
    // What an export and a turn do to the normal of a flat face: a tenth of a degree is no other face, and one degree is.
    std::vector<Neuron::MeshVertex> vertices = Square(0.0f, 0.0f, Neuron::PackColor(200, 10, 10));
    const auto leaning = [](float _degrees)
    {
      const float angle = XMConvertToRadians(_degrees);
      return XMFLOAT3{std::sin(angle), std::cos(angle), 0.0f};
    };
    vertices[1].normal = leaning(0.1f);
    Assert::AreEqual(0U, Neuron::MakeIndexedMesh(vertices).mixedFaces);
    vertices[1].normal = leaning(1.0f);
    Assert::AreEqual(1U, Neuron::MakeIndexedMesh(vertices).mixedFaces);
    // And a normal turned right around is another, though its sine is none.
    vertices[1].normal = {0.0f, -1.0f, 0.0f};
    Assert::AreEqual(1U, Neuron::MakeIndexedMesh(vertices).mixedFaces);
  }

  TEST_METHOD(NothingAndLeftOversMakeNoFaces)
  {
    Assert::IsTrue(Neuron::MakeIndexedMesh({}).faces.empty());
    std::vector<Neuron::MeshVertex> vertices = Square(0.0f, 0.0f, 0U);
    vertices.pop_back();
    const Neuron::IndexedMesh mesh = Neuron::MakeIndexedMesh(vertices);
    Assert::AreEqual(std::size_t{1}, mesh.faces.size());
    Assert::AreEqual(std::size_t{3}, mesh.indices.size());
  }

  TEST_METHOD(ANormalComesBackFromItsTwoNumbers)
  {
    // The six along the axes come back as they went in.
    const std::array<XMFLOAT3, 6> axes{
      {{1.0f, 0.0f, 0.0f}, {-1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, -1.0f}}};
    for (const XMFLOAT3& axis : axes)
    {
      const XMFLOAT3 back = Neuron::UnpackNormal(Neuron::PackNormal(axis));
      Assert::AreEqual(axis.x, back.x, 1.0e-4f);
      Assert::AreEqual(axis.y, back.y, 1.0e-4f);
      Assert::AreEqual(axis.z, back.z, 1.0e-4f);
    }
    // And any other to within a hundredth of a degree.
    std::mt19937 chance = SameEveryTime(3);
    std::uniform_real_distribution<float> part(-1.0f, 1.0f);
    // By the length of the cross product: so near to one, a dot product cannot tell two directions apart.
    float worst = 0.0f;
    for (int index = 0; index < 20000; ++index)
    {
      const XMVECTOR normal = XMVector3Normalize(XMVectorSet(part(chance), part(chance), part(chance), 0.0f));
      if (XMVectorGetX(XMVector3LengthSq(normal)) < 0.5f)
      {
        continue;
      }
      XMFLOAT3 stored;
      XMStoreFloat3(&stored, normal);
      const XMFLOAT3 back = Neuron::UnpackNormal(Neuron::PackNormal(stored));
      worst = std::max(worst, XMVectorGetX(XMVector3Length(XMVector3Cross(normal, XMLoadFloat3(&back)))));
    }
    Assert::IsTrue(worst < std::sin(XMConvertToRadians(0.01f)));
  }
};

} // namespace NeuronClientTests
