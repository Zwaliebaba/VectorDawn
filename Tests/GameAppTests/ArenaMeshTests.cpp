#include "pch.h"

#include "Arena.h"
#include "ArenaMesh.h"

#include <cmath>
#include <cstddef>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

namespace
{

// The normal a clockwise triangle faces along, in the world's left-handed axes.
[[nodiscard]] DirectX::XMVECTOR XM_CALLCONV FacingOf(const Neuron::MeshVertex* _triangle)
{
  const DirectX::XMVECTOR first = DirectX::XMLoadFloat3(&_triangle[0].position);
  const DirectX::XMVECTOR second = DirectX::XMLoadFloat3(&_triangle[1].position);
  const DirectX::XMVECTOR third = DirectX::XMLoadFloat3(&_triangle[2].position);
  return DirectX::XMVector3Normalize(
    DirectX::XMVector3Cross(DirectX::XMVectorSubtract(second, first), DirectX::XMVectorSubtract(third, first)));
}

[[nodiscard]] DirectX::XMVECTOR XM_CALLCONV MiddleOf(const Neuron::MeshVertex* _triangle)
{
  const DirectX::XMVECTOR sum =
    DirectX::XMVectorAdd(DirectX::XMVectorAdd(DirectX::XMLoadFloat3(&_triangle[0].position), DirectX::XMLoadFloat3(&_triangle[1].position)),
                         DirectX::XMLoadFloat3(&_triangle[2].position));
  return DirectX::XMVectorScale(sum, 1.0f / 3.0f);
}

[[nodiscard]] float XM_CALLCONV Dot(DirectX::FXMVECTOR _a, DirectX::FXMVECTOR _b)
{
  return DirectX::XMVectorGetX(DirectX::XMVector3Dot(_a, _b));
}

} // namespace

TEST_CLASS(ArenaMeshTests)
{
public:
  TEST_METHOD(TheGroundIsTwoTrianglesACell)
  {
    const Game::Heightfield field = Game::Heightfield::Flat({.cellsX = 3, .cellsZ = 2, .spacingMeters = 2.0f}, 1.0f);
    const std::vector<Neuron::MeshVertex> vertices = Game::MakeGroundVertices(field);
    Assert::IsTrue(vertices.size() == 36); // three by two cells
  }

  TEST_METHOD(TheGroundDrawnIsTheGroundStoodOn)
  {
    // The middle of every triangle lies on the surface that movement and shots are tested against.
    // A mesh split along the other diagonal would miss it wherever a cell is not flat.
    const Game::Arena arena = Game::MakeMvpArena();
    const std::vector<Neuron::MeshVertex> vertices = Game::MakeGroundVertices(arena.Ground());
    Assert::IsFalse(vertices.empty());
    for (std::size_t first = 0; first + 2 < vertices.size(); first += 3)
    {
      DirectX::XMFLOAT3 middle;
      DirectX::XMStoreFloat3(&middle, MiddleOf(&vertices[first]));
      Assert::AreEqual(arena.Ground().HeightMeters(middle.x, middle.z), middle.y, 1.0e-3f);
    }
  }

  TEST_METHOD(EveryGroundTriangleFacesUpAndCarriesItsOwnNormal)
  {
    const Game::Arena arena = Game::MakeMvpArena();
    const std::vector<Neuron::MeshVertex> vertices = Game::MakeGroundVertices(arena.Ground());
    for (std::size_t first = 0; first + 2 < vertices.size(); first += 3)
    {
      const DirectX::XMVECTOR facing = FacingOf(&vertices[first]);
      Assert::IsTrue(DirectX::XMVectorGetY(facing) > 0.5f);
      for (std::size_t corner = 0; corner < 3; ++corner)
      {
        Assert::AreEqual(1.0f, Dot(facing, DirectX::XMLoadFloat3(&vertices[first + corner].normal)), 1.0e-4f);
      }
    }
  }

  TEST_METHOD(ABoxIsTwelveTrianglesFacingOut)
  {
    const Game::Box box{.min = {1.0f, 0.0f, 2.0f}, .max = {3.0f, 2.0f, 5.0f}};
    const DirectX::XMVECTOR center = DirectX::XMVectorLerp(DirectX::XMLoadFloat3(&box.min), DirectX::XMLoadFloat3(&box.max), 0.5f);
    const std::vector<Neuron::MeshVertex> vertices = Game::MakeCoverVertices({&box, 1});
    Assert::IsTrue(vertices.size() == 36);

    DirectX::XMVECTOR facingSum = DirectX::XMVectorZero();
    for (std::size_t first = 0; first + 2 < vertices.size(); first += 3)
    {
      const DirectX::XMVECTOR facing = FacingOf(&vertices[first]);
      // Out is away from the center, and each face looks straight along one axis.
      Assert::IsTrue(Dot(facing, DirectX::XMVectorSubtract(MiddleOf(&vertices[first]), center)) > 0.0f);
      Assert::AreEqual(1.0f, Dot(DirectX::XMVectorAbs(facing), DirectX::g_XMOne), 1.0e-4f);
      Assert::AreEqual(1.0f, Dot(facing, DirectX::XMLoadFloat3(&vertices[first].normal)), 1.0e-4f);
      facingSum = DirectX::XMVectorAdd(facingSum, facing);
    }
    // Two triangles to each of six faces: the directions cancel.
    Assert::AreEqual(0.0f, DirectX::XMVectorGetX(DirectX::XMVector3Length(facingSum)), 1.0e-4f);
  }
};

} // namespace GameAppTests
