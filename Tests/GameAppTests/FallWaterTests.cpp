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

constexpr std::array<Game::FallPieceKind, 3> SLABS{Game::FallPieceKind::SlabWhite, Game::FallPieceKind::SlabShade,
                                                   Game::FallPieceKind::SlabLight};

[[nodiscard]] std::size_t SlabsIn(const Game::FallCopies& _copies)
{
  std::size_t count = 0;
  for (const Game::FallPieceKind kind : SLABS)
  {
    count += _copies.at(std::to_underlying(kind)).size();
  }
  return count;
}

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

  TEST_METHOD(ASlabHangsFromItsOriginAndIsAsWideAndTallAsSaid)
  {
    float lowest = 0.0f;
    float highest = -100.0f;
    float widest = 0.0f;
    for (const Neuron::MeshVertex& vertex : Game::MakeFallPieceVertices(Game::FallPieceKind::SlabShade))
    {
      lowest = std::min(lowest, vertex.position.y);
      highest = std::max(highest, vertex.position.y);
      widest = std::max(widest, std::abs(vertex.position.x));
    }
    Assert::AreEqual(-Game::FALL_SLAB_TALL_METERS, lowest);
    Assert::AreEqual(0.0f, highest);
    Assert::AreEqual(Game::FALL_SLAB_WIDE_METERS * 0.5f, widest);
  }

  TEST_METHOD(TheSlabsStayBetweenTheLipAndTheFootAndWithinTheFall)
  {
    const Game::FallWater water({&FALL, 1});
    Game::FallCopies copies;
    std::size_t most = 0;
    std::size_t fewest = 100000;
    for (int step = 0; step < 600; ++step)
    {
      water.At(static_cast<double>(step) * 0.05, copies);
      most = std::max(most, SlabsIn(copies));
      fewest = std::min(fewest, SlabsIn(copies));
      for (const Game::FallPieceKind kind : SLABS)
      {
        Assert::IsTrue(copies.at(std::to_underlying(kind)).size() <= water.MostCopies(kind));
        for (const Neuron::MeshCopy& copy : copies.at(std::to_underlying(kind)))
        {
          // Its upper edge is under the lip, its lower edge over the foot but for the lean of the fall, and it is no
          // larger than its column is wide.
          Assert::IsTrue(copy.placeMeters.y <= FALL.lipMeters.y + 1.0e-3f);
          Assert::IsTrue(copy.placeMeters.y - copy.scale * Game::FALL_SLAB_TALL_METERS >= FALL.footMeters - 0.2f);
          Assert::IsTrue(copy.scale > 0.0f && copy.scale * Game::FALL_SLAB_WIDE_METERS <= 12.0f / 11.0f + 1.0e-3f);
          Assert::IsTrue(std::abs(copy.placeMeters.x) <= FALL.halfWidthMeters);
          // Before the rock and not in it: out from the lip, and no farther than where it lands and its own way out.
          Assert::IsTrue(copy.placeMeters.z < 0.0f && copy.placeMeters.z > -FALL.runMeters - 1.2f);
        }
      }
    }
    // Eleven columns, each with slabs enough for its whole height: the fall is never bare and never one sheet.
    Assert::IsTrue(fewest >= 33);
    Assert::IsTrue(most <= water.MostCopies(SLABS[0]) + water.MostCopies(SLABS[1]) + water.MostCopies(SLABS[2]));
    Assert::IsTrue(most >= 44);
  }

  TEST_METHOD(TheWaterMovesDownAndTheSameTimeGivesTheSameWater)
  {
    const Game::FallWater water({&FALL, 1});
    Game::FallCopies before;
    Game::FallCopies again;
    Game::FallCopies after;
    water.At(12.5, before);
    water.At(12.5, again);
    water.At(12.52, after);
    std::size_t lower = 0;
    std::size_t compared = 0;
    std::array<float, 16> speeds{};
    std::size_t speedCount = 0;
    for (const Game::FallPieceKind kind : SLABS)
    {
      const std::vector<Neuron::MeshCopy>& first = before.at(std::to_underlying(kind));
      const std::vector<Neuron::MeshCopy>& second = after.at(std::to_underlying(kind));
      Assert::AreEqual(first.size(), again.at(std::to_underlying(kind)).size());
      for (std::size_t copy = 0; copy < first.size(); ++copy)
      {
        Assert::AreEqual(first[copy].placeMeters.y, again.at(std::to_underlying(kind))[copy].placeMeters.y);
      }
      // A fiftieth of a second on, nearly every slab is the one it was, a little lower.
      for (const Neuron::MeshCopy& copy : first)
      {
        const auto same = std::ranges::find_if(
          second, [&](const Neuron::MeshCopy& _other)
          { return _other.placeMeters.x == copy.placeMeters.x && std::abs(_other.placeMeters.y - copy.placeMeters.y) < 0.5f; });
        if (same == second.end())
        {
          continue;
        }
        ++compared;
        lower += same->placeMeters.y < copy.placeMeters.y ? 1 : 0;
        const float speed = (copy.placeMeters.y - same->placeMeters.y) / 0.02f;
        if (std::ranges::none_of(speeds.begin(), speeds.begin() + static_cast<std::ptrdiff_t>(speedCount),
                                 [&](float _known) { return std::abs(_known - speed) < 0.05f; }) &&
            speedCount < speeds.size())
        {
          speeds.at(speedCount++) = speed;
        }
      }
    }
    Assert::IsTrue(compared >= 30);
    Assert::AreEqual(compared, lower);
    // The columns slide at speeds of their own.
    Assert::IsTrue(speedCount >= 6);
  }

  TEST_METHOD(ShardsLeapWhereTheWaterLandsAndComeBackDown)
  {
    const Game::FallWater water({&FALL, 1});
    Assert::IsTrue(water.MostCopies(Game::FallPieceKind::Shard) >= 20);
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

  TEST_METHOD(ASlabIsTurnedSoThatItsWidthLiesAlongTheFall)
  {
    // A fall that runs to the north-east and comes down toward the south-east.
    Game::Fall turned = FALL;
    turned.along = {0.6f, 0.8f};
    turned.outward = {0.8f, -0.6f};
    const Game::FallWater water({&turned, 1});
    Game::FallCopies copies;
    water.At(7.0, copies);
    Assert::IsTrue(SlabsIn(copies) > 0);
    for (const Game::FallPieceKind kind : SLABS)
    {
      for (const Neuron::MeshCopy& copy : copies.at(std::to_underlying(kind)))
      {
        const XMFLOAT3 wide = Neuron::TurnedInCopy(copy, {1.0f, 0.0f, 0.0f});
        Assert::AreEqual(0.6f, wide.x, 1.0e-4f);
        Assert::AreEqual(0.8f, wide.z, 1.0e-4f);
        // And it is out before the lip, the way the water goes.
        const float out =
          (copy.placeMeters.x - turned.lipMeters.x) * turned.outward.x + (copy.placeMeters.z - turned.lipMeters.z) * turned.outward.y;
        Assert::IsTrue(out > 0.0f);
      }
    }
  }

  TEST_METHOD(AFallThatDoesNotComeDownHasNoWater)
  {
    Game::Fall level = FALL;
    level.footMeters = level.lipMeters.y;
    const Game::FallWater water({&level, 1});
    Game::FallCopies copies;
    water.At(3.0, copies);
    Assert::AreEqual(std::size_t{0}, SlabsIn(copies));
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
    const Game::FallWater water(land->Falls());
    Game::FallCopies copies;
    water.At(100.0, copies);
    Assert::IsTrue(SlabsIn(copies) > 100);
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
    Assert::AreEqual(std::size_t{0}, water.MostCopies(Game::FallPieceKind::SlabWhite));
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
