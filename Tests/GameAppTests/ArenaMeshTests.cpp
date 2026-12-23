#include "pch.h"

#include "Arena.h"
#include "ArenaMesh.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

using namespace DirectX;
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

namespace
{

// The normal a clockwise triangle faces along, in the world's left-handed axes.
[[nodiscard]] XMVECTOR XM_CALLCONV FacingOf(const Neuron::MeshVertex* _triangle)
{
  const XMVECTOR first = XMLoadFloat3(&_triangle[0].position);
  const XMVECTOR second = XMLoadFloat3(&_triangle[1].position);
  const XMVECTOR third = XMLoadFloat3(&_triangle[2].position);
  return XMVector3Normalize(XMVector3Cross(XMVectorSubtract(second, first), XMVectorSubtract(third, first)));
}

[[nodiscard]] XMVECTOR XM_CALLCONV MiddleOf(const Neuron::MeshVertex* _triangle)
{
  const XMVECTOR sum = XMVectorAdd(XMVectorAdd(XMLoadFloat3(&_triangle[0].position), XMLoadFloat3(&_triangle[1].position)),
                                   XMLoadFloat3(&_triangle[2].position));
  return XMVectorScale(sum, 1.0f / 3.0f);
}

[[nodiscard]] float XM_CALLCONV Dot(FXMVECTOR _a, FXMVECTOR _b)
{
  return XMVectorGetX(XMVector3Dot(_a, _b));
}

// Ground that rises and falls a few meters, so that hardly a cell of it is flat, and is gentle enough to run on everywhere.
Game::Heightfield RollingGround()
{
  const Game::Heightfield::Desc desc{.cellsX = 125, .cellsZ = 125, .spacingMeters = 2.0f};
  std::vector<float> heightsMeters;
  heightsMeters.reserve(static_cast<std::size_t>(desc.cellsX + 1) * (desc.cellsZ + 1));
  for (std::uint32_t sampleZ = 0; sampleZ <= desc.cellsZ; ++sampleZ)
  {
    for (std::uint32_t sampleX = 0; sampleX <= desc.cellsX; ++sampleX)
    {
      const float xMeters = static_cast<float>(sampleX) * desc.spacingMeters;
      const float zMeters = static_cast<float>(sampleZ) * desc.spacingMeters;
      heightsMeters.push_back(2.2f * std::sin(xMeters * 0.035f) * std::cos(zMeters * 0.028f) +
                              1.1f * std::sin((xMeters + zMeters) * 0.061f));
    }
  }
  return {desc, std::move(heightsMeters)};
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
    const Game::Heightfield ground = RollingGround();
    const std::vector<Neuron::MeshVertex> vertices = Game::MakeGroundVertices(ground);
    Assert::IsFalse(vertices.empty());
    for (std::size_t first = 0; first + 2 < vertices.size(); first += 3)
    {
      XMFLOAT3 middle;
      XMStoreFloat3(&middle, MiddleOf(&vertices[first]));
      Assert::AreEqual(ground.HeightMeters(middle.x, middle.z), middle.y, 1.0e-3f);
    }
  }

  TEST_METHOD(EveryGroundTriangleFacesUpAndCarriesItsOwnNormal)
  {
    const Game::Heightfield ground = RollingGround();
    const std::vector<Neuron::MeshVertex> vertices = Game::MakeGroundVertices(ground);
    for (std::size_t first = 0; first + 2 < vertices.size(); first += 3)
    {
      const XMVECTOR facing = FacingOf(&vertices[first]);
      Assert::IsTrue(XMVectorGetY(facing) > 0.5f);
      for (std::size_t corner = 0; corner < 3; ++corner)
      {
        Assert::AreEqual(1.0f, Dot(facing, XMLoadFloat3(&vertices[first + corner].normal)), 1.0e-4f);
      }
    }
  }

  TEST_METHOD(AFacetIsDrawnAsItIsWithItsOwnNormal)
  {
    // One level facet and one that rises toward +X, both clockwise seen from above.
    const Game::FacetGround ground({{.first = {0.0f, 2.0f, 0.0f}, .second = {0.0f, 2.0f, 4.0f}, .third = {4.0f, 2.0f, 0.0f}},
                                    {.first = {4.0f, 2.0f, 0.0f}, .second = {0.0f, 2.0f, 4.0f}, .third = {4.0f, 6.0f, 4.0f}}});
    const std::vector<Neuron::MeshVertex> vertices = Game::MakeFacetVertices(ground);
    Assert::AreEqual(std::size_t{6}, vertices.size());
    Assert::AreEqual(4.0f, vertices[2].position.x);
    Assert::AreEqual(6.0f, vertices[5].position.y);
    for (const Neuron::MeshVertex& vertex : vertices)
    {
      Assert::AreEqual(Game::RockColor(), vertex.colorSrgb);
      Assert::IsTrue(vertex.normal.y > 0.0f);
    }
    Assert::AreEqual(1.0f, vertices[0].normal.y, 1.0e-5f);
    // The second leans back from the rise: its normal points toward -X as much as up.
    Assert::IsTrue(vertices[3].normal.x < -0.5f);
  }

  TEST_METHOD(RockIsOneGrayWhateverTheSlope)
  {
    // A field that is level in its western half and rises at 45 degrees in its eastern one.
    const Game::Heightfield::Desc desc{.cellsX = 100, .cellsZ = 60, .spacingMeters = 2.0f};
    std::vector<float> heightsMeters;
    heightsMeters.reserve(std::size_t{desc.cellsX + 1} * (desc.cellsZ + 1));
    for (std::uint32_t sampleZ = 0; sampleZ <= desc.cellsZ; ++sampleZ)
    {
      for (std::uint32_t sampleX = 0; sampleX <= desc.cellsX; ++sampleX)
      {
        heightsMeters.push_back(sampleX > 50 ? static_cast<float>(sampleX - 50) * 2.0f : 0.0f);
      }
    }
    const std::vector<Neuron::MeshVertex> vertices = Game::MakeGroundVertices(Game::Heightfield(desc, std::move(heightsMeters)));
    Assert::IsFalse(vertices.empty());
    for (const Neuron::MeshVertex& vertex : vertices)
    {
      Assert::AreEqual(Game::RockColor(), vertex.colorSrgb);
    }
    // A gray: no more red than blue by more than a little.
    const std::uint32_t color = Game::RockColor();
    Assert::IsTrue(static_cast<int>(color & 0xFFU) - static_cast<int>((color >> 16U) & 0xFFU) < 12);
  }

  TEST_METHOD(ABoxIsTwelveTrianglesFacingOut)
  {
    const Game::Box box{.min = {1.0f, 0.0f, 2.0f}, .max = {3.0f, 2.0f, 5.0f}};
    const XMVECTOR center = XMVectorLerp(XMLoadFloat3(&box.min), XMLoadFloat3(&box.max), 0.5f);
    const std::vector<Neuron::MeshVertex> vertices = Game::MakeCoverVertices({&box, 1});
    Assert::IsTrue(vertices.size() == 36);

    XMVECTOR facingSum = XMVectorZero();
    for (std::size_t first = 0; first + 2 < vertices.size(); first += 3)
    {
      const XMVECTOR facing = FacingOf(&vertices[first]);
      // Out is away from the center, and each face looks straight along one axis.
      Assert::IsTrue(Dot(facing, XMVectorSubtract(MiddleOf(&vertices[first]), center)) > 0.0f);
      Assert::AreEqual(1.0f, Dot(XMVectorAbs(facing), g_XMOne), 1.0e-4f);
      Assert::AreEqual(1.0f, Dot(facing, XMLoadFloat3(&vertices[first].normal)), 1.0e-4f);
      facingSum = XMVectorAdd(facingSum, facing);
    }
    // Two triangles to each of six faces: the directions cancel.
    Assert::AreEqual(0.0f, XMVectorGetX(XMVector3Length(facingSum)), 1.0e-4f);

    // The same box in a color of the caller's choosing, for a body that has no model yet.
    const std::uint32_t pale = Neuron::PackColor(200, 204, 210);
    const std::vector<Neuron::MeshVertex> painted = Game::MakeBoxVertices({&box, 1}, pale);
    Assert::IsTrue(painted.size() == 36);
    for (std::size_t index = 0; index < painted.size(); ++index)
    {
      Assert::IsTrue(painted[index].colorSrgb == pale);
      Assert::AreEqual(vertices[index].position.y, painted[index].position.y, 0.0f);
    }
  }
};

} // namespace GameAppTests
