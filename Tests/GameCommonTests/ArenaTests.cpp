#include "pch.h"

#include "Arena.h"
#include "Tuning.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameCommonTests
{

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
    const DirectX::XMVECTOR direction = DirectX::XMVector3Normalize(DirectX::XMVectorSet(0.0f, -1.0f, 1.0f, 0.0f));
    const float meters = field.RayMeters(DirectX::XMVectorSet(20.0f, 5.0f, 10.0f, 0.0f), direction, 100.0f).value_or(-1.0f);
    Assert::AreEqual(5.657f, meters, 0.01f);
    Assert::IsFalse(
      field.RayMeters(DirectX::XMVectorSet(20.0f, 5.0f, 10.0f, 0.0f), DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f), 100.0f).has_value());
    Assert::IsFalse(field.RayMeters(DirectX::XMVectorSet(20.0f, 5.0f, 10.0f, 0.0f), direction, 3.0f).has_value());
  }

  TEST_METHOD(RayStopsAtCoverBeforeTheGround)
  {
    const Game::Arena arena(Game::Heightfield::Flat({.cellsX = 20, .cellsZ = 20, .spacingMeters = 2.0f}, 0.0f),
                            {Game::Box{.min = {19.0f, 0.0f, 15.0f}, .max = {21.0f, 2.0f, 16.0f}}});
    const float blocked =
      arena.RayMeters(DirectX::XMVectorSet(20.0f, 1.0f, 10.0f, 0.0f), DirectX::XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), 100.0f).value_or(-1.0f);
    Assert::AreEqual(5.0f, blocked, 1.0e-4f);
    Assert::IsFalse(
      arena.RayMeters(DirectX::XMVectorSet(20.0f, 3.0f, 10.0f, 0.0f), DirectX::XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), 20.0f).has_value());
  }

  TEST_METHOD(ACharacterIsPushedOutOfCover)
  {
    const Game::Arena arena(Game::Heightfield::Flat({.cellsX = 20, .cellsZ = 20, .spacingMeters = 2.0f}, 0.0f),
                            {Game::Box{.min = {19.0f, 0.0f, 15.0f}, .max = {21.0f, 2.0f, 16.0f}}});
    const DirectX::XMVECTOR pushed = arena.KeepClear(DirectX::XMVectorSet(20.0f, 0.0f, 14.9f, 0.0f));
    Assert::AreEqual(15.0f - Game::CHARACTER_RADIUS_METERS, DirectX::XMVectorGetZ(pushed), 1.0e-4f);
    Assert::AreEqual(20.0f, DirectX::XMVectorGetX(pushed), 1.0e-4f);
    // On top of it there is nothing to be pushed out of, and the top is the floor.
    const DirectX::XMVECTOR onTop = arena.KeepClear(DirectX::XMVectorSet(20.0f, 2.0f, 15.5f, 0.0f));
    Assert::AreEqual(15.5f, DirectX::XMVectorGetZ(onTop), 1.0e-4f);
    Assert::AreEqual(2.0f, arena.FloorMeters(DirectX::XMVectorSet(20.0f, 2.0f, 15.5f, 0.0f)), 1.0e-4f);
    Assert::AreEqual(0.0f, arena.FloorMeters(DirectX::XMVectorSet(20.0f, 0.0f, 15.5f, 0.0f)), 1.0e-4f);
  }

  TEST_METHOD(TheMvpArenaIsTheSizeTheDesignAsksFor)
  {
    const Game::Arena arena = Game::MakeMvpArena();
    Assert::AreEqual(250.0f, arena.Ground().MaxXMeters() - arena.Ground().MinXMeters(), 1.0e-3f);
    Assert::AreEqual(250.0f, arena.Ground().MaxZMeters() - arena.Ground().MinZMeters(), 1.0e-3f);
    Assert::IsFalse(arena.Cover().empty());
    // Gentle enough to run on: no cell edge climbs more than one meter over its two.
    const Game::Heightfield& ground = arena.Ground();
    float steepestMeters = 0.0f;
    for (std::uint32_t sampleZ = 0; sampleZ < ground.Description().cellsZ; ++sampleZ)
    {
      for (std::uint32_t sampleX = 0; sampleX < ground.Description().cellsX; ++sampleX)
      {
        const float here = ground.SampleMeters(sampleX, sampleZ);
        steepestMeters = std::max(steepestMeters, std::abs(ground.SampleMeters(sampleX + 1, sampleZ) - here));
        steepestMeters = std::max(steepestMeters, std::abs(ground.SampleMeters(sampleX, sampleZ + 1) - here));
      }
    }
    Assert::IsTrue(steepestMeters < 1.0f);
  }
};

} // namespace GameCommonTests
