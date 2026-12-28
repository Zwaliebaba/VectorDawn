#include "pch.h"

#include "Arena.h"
#include "FallWater.h"
#include "TestRig.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace DirectX;

namespace GameAppTests
{

namespace
{

// A fall 12 m wide that comes over at a height of 20 at the origin and lands 4 m to the south, at a height of 2.
constexpr Game::Fall FALL{.lipMeters = {0.0f, 20.0f, 0.0f},
                          .along = {1.0f, 0.0f},
                          .outward = {0.0f, -1.0f},
                          .halfWidthMeters = 6.0f,
                          .runMeters = 4.0f,
                          .footMeters = 2.0f};

} // namespace

TEST_CLASS(FallWaterTests)
{
public:
  TEST_METHOD(AFallIsDrawnFromItsLineAndItsLanding)
  {
    const std::array<Game::RiverPoint, 2> river{
      {{.xMeters = 1.0f, .zMeters = -7.0f, .waterMeters = 2.4f}, {.xMeters = 1.0f, .zMeters = -20.0f, .waterMeters = 2.4f}}};
    const std::vector<Neuron::Cascade> cascades = Game::CascadesOf({&FALL, 1}, river);
    Assert::IsTrue(cascades.size() == 1);
    Assert::AreEqual(20.0f, cascades[0].lipMeters.y);
    Assert::AreEqual(4.0f, cascades[0].runMeters);
    // The nearer its half width is to 4.6 m, the nearer the size of its pieces is to one.
    Assert::AreEqual(1.19f, cascades[0].scale, 1.0e-4f);
    // It lands three meters from where the river starts, so in the river's water.
    Assert::AreEqual(1.0f, cascades[0].hasPool);
    Assert::AreEqual(2.4f, cascades[0].poolMeters);
    Assert::AreEqual(0.0f, Game::CascadesOf({&FALL, 1}).front().hasPool);
  }

  TEST_METHOD(ATallerFallHasMoreRowsAndOnlyAPoolHasFoam)
  {
    const Neuron::Cascade cascade = Game::CascadesOf({&FALL, 1}).front();
    const Neuron::CascadePieces pieces = Neuron::PiecesOf(cascade);
    // Water needs 1.92 s to fall 18 m, and a row comes over the lip every 0.105 s.
    Assert::AreEqual(21U, pieces.rows);
    Assert::AreEqual(24U, pieces.columns);
    Assert::IsTrue(pieces.lumps > 0 && pieces.drops > 0 && pieces.veils > 0);
    Assert::AreEqual(0U, pieces.flakes);
    Assert::AreEqual(4 * 24 * 21 * 2 + pieces.lumps * 8 + pieces.drops * 4 + pieces.veils * 2, Neuron::TrianglesOf(pieces));

    Neuron::Cascade taller = cascade;
    taller.lipMeters.y += 20.0f;
    taller.hasPool = 1.0f;
    Assert::IsTrue(Neuron::PiecesOf(taller).rows > pieces.rows);
    Assert::IsTrue(Neuron::PiecesOf(taller).flakes > 0);
  }

  TEST_METHOD(AFallThatDoesNotComeDownHasNoWater)
  {
    Game::Fall level = FALL;
    level.footMeters = level.lipMeters.y;
    Assert::IsTrue(Game::CascadesOf({&level, 1}).empty());
    Neuron::Cascade cascade = Game::CascadesOf({&FALL, 1}).front();
    cascade.footMeters = cascade.lipMeters.y;
    Assert::AreEqual(0U, Neuron::TrianglesOf(Neuron::PiecesOf(cascade)));
  }

  TEST_METHOD(TheDeployedLandHasAFarFallAndANearOneInEightParts)
  {
    const std::optional<Game::Arena> land = Game::LoadLandscapeArena(Game::FindLandscapeDirectory(FindGameAssetRoot()));
    if (!land.has_value())
    {
      Assert::Fail(L"The landscape is not deployed.");
      return;
    }
    const std::vector<Game::Fall>& falls = land->Falls();
    Assert::AreEqual(std::size_t{9}, falls.size());
    // How high the rock or the ground is under a point, whichever is higher: straight down from well above it.
    const auto standsMeters = [&land](float _xMeters, float _zMeters)
    {
      constexpr float FROM_METERS = 200.0f;
      const std::optional<float> down =
        land->RayMeters(XMVectorSet(_xMeters, FROM_METERS, _zMeters, 0.0f), XMVectorSet(0.0f, -1.0f, 0.0f, 0.0f), 2.0f * FROM_METERS);
      return FROM_METERS - down.value_or(0.0f);
    };
    for (const Game::Fall& fall : falls)
    {
      // Water comes over rock and not out of the air: just behind the lip something stands about as high as it is.
      // And it lands on something: on rock, or on the bed of the pool.
      const float behind = standsMeters(fall.lipMeters.x - fall.outward.x * 2.0f, fall.lipMeters.z - fall.outward.y * 2.0f);
      const float landing =
        standsMeters(fall.lipMeters.x + fall.outward.x * fall.runMeters, fall.lipMeters.z + fall.outward.y * fall.runMeters);
      Assert::IsTrue(std::abs(fall.lipMeters.y - behind) < 3.0f);
      Assert::IsTrue(std::abs(fall.footMeters - landing) < 3.5f);
    }
    // The far one is larger all over and lands on rock. The great one of the near fall comes down in one leap into the
    // pool, and two of those beside it end there as well.
    const std::vector<Neuron::Cascade> cascades = Game::CascadesOf(falls, land->River());
    Assert::IsTrue(cascades.size() == falls.size());
    Assert::IsTrue(cascades[0].scale > 2.0f && cascades[0].hasPool == 0.0f);
    Assert::IsTrue(cascades[1].hasPool == 1.0f && cascades[1].lipMeters.y - cascades[1].footMeters > 25.0f);
    Assert::IsTrue(cascades[1].poolMeters > cascades[1].footMeters);
    Assert::IsTrue(std::ranges::count(cascades, 1.0f, &Neuron::Cascade::hasPool) == 3);
  }

  TEST_METHOD(OnTheDeployedLandTheRiverRunsFromTheNearFallOverItsOwnBed)
  {
    const std::optional<Game::Arena> land = Game::LoadLandscapeArena(Game::FindLandscapeDirectory(FindGameAssetRoot()));
    if (!land.has_value())
    {
      Assert::Fail(L"The landscape is not deployed.");
      return;
    }
    const std::vector<Game::RiverPoint>& river = land->River();
    Assert::IsTrue(river.size() >= 20);
    for (const Game::RiverPoint& point : river)
    {
      // The water stands over the bed in its middle, ankle-deep and no deeper than a person wades.
      const float bed = land->GroundMeters(point.xMeters, point.zMeters);
      Assert::IsTrue(point.waterMeters > bed && point.waterMeters < bed + 1.0f);
    }
  }

  TEST_METHOD(TheRiverOfTheDeployedLandRunsDownhillAroundItsRocks)
  {
    const std::optional<Game::Arena> land = Game::LoadLandscapeArena(Game::FindLandscapeDirectory(FindGameAssetRoot()));
    if (!land.has_value())
    {
      Assert::Fail(L"The landscape is not deployed.");
      return;
    }
    const std::vector<Game::RiverPoint>& river = land->River();
    const std::vector<Neuron::RiverCorner> corners = Game::MakeRiverCorners(land->RiverSurface());
    Assert::IsTrue(corners.size() > 5000 && corners.size() == land->RiverSurface().corners.size());
    std::size_t running = 0;
    std::size_t downstream = 0;
    for (const Neuron::RiverCorner& corner : corners)
    {
      const float speed = std::hypot(corner.flowMetersPerSecond.x, corner.flowMetersPerSecond.y);
      Assert::IsTrue(speed < 5.0f);
      // The stream on top of the cliff is no part of the bed.
      if (corner.placeMeters.y > river.front().waterMeters + 5.0f || corner.deepMeters <= 0.0f)
      {
        continue;
      }
      // Where there is water it stands over the ground, and no deeper than is waded.
      const float bed = land->GroundMeters(corner.placeMeters.x, corner.placeMeters.z);
      Assert::IsTrue(corner.placeMeters.y > bed && corner.placeMeters.y < bed + 1.0f);
      // In the river, past the pool, it runs from each point of the middle toward the next.
      std::size_t nearest = 0;
      float nearestMeters = 1.0e6f;
      for (std::size_t point = 0; point < river.size(); ++point)
      {
        const float meters = std::hypot(river[point].xMeters - corner.placeMeters.x, river[point].zMeters - corner.placeMeters.z);
        if (meters < nearestMeters)
        {
          nearestMeters = meters;
          nearest = point;
        }
      }
      if (river[nearest].halfWidthMeters > 5.0f || nearest + 1 >= river.size() || speed < 0.5f)
      {
        continue;
      }
      ++running;
      const float along = corner.flowMetersPerSecond.x * (river[nearest + 1].xMeters - river[nearest].xMeters) +
                          corner.flowMetersPerSecond.y * (river[nearest + 1].zMeters - river[nearest].zMeters);
      downstream += along > 0.0f ? 1 : 0;
    }
    Assert::IsTrue(running > 1000);
    // Close to a rock it may turn aside, and nowhere else.
    Assert::IsTrue(downstream * 100 > running * 99);
  }

  TEST_METHOD(TheFallsAtTheRiverAreSeenInItTheGreatestFirst)
  {
    Game::Fall narrow = FALL;
    narrow.halfWidthMeters = 2.0f;
    Game::Fall far = FALL;
    far.lipMeters.x = 500.0f;
    const std::array<Game::Fall, 3> falls{narrow, far, FALL};
    const std::array<Game::RiverPoint, 1> river{{{.xMeters = 0.0f, .zMeters = -8.0f, .waterMeters = 2.4f}}};
    const std::vector<Neuron::Cascade> all = Game::CascadesOf(falls, river);
    const std::vector<Neuron::Cascade> seen = Game::CascadesAtTheRiver(all, river);
    Assert::IsTrue(seen.size() == 2);
    Assert::IsTrue(seen[0].halfWidthMeters == 6.0f && seen[1].halfWidthMeters == 2.0f);
    Assert::IsTrue(Game::CascadesAtTheRiver(all, {}).empty());
  }
};

} // namespace GameAppTests
