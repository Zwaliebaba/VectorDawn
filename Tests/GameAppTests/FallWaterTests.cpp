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
    Assert::AreEqual(1.0f, cascades[0].scale);
    // It lands three meters from where the river starts, so in the river's water.
    Assert::AreEqual(1.0f, cascades[0].hasPool);
    Assert::AreEqual(2.4f, cascades[0].poolMeters);
    Assert::AreEqual(0.0f, Game::CascadesOf({&FALL, 1}).front().hasPool);
  }

  TEST_METHOD(TheSameTimeGivesTheSameWater)
  {
    const Game::FallWater water({&FALL, 1});
    Game::FallCopies before;
    Game::FallCopies again;
    water.At(12.5, before);
    water.At(3.0, again);
    water.At(12.5, again);
    const std::vector<Neuron::MeshCopy>& first = before.at(std::to_underlying(Game::FallPieceKind::Shard));
    const std::vector<Neuron::MeshCopy>& second = again.at(std::to_underlying(Game::FallPieceKind::Shard));
    Assert::IsTrue(first.size() == second.size());
    for (std::size_t copy = 0; copy < first.size(); ++copy)
    {
      Assert::AreEqual(first[copy].placeMeters.y, second[copy].placeMeters.y);
    }
  }

  TEST_METHOD(ShardsLeapWhereTheWaterLandsAndComeBackDown)
  {
    const Game::FallWater water({&FALL, 1});
    Assert::IsTrue(water.MostCopies(Game::FallPieceKind::Shard) == 420);
    Game::FallCopies copies;
    std::size_t seen = 0;
    float highest = FALL.footMeters;
    for (int step = 0; step < 400; ++step)
    {
      water.At(static_cast<double>(step) * 0.05, copies);
      const std::vector<Neuron::MeshCopy>& shards = copies.at(std::to_underlying(Game::FallPieceKind::Shard));
      seen += shards.size();
      for (const Neuron::MeshCopy& shard : shards)
      {
        Assert::IsTrue(shard.placeMeters.y >= FALL.footMeters - 1.0e-3f);
        Assert::IsTrue(shard.placeMeters.y < FALL.footMeters + 2.5f);
        Assert::IsTrue(shard.placeMeters.z < -FALL.runMeters && shard.placeMeters.z > -FALL.runMeters - 6.0f);
        Assert::IsTrue(std::abs(shard.placeMeters.x) < FALL.halfWidthMeters * 1.1f + 1.5f);
        highest = std::max(highest, shard.placeMeters.y);
      }
    }
    Assert::IsTrue(seen > std::size_t{2000});
    Assert::IsTrue(highest > FALL.footMeters + 0.3f);
  }

  TEST_METHOD(AFallThatDoesNotComeDownHasNoWater)
  {
    Game::Fall level = FALL;
    level.footMeters = level.lipMeters.y;
    Assert::IsTrue(Game::CascadesOf({&level, 1}).empty());
    Assert::AreEqual(std::size_t{0}, Game::FallWater({&level, 1}).MostCopies(Game::FallPieceKind::Shard));
    Assert::AreEqual(std::size_t{0}, Game::FallWater({}).MostCopies(Game::FallPieceKind::Shard));
  }

  TEST_METHOD(TheDeployedLandHasTwoFallsThatComeOverRockAndLandOnIt)
  {
    const std::optional<Game::Arena> land = Game::LoadLandscapeArena(Game::FindLandscapeDirectory(FindGameAssetRoot()));
    if (!land.has_value())
    {
      Assert::Fail(L"The landscape is not deployed.");
      return;
    }
    Assert::AreEqual(std::size_t{2}, land->Falls().size());
    for (const Game::Fall& fall : land->Falls())
    {
      // The lip is at the height of the land behind it, within the water's own depth and the rise of the rock there,
      // and where the water lands the ground is near.
      const float behind = land->GroundMeters(fall.lipMeters.x - fall.outward.x * 2.0f, fall.lipMeters.z - fall.outward.y * 2.0f);
      const float landing =
        land->GroundMeters(fall.lipMeters.x + fall.outward.x * fall.runMeters, fall.lipMeters.z + fall.outward.y * fall.runMeters);
      Assert::IsTrue(std::abs(fall.lipMeters.y - behind) < 3.0f);
      Assert::IsTrue(std::abs(fall.footMeters - landing) < 3.0f);
      Assert::IsTrue(fall.lipMeters.y - fall.footMeters > 10.0f);
    }
    // The far one is larger all over and lands on rock; the near one lands in the river.
    const std::vector<Neuron::Cascade> cascades = Game::CascadesOf(land->Falls(), land->River());
    Assert::IsTrue(cascades.size() == 2);
    Assert::IsTrue(cascades[0].scale > 2.0f && cascades[0].hasPool == 0.0f);
    Assert::IsTrue(cascades[1].scale == 1.0f && cascades[1].hasPool == 1.0f);
    Assert::IsTrue(cascades[1].poolMeters > cascades[1].footMeters);
  }

  TEST_METHOD(StreaksDriftDownTheRiverFasterInItsMiddleAndStayOnItsWater)
  {
    // A river 12 m wide that runs 60 m east and then 40 m south, and comes down 2 m on its way.
    const std::array<Game::RiverPoint, 3> river{{{.xMeters = 0.0f, .zMeters = 0.0f, .halfWidthMeters = 6.0f, .waterMeters = 5.0f},
                                                 {.xMeters = 60.0f, .zMeters = 0.0f, .halfWidthMeters = 6.0f, .waterMeters = 4.0f},
                                                 {.xMeters = 60.0f, .zMeters = -40.0f, .halfWidthMeters = 6.0f, .waterMeters = 3.0f}}};
    const Game::FallWater water({}, river);
    const std::size_t all = water.MostCopies(Game::FallPieceKind::StreakWhite) + water.MostCopies(Game::FallPieceKind::StreakShade);
    Assert::IsTrue(all >= 100);
    Assert::AreEqual(std::size_t{0}, water.MostCopies(Game::FallPieceKind::Shard));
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
    const Game::FallWater water(land->Falls(), river);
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
