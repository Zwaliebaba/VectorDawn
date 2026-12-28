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
  TEST_METHOD(EveryPieceIsClosedAndFacesOutward)
  {
    for (std::size_t number = 0; number < Game::FALL_PIECE_KIND_COUNT; ++number)
    {
      const std::vector<Neuron::MeshVertex> vertices = Game::MakeFallPieceVertices(static_cast<Game::FallPieceKind>(number));
      Assert::IsFalse(vertices.empty());
      Assert::AreEqual(std::size_t{0}, vertices.size() % 3);
      XMVECTOR middle = XMVectorZero();
      for (const Neuron::MeshVertex& vertex : vertices)
      {
        middle = XMVectorAdd(middle, XMLoadFloat3(&vertex.position));
      }
      middle = XMVectorScale(middle, 1.0f / static_cast<float>(vertices.size()));
      for (std::size_t first = 0; first < vertices.size(); first += 3)
      {
        // The normal is that of the corners taken clockwise, and it points away from the middle of the piece.
        const XMVECTOR a = XMLoadFloat3(&vertices[first].position);
        const XMVECTOR b = XMLoadFloat3(&vertices[first + 1].position);
        const XMVECTOR c = XMLoadFloat3(&vertices[first + 2].position);
        const XMVECTOR normal = XMLoadFloat3(&vertices[first].normal);
        Assert::AreEqual(
          1.0f, XMVectorGetX(XMVector3Dot(normal, XMVector3Normalize(XMVector3Cross(XMVectorSubtract(b, a), XMVectorSubtract(c, a))))),
          1.0e-4f);
        Assert::IsTrue(XMVectorGetX(XMVector3Dot(normal, XMVectorSubtract(a, middle))) > 0.0f);
      }
    }
  }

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
    Assert::AreEqual(std::size_t{0}, Game::FallWater({}).MostCopies(Game::FallPieceKind::StreakWhite));
  }

  TEST_METHOD(TheSameTimeGivesTheSameWater)
  {
    const std::array<Game::RiverPoint, 2> river{{{.halfWidthMeters = 6.0f}, {.xMeters = 60.0f, .halfWidthMeters = 6.0f}}};
    const Game::FallWater water(river);
    Game::FallCopies before;
    Game::FallCopies again;
    water.At(12.5, before);
    water.At(3.0, again);
    water.At(12.5, again);
    const std::vector<Neuron::MeshCopy>& first = before.at(std::to_underlying(Game::FallPieceKind::StreakWhite));
    const std::vector<Neuron::MeshCopy>& second = again.at(std::to_underlying(Game::FallPieceKind::StreakWhite));
    Assert::IsTrue(!first.empty() && first.size() == second.size());
    for (std::size_t copy = 0; copy < first.size(); ++copy)
    {
      Assert::AreEqual(first[copy].placeMeters.x, second[copy].placeMeters.x);
    }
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

  TEST_METHOD(StreaksDriftDownTheRiverFasterInItsMiddleAndStayOnItsWater)
  {
    // A river 12 m wide that runs 60 m east and then 40 m south, and comes down 2 m on its way.
    const std::array<Game::RiverPoint, 3> river{{{.xMeters = 0.0f, .zMeters = 0.0f, .halfWidthMeters = 6.0f, .waterMeters = 5.0f},
                                                 {.xMeters = 60.0f, .zMeters = 0.0f, .halfWidthMeters = 6.0f, .waterMeters = 4.0f},
                                                 {.xMeters = 60.0f, .zMeters = -40.0f, .halfWidthMeters = 6.0f, .waterMeters = 3.0f}}};
    const Game::FallWater water(river);
    const std::size_t all = water.MostCopies(Game::FallPieceKind::StreakWhite) + water.MostCopies(Game::FallPieceKind::StreakShade);
    Assert::IsTrue(all >= 100);
    // How far down the river a place is, and how far from its middle.
    const auto down = [](const Neuron::MeshCopy& _copy)
    { return _copy.placeMeters.z > _copy.placeMeters.x - 60.0f ? _copy.placeMeters.x : 60.0f - _copy.placeMeters.z; };
    const auto off = [](const Neuron::MeshCopy& _copy)
    { return _copy.placeMeters.z > _copy.placeMeters.x - 60.0f ? std::abs(_copy.placeMeters.z) : std::abs(_copy.placeMeters.x - 60.0f); };
    Game::FallCopies before;
    Game::FallCopies after;
    water.At(40.0, before);
    water.At(40.02, after);
    std::size_t compared = 0;
    float slowestAtTheBank = 100.0f;
    float fastestInTheMiddle = 0.0f;
    for (const Game::FallPieceKind kind : {Game::FallPieceKind::StreakWhite, Game::FallPieceKind::StreakShade})
    {
      const std::vector<Neuron::MeshCopy>& first = before.at(std::to_underlying(kind));
      const std::vector<Neuron::MeshCopy>& second = after.at(std::to_underlying(kind));
      Assert::IsTrue(first.size() <= water.MostCopies(kind));
      for (std::size_t copy = 0; copy < first.size(); ++copy)
      {
        // On the water: between the banks with room to spare, at its height, and no larger than a streak is.
        Assert::IsTrue(off(first[copy]) <= 6.0f * 0.75f);
        const float level = 5.0f - down(first[copy]) / 60.0f;
        Assert::IsTrue(
          std::abs(first[copy].placeMeters.y - (down(first[copy]) < 60.0f ? level : 4.0f - (down(first[copy]) - 60.0f) / 40.0f)) < 0.15f);
        Assert::IsTrue(first[copy].scale > 0.0f && first[copy].scale <= 1.7f);
        // Its length lies the way the river goes, but where the river turns.
        const XMFLOAT3 lengthwise = Neuron::TurnedInCopy(first[copy], {1.0f, 0.0f, 0.0f});
        if (down(first[copy]) < 50.0f)
        {
          Assert::AreEqual(1.0f, lengthwise.x, 1.0e-4f);
        }
        else if (down(first[copy]) > 70.0f)
        {
          Assert::AreEqual(-1.0f, lengthwise.z, 1.0e-4f);
        }
        // A fiftieth of a second on it is the same streak, a little farther down, unless it has come to the end.
        if (second.size() != first.size() || down(first[copy]) > 95.0f || down(first[copy]) < 5.0f ||
            std::abs(down(first[copy]) - 60.0f) < 8.0f)
        {
          continue;
        }
        const float speed = (down(second[copy]) - down(first[copy])) / 0.02f;
        Assert::IsTrue(speed > 0.5f && speed < 3.0f);
        ++compared;
        if (off(first[copy]) > 3.5f)
        {
          slowestAtTheBank = std::min(slowestAtTheBank, speed);
        }
        else if (off(first[copy]) < 1.0f)
        {
          fastestInTheMiddle = std::max(fastestInTheMiddle, speed);
        }
      }
    }
    Assert::IsTrue(compared >= 60);
    Assert::IsTrue(fastestInTheMiddle > slowestAtTheBank + 0.5f);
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
    const Game::FallWater water(river);
    Game::FallCopies copies;
    water.At(100.0, copies);
    const std::size_t streaks = copies.at(std::to_underlying(Game::FallPieceKind::StreakWhite)).size() +
                                copies.at(std::to_underlying(Game::FallPieceKind::StreakShade)).size();
    Assert::IsTrue(streaks > 120);
    for (const Game::FallPieceKind kind : {Game::FallPieceKind::StreakWhite, Game::FallPieceKind::StreakShade})
    {
      for (const Neuron::MeshCopy& copy : copies.at(std::to_underlying(kind)))
      {
        // Every streak lies over the bed, and not deeper in the water than it is thick nor in the air.
        const float bed = land->GroundMeters(copy.placeMeters.x, copy.placeMeters.z);
        Assert::IsTrue(copy.placeMeters.y > bed - 0.05f && copy.placeMeters.y < bed + 1.0f);
      }
    }
  }
};

} // namespace GameAppTests
