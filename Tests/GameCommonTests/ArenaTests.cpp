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

  TEST_METHOD(GroundWithFacetsIsStoodOnAndShotAtWhereTheFacetsAre)
  {
    // A grid that is level at zero, and over the same land one facet pair that rises a meter for every four toward +X.
    const Game::Heightfield::Desc desc{.cellsX = 20, .cellsZ = 20, .spacingMeters = 2.0f};
    const XMFLOAT3 southWest{0.0f, 0.0f, 0.0f};
    const XMFLOAT3 southEast{40.0f, 10.0f, 0.0f};
    const XMFLOAT3 northWest{0.0f, 0.0f, 40.0f};
    const XMFLOAT3 northEast{40.0f, 10.0f, 40.0f};
    Game::Arena arena(Game::Heightfield::Flat(desc, 0.0f), {});
    Assert::IsFalse(arena.Facets().has_value());
    Assert::AreEqual(0.0f, arena.GroundMeters(20.0f, 20.0f));
    arena.SetFacets(Game::FacetGround(
      {{.first = southWest, .second = northWest, .third = northEast}, {.first = southWest, .second = northEast, .third = southEast}}));

    Assert::IsTrue(arena.Facets().has_value());
    Assert::AreEqual(5.0f, arena.GroundMeters(20.0f, 13.0f), 1.0e-4f);
    Assert::AreEqual(0.25f, arena.GroundSlopeAt(20.0f, 13.0f).x, 1.0e-5f);
    Assert::AreEqual(5.0f, arena.FloorMeters(XMVectorSet(20.0f, 5.0f, 13.0f, 0.0f)), 1.0e-4f);
    // The grid is the facets at its samples: the one in the middle is 20 m along.
    Assert::AreEqual(5.0f, arena.Ground().SampleMeters(10, 10), 1.0e-4f);
    // Straight down from 12 m over the place where the facets are at 5 m.
    const std::optional<float> hit = arena.RayMeters(XMVectorSet(20.0f, 12.0f, 13.0f, 0.0f), XMVectorSet(0.0f, -1.0f, 0.0f, 0.0f), 50.0f);
    Assert::IsTrue(hit.has_value());
    Assert::AreEqual(7.0f, hit.value_or(0.0f), 0.01f);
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

  TEST_METHOD(ACharacterIsPushedOutOfATurnedWall)
  {
    // A wall of 8 m by 1 m, turned an eighth of a turn about the middle of the field.
    const Game::TurnedBox wall{.centerMeters = {20.0f, 1.0f, 20.0f}, .halfMeters = {4.0f, 1.0f, 0.5f}, .yawRadians = XM_PIDIV4};
    const Game::Arena arena(Game::Heightfield::Flat({.cellsX = 20, .cellsZ = 20, .spacingMeters = 2.0f}, 0.0f), {}, {wall}, {});
    // The wall's front is toward +X and +Z. Just inside that face, two meters along the wall from its middle.
    const float along = 2.0f * std::sqrt(0.5f);
    const float out = 0.4f * std::sqrt(0.5f);
    const XMVECTOR feet = XMVectorSet(20.0f + along + out, 0.0f, 20.0f - along + out, 0.0f);
    const XMVECTOR pushed = arena.KeepClear(feet);
    const XMVECTOR seen = Game::IntoTurnedBox(wall, pushed);
    Assert::AreEqual(2.0f, XMVectorGetX(seen), 1.0e-4f);                                 // not along the wall
    Assert::AreEqual(0.5f + Game::CHARACTER_RADIUS_METERS, XMVectorGetZ(seen), 1.0e-4f); // out of its front
    // A place the box around the turned wall holds but the wall does not is left alone, to the last bit.
    const XMVECTOR beside = XMVectorSet(22.5f, 0.0f, 22.5f, 0.0f);
    Assert::IsTrue(XMVector3Equal(beside, arena.KeepClear(beside)));
    // And the wall stops a shot where it stands, not where a box along the axes would.
    const float blocked =
      arena.RayMeters(XMVectorSet(10.0f, 1.0f, 10.0f, 0.0f), XMVector3Normalize(XMVectorSet(1.0f, 0.0f, 1.0f, 0.0f)), 100.0f)
        .value_or(-1.0f);
    Assert::AreEqual(10.0f * std::sqrt(2.0f) - 0.5f, blocked, 1.0e-3f);
  }

  TEST_METHOD(ACharacterStandsOnATurnedBoxItCanStepOnto)
  {
    const Game::TurnedBox step{.centerMeters = {20.0f, 0.1f, 20.0f}, .halfMeters = {4.0f, 0.1f, 0.5f}, .yawRadians = XM_PIDIV4};
    const Game::TurnedBox wall{.centerMeters = {30.0f, 1.0f, 30.0f}, .halfMeters = {4.0f, 1.0f, 0.5f}, .yawRadians = XM_PIDIV4};
    const Game::Arena arena(Game::Heightfield::Flat({.cellsX = 20, .cellsZ = 20, .spacingMeters = 2.0f}, 0.0f), {}, {step, wall}, {});
    const float along = 3.0f * std::sqrt(0.5f);
    Assert::AreEqual(0.2f, arena.FloorMeters(XMVectorSet(20.0f + along, 0.0f, 20.0f - along, 0.0f)), 1.0e-5f);
    // Across the wall's length it is not over it, although the box around the turned step holds the place.
    Assert::AreEqual(0.0f, arena.FloorMeters(XMVectorSet(20.0f + along, 0.0f, 20.0f + along, 0.0f)), 1.0e-5f);
    // A step it can take does not push it; a wall it cannot stand on is no floor from the ground, and is one from its top.
    const XMVECTOR onStep = XMVectorSet(20.0f, 0.0f, 20.0f, 0.0f);
    Assert::IsTrue(XMVector3Equal(onStep, arena.KeepClear(onStep)));
    Assert::AreEqual(0.0f, arena.FloorMeters(XMVectorSet(30.0f, 0.0f, 30.0f, 0.0f)), 1.0e-5f);
    Assert::AreEqual(2.0f, arena.FloorMeters(XMVectorSet(30.0f, 2.0f, 30.0f, 0.0f)), 1.0e-5f);
  }

  TEST_METHOD(ADeckIsAFloorFromAboveAndARoofFromBelow)
  {
    // A bridge of 4 m by 10 m, level at 5 m, as two triangles, and a ramp up to it from the ground at one in two.
    const std::vector<Game::SolidTriangle> decks{
      {.first = {18.0f, 5.0f, 15.0f}, .second = {22.0f, 5.0f, 15.0f}, .third = {22.0f, 5.0f, 25.0f}},
      {.first = {18.0f, 5.0f, 15.0f}, .second = {22.0f, 5.0f, 25.0f}, .third = {18.0f, 5.0f, 25.0f}},
      {.first = {18.0f, 0.0f, 5.0f}, .second = {22.0f, 0.0f, 5.0f}, .third = {22.0f, 5.0f, 15.0f}},
      {.first = {18.0f, 0.0f, 5.0f}, .second = {22.0f, 5.0f, 15.0f}, .third = {18.0f, 5.0f, 15.0f}},
      // And a sheet that stands too steep to be walked, which stops shots only.
      {.first = {30.0f, 0.0f, 10.0f}, .second = {34.0f, 0.0f, 10.0f}, .third = {32.0f, 6.0f, 11.0f}},
    };
    const Game::Arena arena(Game::Heightfield::Flat({.cellsX = 20, .cellsZ = 20, .spacingMeters = 2.0f}, 0.0f), {}, {}, decks);
    // Under the bridge the ground is the floor; on it the bridge is.
    Assert::AreEqual(0.0f, arena.FloorMeters(XMVectorSet(20.0f, 0.0f, 20.0f, 0.0f)), 1.0e-5f);
    Assert::AreEqual(5.0f, arena.FloorMeters(XMVectorSet(20.0f, 5.0f, 20.0f, 0.0f)), 1.0e-5f);
    Assert::AreEqual(5.0f, arena.FloorMeters(XMVectorSet(20.0f, 4.8f, 20.0f, 0.0f)), 1.0e-5f);
    // Up the ramp the floor rises with the feet that follow it.
    float feetMeters = 0.0f;
    for (int step = 0; step < 150; ++step)
    {
      const float z = 5.05f + static_cast<float>(step) * 0.1f;
      feetMeters = arena.FloorMeters(XMVectorSet(20.0f, feetMeters, z, 0.0f));
    }
    Assert::AreEqual(5.0f, feetMeters, 1.0e-4f);
    // Beside the bridge there is the ground again, also for one who was on it.
    Assert::AreEqual(0.0f, arena.FloorMeters(XMVectorSet(23.0f, 5.0f, 20.0f, 0.0f)), 1.0e-5f);
    // The steep sheet is no floor, and stops a shot.
    Assert::AreEqual(0.0f, arena.FloorMeters(XMVectorSet(32.0f, 3.0f, 10.4f, 0.0f)), 1.0e-5f);
    Assert::IsTrue(arena.RayMeters(XMVectorSet(32.0f, 1.0f, 2.0f, 0.0f), XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), 50.0f).has_value());
    // A shot from under the bridge upward stops at it.
    const float up = arena.RayMeters(XMVectorSet(20.0f, 1.0f, 20.0f, 0.0f), XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f), 50.0f).value_or(-1.0f);
    Assert::AreEqual(4.0f, up, 1.0e-4f);
  }

  TEST_METHOD(TurnedBoxesNearAnswerAsIfEveryOneWereRead)
  {
    // Many turned boxes at every yaw, with places asked both ways.
    std::mt19937 chance = SameEveryTime(7);
    std::uniform_real_distribution<float> where(10.0f, 290.0f);
    std::uniform_real_distribution<float> half(0.3f, 6.0f);
    std::uniform_real_distribution<float> turn(-XM_PI, XM_PI);
    std::vector<Game::TurnedBox> turned;
    turned.reserve(400);
    for (int index = 0; index < 400; ++index)
    {
      const float tall = half(chance) * 0.5f;
      turned.push_back({.centerMeters = {where(chance), tall, where(chance)},
                        .halfMeters = {half(chance), tall, half(chance)},
                        .yawRadians = turn(chance)});
    }
    const Game::Arena arena(Game::Heightfield::Flat({.cellsX = 150, .cellsZ = 150, .spacingMeters = 2.0f}, 0.0f), {}, turned, {});
    // Each alone, in order, is what reading every one means.
    std::vector<Game::Arena> alone;
    alone.reserve(turned.size());
    for (const Game::TurnedBox& box : turned)
    {
      alone.emplace_back(Game::Heightfield::Flat({.cellsX = 1, .cellsZ = 1, .spacingMeters = 300.0f}, 0.0f), std::vector<Game::Box>{},
                         std::vector<Game::TurnedBox>{box}, std::vector<Game::SolidTriangle>{});
    }
    std::uint32_t pushed = 0;
    std::uint32_t raised = 0;
    for (int index = 0; index < 5000; ++index)
    {
      const XMVECTOR feet = XMVectorSet(where(chance), half(chance) * 0.5f, where(chance), 0.0f);
      XMVECTOR expected = feet;
      float floorMeters = 0.0f;
      for (const Game::Arena& each : alone)
      {
        expected = each.KeepClear(expected);
        floorMeters = std::max(floorMeters, each.FloorMeters(feet));
      }
      const XMVECTOR clear = arena.KeepClear(feet);
      Assert::IsTrue(XMVector3Equal(expected, clear));
      Assert::AreEqual(floorMeters, arena.FloorMeters(feet), 0.0f);
      pushed += XMVector3Equal(clear, feet) ? 0U : 1U;
      raised += arena.FloorMeters(feet) > 0.0f ? 1U : 0U;
    }
    Assert::IsTrue(pushed > 100 && pushed < 4900);
    Assert::IsTrue(raised > 100);
  }
};

} // namespace GameCommonTests
