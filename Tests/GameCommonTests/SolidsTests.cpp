#include "pch.h"

#include "Solids.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <vector>

using namespace DirectX;
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameCommonTests
{

namespace
{

constexpr float FIELD_METERS = 300.0f;

struct Town
{
  std::vector<Game::Box> boxes;
  std::vector<Game::TurnedBox> turnedBoxes;
  std::vector<Game::SolidTriangle> triangles;
};

// A random sequence that is the same every time, so that a failure can be had again.
[[nodiscard]] std::mt19937 SameEveryTime(std::uint32_t _seed)
{
  return std::mt19937(_seed);
}

// Solids scattered over a field, the same ones every time.
[[nodiscard]] Town MakeTown(std::uint32_t _seed)
{
  std::mt19937 chance = SameEveryTime(_seed);
  std::uniform_real_distribution<float> place(-FIELD_METERS, FIELD_METERS);
  std::uniform_real_distribution<float> size(0.5f, 14.0f);
  std::uniform_real_distribution<float> turn(-3.1f, 3.1f);
  Town town;
  for (std::uint32_t index = 0; index < 120; ++index)
  {
    const XMFLOAT3 least{place(chance), size(chance) - 2.0f, place(chance)};
    town.boxes.push_back({.min = least, .max = {least.x + size(chance), least.y + size(chance), least.z + size(chance)}});
    town.turnedBoxes.push_back({.centerMeters = {place(chance), size(chance), place(chance)},
                                .halfMeters = {size(chance), size(chance), size(chance)},
                                .yawRadians = turn(chance)});
    const XMFLOAT3 corner{place(chance), size(chance), place(chance)};
    town.triangles.push_back({.first = corner,
                              .second = {corner.x + size(chance) * 2.0f, corner.y + size(chance) - 7.0f, corner.z + size(chance) - 7.0f},
                              .third = {corner.x + size(chance) - 7.0f, corner.y + size(chance) - 7.0f, corner.z + size(chance) * 2.0f}});
  }
  return town;
}

// The nearest solid along a ray, by asking every one of them.
[[nodiscard]] std::optional<float> XM_CALLCONV RayThroughAll(const Town& _town, FXMVECTOR _origin, FXMVECTOR _direction, float _maxMeters)
{
  std::optional<float> nearest;
  const auto take = [&](std::optional<float> _hit)
  {
    if (_hit.has_value() && (!nearest.has_value() || *_hit < *nearest))
    {
      nearest = _hit;
    }
  };
  for (const Game::Box& box : _town.boxes)
  {
    take(Game::RayBoxMeters(_origin, _direction, _maxMeters, box));
  }
  for (const Game::TurnedBox& box : _town.turnedBoxes)
  {
    take(Game::RayTurnedBoxMeters(_origin, _direction, _maxMeters, box));
  }
  for (const Game::SolidTriangle& triangle : _town.triangles)
  {
    take(Game::RayTriangleMeters(_origin, _direction, _maxMeters, triangle));
  }
  return nearest;
}

} // namespace

TEST_CLASS(SolidsTests)
{
public:
  TEST_METHOD(ABoxThatIsNotTurnedIsHitAsABoxAlongTheAxes)
  {
    const Game::Box box{.min = {2.0f, 0.0f, 10.0f}, .max = {6.0f, 3.0f, 12.0f}};
    const Game::TurnedBox turned{.centerMeters = {4.0f, 1.5f, 11.0f}, .halfMeters = {2.0f, 1.5f, 1.0f}, .yawRadians = 0.0f};
    const XMVECTOR origin = XMVectorSet(3.0f, 1.0f, 0.0f, 0.0f);
    const XMVECTOR direction = XMVector3Normalize(XMVectorSet(0.1f, 0.05f, 1.0f, 0.0f));
    const std::optional<float> plain = Game::RayBoxMeters(origin, direction, 100.0f, box);
    const std::optional<float> hit = Game::RayTurnedBoxMeters(origin, direction, 100.0f, turned);
    Assert::IsTrue(plain.has_value() && hit.has_value());
    Assert::AreEqual(*plain, *hit, 0.0001f);
  }

  TEST_METHOD(AQuarterTurnToTheRightPutsTheFrontTowardEast)
  {
    // Long toward its front and thin across: turned right by a quarter it is long toward +X (ADR-007).
    const Game::TurnedBox box{.centerMeters = {0.0f, 1.0f, 0.0f}, .halfMeters = {1.0f, 1.0f, 8.0f}, .yawRadians = XM_PIDIV2};
    const XMVECTOR south = XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f);
    // A ray going north 6 m east of the middle meets its long side, 1 m short of the middle line.
    const std::optional<float> hit = Game::RayTurnedBoxMeters(XMVectorSet(6.0f, 1.0f, -10.0f, 0.0f), south, 100.0f, box);
    Assert::IsTrue(hit.has_value());
    Assert::AreEqual(9.0f, *hit, 0.0001f);
    // And 9 m east of the middle it passes the end of the box.
    Assert::IsFalse(Game::RayTurnedBoxMeters(XMVectorSet(9.0f, 1.0f, -10.0f, 0.0f), south, 100.0f, box).has_value());
  }

  TEST_METHOD(ABoxTurnedAnEighthIsHitOnItsCorner)
  {
    // A square of 2 m turned by 45 degrees shows a corner to the south, the square root of two from its middle.
    const Game::TurnedBox box{.centerMeters = {0.0f, 1.0f, 0.0f}, .halfMeters = {1.0f, 1.0f, 1.0f}, .yawRadians = XM_PIDIV4};
    const std::optional<float> hit =
      Game::RayTurnedBoxMeters(XMVectorSet(0.0f, 1.0f, -10.0f, 0.0f), XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), 100.0f, box);
    Assert::IsTrue(hit.has_value());
    Assert::AreEqual(10.0f - std::sqrt(2.0f), *hit, 0.0001f);
  }

  TEST_METHOD(ATriangleStopsARayFromEitherSideAndOnlyWithinItsEdges)
  {
    const Game::SolidTriangle deck{.first = {0.0f, 5.0f, 0.0f}, .second = {10.0f, 5.0f, 0.0f}, .third = {0.0f, 5.0f, 10.0f}};
    const XMVECTOR up = XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
    const XMVECTOR down = XMVectorNegate(up);
    const std::optional<float> fromBelow = Game::RayTriangleMeters(XMVectorSet(2.0f, 0.0f, 2.0f, 0.0f), up, 100.0f, deck);
    const std::optional<float> fromAbove = Game::RayTriangleMeters(XMVectorSet(2.0f, 9.0f, 2.0f, 0.0f), down, 100.0f, deck);
    Assert::IsTrue(fromBelow.has_value() && fromAbove.has_value());
    Assert::AreEqual(5.0f, *fromBelow, 0.0001f);
    Assert::AreEqual(4.0f, *fromAbove, 0.0001f);
    // Past the long edge, short of it in reach, and going away from it.
    Assert::IsFalse(Game::RayTriangleMeters(XMVectorSet(6.0f, 0.0f, 6.0f, 0.0f), up, 100.0f, deck).has_value());
    Assert::IsFalse(Game::RayTriangleMeters(XMVectorSet(2.0f, 0.0f, 2.0f, 0.0f), up, 4.9f, deck).has_value());
    Assert::IsFalse(Game::RayTriangleMeters(XMVectorSet(2.0f, 0.0f, 2.0f, 0.0f), down, 100.0f, deck).has_value());
    // Along its own flat it is missed.
    Assert::IsFalse(
      Game::RayTriangleMeters(XMVectorSet(-5.0f, 5.0f, 2.0f, 0.0f), XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f), 100.0f, deck).has_value());
  }

  TEST_METHOD(ARayThroughTheSquaresFindsWhatAskingEverySolidFinds)
  {
    const Town town = MakeTown(7);
    const Game::Solids solids(town.boxes, town.turnedBoxes, town.triangles);
    std::mt19937 chance = SameEveryTime(11);
    std::uniform_real_distribution<float> place(-FIELD_METERS * 1.3f, FIELD_METERS * 1.3f);
    std::uniform_real_distribution<float> height(-3.0f, 30.0f);
    std::uniform_real_distribution<float> part(-1.0f, 1.0f);
    std::uniform_real_distribution<float> reach(1.0f, 500.0f);
    std::uint32_t hits = 0;
    for (std::uint32_t ray = 0; ray < 20000; ++ray)
    {
      const XMVECTOR origin = XMVectorSet(place(chance), height(chance), place(chance), 0.0f);
      // Every eighth ray runs along an axis, where a line on a grid is easiest to get wrong.
      XMVECTOR direction = XMVectorSet(part(chance), part(chance) * 0.3f, part(chance), 0.0f);
      if (ray % 8 == 0)
      {
        direction = ray % 16 == 0 ? XMVectorSet(part(chance) < 0.0f ? -1.0f : 1.0f, 0.0f, 0.0f, 0.0f)
                                  : XMVectorSet(0.0f, ray % 32 == 8 ? -1.0f : 0.0f, ray % 32 == 8 ? 0.0f : 1.0f, 0.0f);
      }
      direction = XMVector3Normalize(direction);
      const float maxMeters = reach(chance);
      const std::optional<float> expected = RayThroughAll(town, origin, direction, maxMeters);
      const std::optional<float> found = solids.RayMeters(origin, direction, maxMeters);
      Assert::AreEqual(expected.has_value(), found.has_value());
      if (expected.has_value())
      {
        Assert::AreEqual(*expected, *found, 0.0f);
        ++hits;
      }
    }
    // The rays are worth something only when many of them hit and many miss.
    Assert::IsTrue(hits > 2000 && hits < 18000);
  }

  TEST_METHOD(NoSolidsStopNothing)
  {
    const Game::Solids solids;
    Assert::IsFalse(solids.RayMeters(XMVectorZero(), XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), 100.0f).has_value());
    std::array<std::uint32_t, 4> near{};
    Assert::AreEqual(std::size_t{0}, solids.BoxesNear(0.0f, 0.0f, 1.0f, near));
  }

  TEST_METHOD(TheBoxesNearAPlaceAreAllThatReachItEachOnceAndInOrder)
  {
    const Town town = MakeTown(3);
    const Game::Solids solids(town.boxes, town.turnedBoxes, town.triangles);
    std::mt19937 chance = SameEveryTime(5);
    std::uniform_real_distribution<float> place(-FIELD_METERS * 1.2f, FIELD_METERS * 1.2f);
    constexpr float REACH_METERS = 0.6f;
    for (std::uint32_t look = 0; look < 5000; ++look)
    {
      const float x = place(chance);
      const float z = place(chance);
      std::array<std::uint32_t, 64> near{};
      const std::size_t count = solids.BoxesNear(x, z, REACH_METERS, near);
      Assert::IsTrue(count <= near.size());
      Assert::IsTrue(std::is_sorted(near.begin(), near.begin() + static_cast<std::ptrdiff_t>(count)));
      Assert::IsTrue(std::adjacent_find(near.begin(), near.begin() + static_cast<std::ptrdiff_t>(count)) ==
                     near.begin() + static_cast<std::ptrdiff_t>(count));
      for (std::uint32_t box = 0; box < town.boxes.size(); ++box)
      {
        const Game::Box& bounds = town.boxes[box];
        const bool reaches = x + REACH_METERS >= bounds.min.x && x - REACH_METERS <= bounds.max.x && z + REACH_METERS >= bounds.min.z &&
                             z - REACH_METERS <= bounds.max.z;
        if (reaches)
        {
          Assert::IsTrue(std::find(near.begin(), near.begin() + static_cast<std::ptrdiff_t>(count), box) !=
                         near.begin() + static_cast<std::ptrdiff_t>(count));
        }
      }
    }
  }

  TEST_METHOD(MoreBoxesThanThereIsRoomForSaysSo)
  {
    std::vector<Game::Box> boxes(10, Game::Box{.min = {0.0f, 0.0f, 0.0f}, .max = {1.0f, 1.0f, 1.0f}});
    const Game::Solids solids(boxes, {}, {});
    std::array<std::uint32_t, 4> near{};
    Assert::AreEqual(near.size() + 1, solids.BoxesNear(0.5f, 0.5f, 0.1f, near));
  }
};

} // namespace GameCommonTests
