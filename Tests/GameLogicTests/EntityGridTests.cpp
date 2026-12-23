#include "pch.h"

#include "EntityGrid.h"

#include "Random.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameLogicTests
{

namespace
{

struct Place
{
  float xMeters = 0.0f;
  float zMeters = 0.0f;
};

// Everybody within reach of a point, in the order of their numbers.
std::vector<std::uint32_t> Within(const Game::EntityGrid& _grid, float _xMeters, float _zMeters, float _radiusMeters)
{
  std::vector<std::uint32_t> found;
  _grid.ForEachWithin(_xMeters, _zMeters, _radiusMeters, [&found](std::uint32_t _entity, float) { found.push_back(_entity); });
  std::ranges::sort(found);
  return found;
}

} // namespace

TEST_CLASS(EntityGridTests)
{
public:
  TEST_METHOD(NobodyIsFoundInAnEmptyGridOrOneThatIsNotClosed)
  {
    Game::EntityGrid grid;
    grid.Close();
    Assert::IsTrue(Within(grid, 0.0f, 0.0f, 1000.0f).empty());

    grid.Clear();
    grid.Add(7, 1.0f, 1.0f);
    Assert::IsTrue(Within(grid, 0.0f, 0.0f, 1000.0f).empty(), L"found before the grid was closed");
    grid.Close();
    Assert::IsTrue(Within(grid, 0.0f, 0.0f, 1000.0f) == std::vector<std::uint32_t>{7});
  }

  TEST_METHOD(ABodyIsFoundWithinTheRadiusAndNotBeyondIt)
  {
    Game::EntityGrid grid;
    grid.Add(1, 100.0f, 100.0f);
    grid.Add(2, 399.0f, 100.0f);
    grid.Add(3, 401.0f, 100.0f);
    grid.Add(4, 100.0f, -199.5f);
    grid.Close();
    Assert::IsTrue(Within(grid, 100.0f, 100.0f, 300.0f) == std::vector<std::uint32_t>{1, 2, 4});
    Assert::IsTrue(Within(grid, 100.0f, 100.0f, 0.0f) == std::vector<std::uint32_t>{1});
  }

  TEST_METHOD(TheDistanceToldIsTheDistanceOnTheMapSquared)
  {
    Game::EntityGrid grid;
    grid.Add(5, 13.0f, -4.0f);
    grid.Close();
    float toldSquared = -1.0f;
    grid.ForEachWithin(10.0f, 0.0f, 50.0f, [&toldSquared](std::uint32_t, float _metersSquared) { toldSquared = _metersSquared; });
    Assert::AreEqual(25.0f, toldSquared, 1.0e-4f);
  }

  TEST_METHOD(BodiesOnBothSidesOfZeroAndOfACellsEdgeAreFound)
  {
    // A cell's edge lies at every multiple of 32 m, and the map's own zero is one of them.
    Game::EntityGrid grid;
    grid.Add(1, -0.5f, -0.5f);
    grid.Add(2, 0.5f, 0.5f);
    grid.Add(3, 31.9f, 32.1f);
    grid.Add(4, -33.0f, 0.0f);
    grid.Close();
    Assert::IsTrue(Within(grid, 0.0f, 0.0f, 1.0f) == std::vector<std::uint32_t>{1, 2});
    Assert::IsTrue(Within(grid, 32.0f, 32.0f, 0.5f) == std::vector<std::uint32_t>{3});
    Assert::IsTrue(Within(grid, 0.0f, 0.0f, 50.0f) == std::vector<std::uint32_t>{1, 2, 3, 4});
  }

  TEST_METHOD(TheGridFindsWhomAskingEverybodyFinds)
  {
    // A crowd strewn over an island's width, some of it in clumps, asked from many places at many radii.
    Game::Random random(0x47524944ULL);
    std::vector<Place> places;
    for (int body = 0; body < 800; ++body)
    {
      const bool clumped = body % 4 == 0;
      places.push_back({.xMeters = clumped ? 3000.0f + random.Unit() * 60.0f : random.Unit() * 6000.0f - 500.0f,
                        .zMeters = clumped ? 2500.0f + random.Unit() * 60.0f : random.Unit() * 6000.0f - 500.0f});
    }
    Game::EntityGrid grid;
    for (std::size_t body = 0; body < places.size(); ++body)
    {
      grid.Add(static_cast<std::uint32_t>(body), places[body].xMeters, places[body].zMeters);
    }
    grid.Close();
    Assert::AreEqual(static_cast<int>(places.size()), static_cast<int>(grid.Size()));

    for (int ask = 0; ask < 200; ++ask)
    {
      const float x = random.Unit() * 6200.0f - 600.0f;
      const float z = random.Unit() * 6200.0f - 600.0f;
      const float radius = ask % 3 == 0 ? 320.0f : random.Unit() * 900.0f;
      std::vector<std::uint32_t> expected;
      for (std::size_t body = 0; body < places.size(); ++body)
      {
        const float apartX = places[body].xMeters - x;
        const float apartZ = places[body].zMeters - z;
        if (apartX * apartX + apartZ * apartZ <= radius * radius)
        {
          expected.push_back(static_cast<std::uint32_t>(body));
        }
      }
      Assert::IsTrue(Within(grid, x, z, radius) == expected);
    }
  }

  TEST_METHOD(AGridThatIsClearedHoldsOnlyWhoIsAddedAfter)
  {
    Game::EntityGrid grid;
    grid.Add(1, 10.0f, 10.0f);
    grid.Close();
    grid.Clear();
    grid.Add(2, 10.0f, 10.0f);
    grid.Close();
    Assert::IsTrue(Within(grid, 10.0f, 10.0f, 5.0f) == std::vector<std::uint32_t>{2});
  }

  TEST_METHOD(APlaceThatIsNotANumberIsLeftOutAndAskedForNobody)
  {
    const float nothing = std::numeric_limits<float>::quiet_NaN();
    const float endless = std::numeric_limits<float>::infinity();
    Game::EntityGrid grid;
    grid.Add(1, nothing, 0.0f);
    grid.Add(2, 0.0f, endless);
    grid.Add(3, 0.0f, 0.0f);
    grid.Close();
    Assert::AreEqual(1, static_cast<int>(grid.Size()));
    Assert::IsTrue(Within(grid, nothing, 0.0f, 10.0f).empty());
    Assert::IsTrue(Within(grid, 0.0f, 0.0f, nothing).empty());
    Assert::IsTrue(Within(grid, 0.0f, 0.0f, -1.0f).empty());
    // A place far beyond any map is in the outermost cell, and does not take the search with it.
    grid.Add(4, 1.0e30f, -1.0e30f);
    grid.Close();
    Assert::IsTrue(Within(grid, 0.0f, 0.0f, 10.0f) == std::vector<std::uint32_t>{3});
  }
};

} // namespace GameLogicTests
