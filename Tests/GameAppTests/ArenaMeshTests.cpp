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
[[nodiscard]] Neuron::Vec3 FacingOf(const Neuron::MeshVertex& _first, const Neuron::MeshVertex& _second, const Neuron::MeshVertex& _third)
{
  return Neuron::Normalize(Neuron::Cross(_second.position - _first.position, _third.position - _first.position));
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
      const Neuron::Vec3 middle = (vertices[first].position + vertices[first + 1].position + vertices[first + 2].position) * (1.0f / 3.0f);
      Assert::AreEqual(arena.Ground().HeightMeters(middle.x, middle.z), middle.y, 1.0e-3f);
    }
  }

  TEST_METHOD(EveryGroundTriangleFacesUpAndCarriesItsOwnNormal)
  {
    const Game::Arena arena = Game::MakeMvpArena();
    const std::vector<Neuron::MeshVertex> vertices = Game::MakeGroundVertices(arena.Ground());
    for (std::size_t first = 0; first + 2 < vertices.size(); first += 3)
    {
      const Neuron::Vec3 facing = FacingOf(vertices[first], vertices[first + 1], vertices[first + 2]);
      Assert::IsTrue(facing.y > 0.5f);
      for (std::size_t corner = 0; corner < 3; ++corner)
      {
        Assert::AreEqual(1.0f, Neuron::Dot(facing, vertices[first + corner].normal), 1.0e-4f);
      }
    }
  }

  TEST_METHOD(ABoxIsTwelveTrianglesFacingOut)
  {
    const Game::Box box{.min = {1.0f, 0.0f, 2.0f}, .max = {3.0f, 2.0f, 5.0f}};
    const Neuron::Vec3 center = (box.min + box.max) * 0.5f;
    const std::vector<Neuron::MeshVertex> vertices = Game::MakeCoverVertices({&box, 1});
    Assert::IsTrue(vertices.size() == 36);

    Neuron::Vec3 facingSum;
    for (std::size_t first = 0; first + 2 < vertices.size(); first += 3)
    {
      const Neuron::Vec3 facing = FacingOf(vertices[first], vertices[first + 1], vertices[first + 2]);
      const Neuron::Vec3 middle = (vertices[first].position + vertices[first + 1].position + vertices[first + 2].position) * (1.0f / 3.0f);
      // Out is away from the center, and each face looks straight along one axis.
      Assert::IsTrue(Neuron::Dot(facing, middle - center) > 0.0f);
      Assert::AreEqual(1.0f, std::abs(facing.x) + std::abs(facing.y) + std::abs(facing.z), 1.0e-4f);
      Assert::AreEqual(1.0f, Neuron::Dot(facing, vertices[first].normal), 1.0e-4f);
      facingSum = facingSum + facing;
    }
    // Two triangles to each of six faces: the directions cancel.
    Assert::AreEqual(0.0f, Neuron::Length(facingSum), 1.0e-4f);
  }
};

} // namespace GameAppTests
