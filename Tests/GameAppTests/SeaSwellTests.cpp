#include "pch.h"

#include "Arena.h"
#include "SeaSwell.h"
#include "TestRig.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace DirectX;

namespace GameAppTests
{

namespace
{

constexpr float SEA_METERS = -24.0f;

// A strip of sea 400 m wide and 100 m deep: calm at its eastern end, where the shore is, and all of the swell
// at the other. Its second triangle is wound the other way than its first.
[[nodiscard]] Game::SeaFacets Strip()
{
  return {.corners = {{.xMeters = -400.0f, .zMeters = 0.0f, .swellShare = 1.0f},
                      {.xMeters = -400.0f, .zMeters = 100.0f, .swellShare = 1.0f},
                      {.xMeters = 0.0f, .zMeters = 0.0f, .swellShare = 0.0f},
                      {.xMeters = 0.0f, .zMeters = 100.0f, .swellShare = 0.0f}},
          .triangles = {0, 1, 2, 2, 1, 3, 0, 2, 1}};
}

} // namespace

TEST_CLASS(SeaSwellTests)
{
public:
  TEST_METHOD(TheSwellIsSlowAndLowAndNeverHigherThanSaid)
  {
    const float highest = Game::HighestSwellMeters();
    Assert::IsTrue(highest > 1.0f && highest < 5.0f);
    float most = 0.0f;
    float fastest = 0.0f;
    for (int step = 0; step < 4000; ++step)
    {
      const double seconds = static_cast<double>(step) * 0.05;
      const float x = -3000.0f + static_cast<float>(step % 61) * 37.0f;
      const float z = -2000.0f + static_cast<float>(step % 47) * 83.0f;
      const float now = Game::SwellMetersAt(x, z, seconds);
      most = std::max(most, std::abs(now));
      fastest = std::max(fastest, std::abs(Game::SwellMetersAt(x, z, seconds + 0.02) - now) / 0.02f);
    }
    Assert::IsTrue(most <= highest + 1.0e-3f);
    // It does rise and fall, by more than a meter somewhere, and nowhere faster than a person walks.
    Assert::IsTrue(most > 1.0f);
    Assert::IsTrue(fastest < 1.6f);
    // After a day it still moves as smoothly as in the first minute: the time is kept whole and not narrowed.
    const float lateStep = std::abs(Game::SwellMetersAt(-900.0f, 300.0f, 86400.02) - Game::SwellMetersAt(-900.0f, 300.0f, 86400.0));
    Assert::IsTrue(lateStep < 1.6f * 0.02f + 1.0e-3f);
  }

  TEST_METHOD(TheShoreIsCalmAndTheOpenSeaRisesAndFalls)
  {
    Game::SeaSwell sea(Strip(), SEA_METERS);
    Assert::AreEqual(std::size_t{9}, sea.VertexCount());
    std::vector<Neuron::MeshVertex> vertices;
    float lowest = SEA_METERS;
    float highest = SEA_METERS;
    for (int step = 0; step < 400; ++step)
    {
      sea.At(static_cast<double>(step) * 0.25, vertices);
      Assert::AreEqual(std::size_t{9}, vertices.size());
      for (const Neuron::MeshVertex& vertex : vertices)
      {
        if (vertex.position.x == 0.0f)
        {
          // At the shore the sea stands where it always stood, so the line of the water does not wander.
          Assert::AreEqual(SEA_METERS, vertex.position.y);
        }
        else
        {
          Assert::AreEqual(SEA_METERS + Game::SwellMetersAt(vertex.position.x, vertex.position.z, static_cast<double>(step) * 0.25),
                           vertex.position.y, 1.0e-4f);
          lowest = std::min(lowest, vertex.position.y);
          highest = std::max(highest, vertex.position.y);
        }
      }
    }
    Assert::IsTrue(highest > SEA_METERS + 1.0f && lowest < SEA_METERS - 1.0f);
  }

  TEST_METHOD(EveryFacetFacesUpWithTheNormalOfItsOwnCornersHoweverItWasWound)
  {
    Game::SeaSwell sea(Strip(), SEA_METERS);
    std::vector<Neuron::MeshVertex> vertices;
    for (const double seconds : {0.0, 3.7, 1234.5})
    {
      sea.At(seconds, vertices);
      for (std::size_t first = 0; first < vertices.size(); first += 3)
      {
        const XMVECTOR a = XMLoadFloat3(&vertices[first].position);
        const XMVECTOR b = XMLoadFloat3(&vertices[first + 1].position);
        const XMVECTOR c = XMLoadFloat3(&vertices[first + 2].position);
        const XMVECTOR normal = XMLoadFloat3(&vertices[first].normal);
        // Up, and nearly straight up: a swell is no wave.
        Assert::IsTrue(vertices[first].normal.y > 0.98f);
        Assert::AreEqual(
          1.0f, XMVectorGetX(XMVector3Dot(normal, XMVector3Normalize(XMVector3Cross(XMVectorSubtract(b, a), XMVectorSubtract(c, a))))),
          1.0e-4f);
        Assert::AreEqual(vertices[first].normal.x, vertices[first + 2].normal.x);
        Assert::AreEqual(vertices[first].colorSrgb, vertices[first + 1].colorSrgb);
      }
    }
  }

  TEST_METHOD(TheSameTimeGivesTheSameSeaAndALaterOneAnother)
  {
    Game::SeaSwell sea(Strip(), SEA_METERS);
    std::vector<Neuron::MeshVertex> first;
    std::vector<Neuron::MeshVertex> again;
    std::vector<Neuron::MeshVertex> later;
    sea.At(42.0, first);
    sea.At(50.0, later);
    sea.At(42.0, again);
    bool moved = false;
    for (std::size_t vertex = 0; vertex < first.size(); ++vertex)
    {
      Assert::AreEqual(first[vertex].position.y, again[vertex].position.y);
      moved = moved || std::abs(first[vertex].position.y - later[vertex].position.y) > 0.05f;
    }
    Assert::IsTrue(moved);
  }

  TEST_METHOD(ASeaOfNoFacetsOrOfCornersThereAreNotIsNoSea)
  {
    Game::SeaSwell none({}, SEA_METERS);
    std::vector<Neuron::MeshVertex> vertices(3);
    none.At(1.0, vertices);
    Assert::IsTrue(vertices.empty());
    Game::SeaFacets broken = Strip();
    broken.triangles = {0, 1, 7, 0, 0, 1};
    Assert::AreEqual(std::size_t{0}, Game::SeaSwell(broken, SEA_METERS).VertexCount());
  }

  TEST_METHOD(OnTheDeployedLandTheSeaReachesToItsEndAndIsCalmWhereItIsWaded)
  {
    const std::optional<Game::Arena> land = Game::LoadLandscapeArena(Game::FindLandscapeDirectory(FindGameAssetRoot()));
    if (!land.has_value())
    {
      Assert::Fail(L"The landscape is not deployed.");
      return;
    }
    const Game::SeaFacets& sea = land->SeaSurface();
    Assert::IsTrue(sea.triangles.size() / 3 > 1000);
    float west = 0.0f;
    float east = 0.0f;
    for (const Game::SeaCorner& corner : sea.corners)
    {
      west = std::min(west, corner.xMeters);
      east = std::max(east, corner.xMeters);
      // Where somebody can stand in the water, the sea does not rise over them: next to none of the swell is
      // there. Land that stands high over the sea has the sea under it, where nobody sees it.
      const float ground = std::max(std::abs(corner.xMeters), std::abs(corner.zMeters)) < 990.0f
                             ? land->GroundMeters(corner.xMeters, corner.zMeters)
                             : SEA_METERS - 100.0f;
      if (ground > SEA_METERS - Game::DEEPEST_WADE_METERS && ground < SEA_METERS + Game::HighestSwellMeters())
      {
        Assert::IsTrue(corner.swellShare * Game::HighestSwellMeters() < 0.1f);
      }
    }
    Assert::AreEqual(-6000.0f, west);
    Assert::AreEqual(6000.0f, east);
    // All of the swell reaches three quarters of the water. By area, since the facets are small near the coast.
    float openSquareMeters = 0.0f;
    float allSquareMeters = 0.0f;
    for (std::size_t first = 0; first + 2 < sea.triangles.size(); first += 3)
    {
      const Game::SeaCorner& a = sea.corners.at(sea.triangles[first]);
      const Game::SeaCorner& b = sea.corners.at(sea.triangles[first + 1]);
      const Game::SeaCorner& c = sea.corners.at(sea.triangles[first + 2]);
      const float squareMeters =
        0.5f * std::abs((b.xMeters - a.xMeters) * (c.zMeters - a.zMeters) - (c.xMeters - a.xMeters) * (b.zMeters - a.zMeters));
      allSquareMeters += squareMeters;
      openSquareMeters += std::min({a.swellShare, b.swellShare, c.swellShare}) >= 1.0f ? squareMeters : 0.0f;
    }
    Assert::IsTrue(openSquareMeters > 0.75f * allSquareMeters);
    Assert::AreEqual(SEA_METERS, land->SeaMeters().value_or(0.0f));
    Game::SeaSwell swell(sea, SEA_METERS);
    Assert::AreEqual(sea.triangles.size(), swell.VertexCount());
  }
};

} // namespace GameAppTests
