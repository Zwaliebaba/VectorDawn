#include "pch.h"

#include "Arena.h"
#include "Tuning.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <random>
#include <utility>
#include <vector>

using namespace DirectX;
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameCommonTests
{

namespace
{

// A random sequence that is the same every time, so that a failure can be had again.
[[nodiscard]] std::mt19937 SameEveryTime(std::uint32_t _seed)
{
  return std::mt19937(_seed);
}

} // namespace

TEST_CLASS(ArenaTests)
{
public:
  TEST_METHOD(HeightFollowsBothTrianglesOfACell)
  {
    // One cell of two meters, with only the far-right corner raised.
    const Game::Heightfield field({.cellsX = 1, .cellsZ = 1, .spacingMeters = 2.0f}, {0.0f, 0.0f, 0.0f, 4.0f});
    Assert::AreEqual(0.0f, field.HeightMeters(0.0f, 0.0f), 1.0e-5f);
    Assert::AreEqual(4.0f, field.HeightMeters(2.0f, 2.0f), 1.0e-5f);
    Assert::AreEqual(2.0f, field.HeightMeters(1.0f, 1.0f), 1.0e-5f); // on the diagonal
    Assert::AreEqual(1.0f, field.HeightMeters(2.0f, 0.5f), 1.0e-5f); // the near-right triangle
    Assert::AreEqual(1.0f, field.HeightMeters(0.5f, 2.0f), 1.0e-5f); // the far-left triangle
    Assert::AreEqual(4.0f, field.HeightMeters(9.0f, 9.0f), 1.0e-5f); // outside takes the edge
  }

  TEST_METHOD(RayFindsLevelGround)
  {
    const Game::Heightfield field = Game::Heightfield::Flat({.cellsX = 20, .cellsZ = 20, .spacingMeters = 2.0f}, 1.0f);
    // From four meters above the ground, down at 45 degrees.
    const XMVECTOR direction = XMVector3Normalize(XMVectorSet(0.0f, -1.0f, 1.0f, 0.0f));
    const float meters = field.RayMeters(XMVectorSet(20.0f, 5.0f, 10.0f, 0.0f), direction, 100.0f).value_or(-1.0f);
    Assert::AreEqual(5.657f, meters, 0.01f);
    Assert::IsFalse(field.RayMeters(XMVectorSet(20.0f, 5.0f, 10.0f, 0.0f), XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f), 100.0f).has_value());
    Assert::IsFalse(field.RayMeters(XMVectorSet(20.0f, 5.0f, 10.0f, 0.0f), direction, 3.0f).has_value());
  }

  TEST_METHOD(RayStopsAtCoverBeforeTheGround)
  {
    const Game::Arena arena(Game::Heightfield::Flat({.cellsX = 20, .cellsZ = 20, .spacingMeters = 2.0f}, 0.0f),
                            {Game::Box{.min = {19.0f, 0.0f, 15.0f}, .max = {21.0f, 2.0f, 16.0f}}});
    const float blocked =
      arena.RayMeters(XMVectorSet(20.0f, 1.0f, 10.0f, 0.0f), XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), 100.0f).value_or(-1.0f);
    Assert::AreEqual(5.0f, blocked, 1.0e-4f);
    Assert::IsFalse(arena.RayMeters(XMVectorSet(20.0f, 3.0f, 10.0f, 0.0f), XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), 20.0f).has_value());
  }

  TEST_METHOD(ACharacterIsPushedOutOfCover)
  {
    const Game::Arena arena(Game::Heightfield::Flat({.cellsX = 20, .cellsZ = 20, .spacingMeters = 2.0f}, 0.0f),
                            {Game::Box{.min = {19.0f, 0.0f, 15.0f}, .max = {21.0f, 2.0f, 16.0f}}});
    const XMVECTOR pushed = arena.KeepClear(XMVectorSet(20.0f, 0.0f, 14.9f, 0.0f));
    Assert::AreEqual(15.0f - Game::CHARACTER_RADIUS_METERS, XMVectorGetZ(pushed), 1.0e-4f);
    Assert::AreEqual(20.0f, XMVectorGetX(pushed), 1.0e-4f);
    // On top of it there is nothing to be pushed out of, and the top is the floor.
    const XMVECTOR onTop = arena.KeepClear(XMVectorSet(20.0f, 2.0f, 15.5f, 0.0f));
    Assert::AreEqual(15.5f, XMVectorGetZ(onTop), 1.0e-4f);
    Assert::AreEqual(2.0f, arena.FloorMeters(XMVectorSet(20.0f, 2.0f, 15.5f, 0.0f)), 1.0e-4f);
    Assert::AreEqual(0.0f, arena.FloorMeters(XMVectorSet(20.0f, 0.0f, 15.5f, 0.0f)), 1.0e-4f);
  }

  TEST_METHOD(TheArenaAnswersAsIfItReadEveryBox)
  {
    // What the arena says from the squares its boxes stand in (ADR-058), against the same questions asked of
    // every box in turn, which is how it answered before. Rolling ground with boxes of every size on it, some
    // of them touching and some on top of each other.
    constexpr std::uint32_t CELLS = 150;
    std::vector<float> heights;
    for (std::uint32_t z = 0; z <= CELLS; ++z)
    {
      for (std::uint32_t x = 0; x <= CELLS; ++x)
      {
        heights.push_back(2.0f * std::sin(static_cast<float>(x) * 0.07f) * std::cos(static_cast<float>(z) * 0.05f));
      }
    }
    Game::Heightfield ground({.cellsX = CELLS, .cellsZ = CELLS, .spacingMeters = 2.0f, .originXMeters = -150.0f, .originZMeters = -150.0f},
                             std::move(heights));
    std::mt19937 scatter = SameEveryTime(41);
    std::uniform_real_distribution<float> where(-120.0f, 120.0f);
    std::uniform_real_distribution<float> size(0.2f, 9.0f);
    std::vector<Game::Box> cover;
    for (std::uint32_t index = 0; index < 400; ++index)
    {
      // Every fourth box stands against the one before it, so that one push leads into the next.
      const bool against = index % 4 == 3;
      const float x = against ? cover.back().max.x - 0.2f : where(scatter);
      const float z = against ? cover.back().min.z + 0.3f : where(scatter);
      const float base = ground.HeightMeters(x, z) - 0.5f;
      cover.push_back({.min = {x, base, z}, .max = {x + size(scatter), base + size(scatter) * 0.5f, z + size(scatter)}});
    }
    const Game::Arena arena(std::move(ground), std::move(cover));
    const auto canStandOn = [](const Game::Box& _box, float _feetMeters) { return _feetMeters + Game::STEP_HEIGHT_METERS >= _box.max.y; };
    const auto floorOfAll = [&](FXMVECTOR _feet)
    {
      float floorMeters = arena.Ground().HeightMeters(XMVectorGetX(_feet), XMVectorGetZ(_feet));
      for (const Game::Box& box : arena.Cover())
      {
        const bool over = XMVectorGetX(_feet) >= box.min.x && XMVectorGetX(_feet) <= box.max.x && XMVectorGetZ(_feet) >= box.min.z &&
                          XMVectorGetZ(_feet) <= box.max.z;
        if (over && canStandOn(box, XMVectorGetY(_feet)))
        {
          floorMeters = std::max(floorMeters, box.max.y);
        }
      }
      return floorMeters;
    };
    const auto clearOfAll = [&](FXMVECTOR _feet)
    {
      XMVECTOR feet = _feet;
      for (const Game::Box& box : arena.Cover())
      {
        const float feetMeters = XMVectorGetY(feet);
        if (feetMeters >= box.max.y || feetMeters + Game::CHARACTER_HEIGHT_METERS <= box.min.y || canStandOn(box, feetMeters))
        {
          continue;
        }
        const XMVECTOR away =
          XMVectorSetY(XMVectorSubtract(feet, XMVectorClamp(feet, XMLoadFloat3(&box.min), XMLoadFloat3(&box.max))), 0.0f);
        const float distanceSquared = XMVectorGetX(XMVector3LengthSq(away));
        if (distanceSquared >= Game::CHARACTER_RADIUS_METERS * Game::CHARACTER_RADIUS_METERS)
        {
          continue;
        }
        if (distanceSquared > 1.0e-8f)
        {
          const float distance = std::sqrt(distanceSquared);
          feet = XMVectorAdd(feet, XMVectorScale(away, (Game::CHARACTER_RADIUS_METERS - distance) / distance));
          continue;
        }
        const float toMinX = XMVectorGetX(feet) - box.min.x;
        const float toMaxX = box.max.x - XMVectorGetX(feet);
        const float toMinZ = XMVectorGetZ(feet) - box.min.z;
        const float toMaxZ = box.max.z - XMVectorGetZ(feet);
        const float nearest = std::min({toMinX, toMaxX, toMinZ, toMaxZ});
        if (nearest == toMinX)
        {
          feet = XMVectorSetX(feet, box.min.x - Game::CHARACTER_RADIUS_METERS);
        }
        else if (nearest == toMaxX)
        {
          feet = XMVectorSetX(feet, box.max.x + Game::CHARACTER_RADIUS_METERS);
        }
        else if (nearest == toMinZ)
        {
          feet = XMVectorSetZ(feet, box.min.z - Game::CHARACTER_RADIUS_METERS);
        }
        else
        {
          feet = XMVectorSetZ(feet, box.max.z + Game::CHARACTER_RADIUS_METERS);
        }
      }
      return arena.KeepInside(feet);
    };
    const auto rayThroughAll = [&](FXMVECTOR _origin, FXMVECTOR _direction, float _maxMeters)
    {
      std::optional<float> nearest = arena.Ground().RayMeters(_origin, _direction, _maxMeters);
      for (const Game::Box& box : arena.Cover())
      {
        const std::optional<float> hit = Game::RayBoxMeters(_origin, _direction, nearest.value_or(_maxMeters), box);
        if (hit.has_value())
        {
          nearest = hit;
        }
      }
      return nearest;
    };

    Assert::IsTrue(arena.Cover().size() > 10);
    std::mt19937 chance = SameEveryTime(23);
    std::uniform_real_distribution<float> spread(-1.0f, 1.0f);
    std::uint32_t pushed = 0;
    std::uint32_t stopped = 0;
    for (std::uint32_t look = 0; look < 40000; ++look)
    {
      // Around a box, since most of the field has none: beside it, in it, on it and over it.
      const Game::Box& box = arena.Cover()[look % arena.Cover().size()];
      const float x = (box.min.x + box.max.x) * 0.5f + spread(chance) * ((box.max.x - box.min.x) * 0.5f + 3.0f);
      const float z = (box.min.z + box.max.z) * 0.5f + spread(chance) * ((box.max.z - box.min.z) * 0.5f + 3.0f);
      const float y = arena.Ground().HeightMeters(x, z) + (look % 3 == 0 ? (spread(chance) + 1.0f) * 2.0f : 0.0f);
      const XMVECTOR feet = XMVectorSet(x, y, z, 0.0f);
      Assert::AreEqual(floorOfAll(feet), arena.FloorMeters(feet), 0.0f);
      const XMVECTOR expected = clearOfAll(feet);
      const XMVECTOR clear = arena.KeepClear(feet);
      Assert::IsTrue(XMVector3Equal(expected, clear));
      pushed += XMVector3Equal(clear, feet) ? 0U : 1U;

      const XMVECTOR direction = XMVector3Normalize(XMVectorSet(spread(chance), spread(chance) * 0.2f, spread(chance), 0.0f));
      const XMVECTOR origin = XMVectorSet(x, y + 1.5f, z, 0.0f);
      const std::optional<float> expectedHit = rayThroughAll(origin, direction, 120.0f);
      const std::optional<float> hit = arena.RayMeters(origin, direction, 120.0f);
      Assert::AreEqual(expectedHit.has_value(), hit.has_value());
      if (hit.has_value())
      {
        Assert::AreEqual(*expectedHit, *hit, 0.0f);
        ++stopped;
      }
    }
    // The places are worth something only when many are pushed and many are not, and many rays are stopped.
    Assert::IsTrue(pushed > 4000 && pushed < 36000);
    Assert::IsTrue(stopped > 4000);
  }
};

} // namespace GameCommonTests
