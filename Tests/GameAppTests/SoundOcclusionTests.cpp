#include "pch.h"

#include "SoundOcclusion.h"

#include "Arena.h"
#include "Box.h"
#include "Heightfield.h"

#include <cstddef>
#include <utility>
#include <vector>

using namespace DirectX;
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

namespace
{

constexpr Game::Heightfield::Desc FIELD{.cellsX = 100, .cellsZ = 100, .spacingMeters = 2.0f};

// Level ground at height zero, 200 m each way.
[[nodiscard]] Game::Arena LevelArena(std::vector<Game::Box> _cover = {})
{
  return {Game::Heightfield::Flat(FIELD, 0.0f), std::move(_cover)};
}

// The same ground with a ridge 6 m high across it, along the line z = 100.
[[nodiscard]] Game::Arena RidgeArena()
{
  std::vector<float> heights;
  heights.reserve(static_cast<std::size_t>(FIELD.cellsX + 1) * static_cast<std::size_t>(FIELD.cellsZ + 1));
  for (std::uint32_t row = 0; row <= FIELD.cellsZ; ++row)
  {
    for (std::uint32_t column = 0; column <= FIELD.cellsX; ++column)
    {
      heights.push_back(row >= 49 && row <= 51 ? 6.0f : 0.0f);
    }
  }
  return {Game::Heightfield(FIELD, std::move(heights)), {}};
}

[[nodiscard]] float BlockedShare(const Game::Arena& _arena, const XMFLOAT3& _ears, const XMFLOAT3& _place)
{
  return Game::OcclusionBetween(_arena, XMLoadFloat3(&_ears), XMLoadFloat3(&_place));
}

constexpr XMFLOAT3 EARS{100.0f, 1.67f, 80.0f};

} // namespace

TEST_CLASS(SoundOcclusionTests)
{
public:
  TEST_METHOD(NothingInTheWayIsAClearPath)
  {
    Assert::AreEqual(0.0f, BlockedShare(LevelArena(), EARS, {100.0f, 1.4f, 120.0f}), 0.0f);
  }

  TEST_METHOD(ASoundBehindTallCoverIsFullyBlocked)
  {
    // A wall 4 m high between the ears and a shot fired 1.4 m above the ground.
    const Game::Arena walled = LevelArena({{.min = {90.0f, 0.0f, 99.0f}, .max = {110.0f, 4.0f, 101.0f}}});
    Assert::AreEqual(1.0f, BlockedShare(walled, EARS, {100.0f, 1.4f, 120.0f}), 0.0f);
  }

  TEST_METHOD(ASoundJustBehindTheTopOfCoverIsHalfBlocked)
  {
    // The line to the sound passes through the wall just under its top; the line to half a meter above it clears.
    const Game::Arena walled = LevelArena({{.min = {90.0f, 0.0f, 99.0f}, .max = {110.0f, 1.6f, 101.0f}}});
    Assert::AreEqual(0.5f, BlockedShare(walled, EARS, {100.0f, 1.4f, 120.0f}), 0.0f);
  }

  TEST_METHOD(CoverBesideTheLineBlocksNothing)
  {
    const Game::Arena walled = LevelArena({{.min = {70.0f, 0.0f, 99.0f}, .max = {90.0f, 4.0f, 101.0f}}});
    Assert::AreEqual(0.0f, BlockedShare(walled, EARS, {100.0f, 1.4f, 120.0f}), 0.0f);
  }

  TEST_METHOD(CoverBehindTheSoundBlocksNothing)
  {
    const Game::Arena walled = LevelArena({{.min = {90.0f, 0.0f, 125.0f}, .max = {110.0f, 4.0f, 127.0f}}});
    Assert::AreEqual(0.0f, BlockedShare(walled, EARS, {100.0f, 1.4f, 120.0f}), 0.0f);
  }

  TEST_METHOD(AHitOnTheFaceOfCoverIsNotBlockedByThatCover)
  {
    // Where a shot landed on the near face of a wall, as the ears see it.
    const Game::Arena walled = LevelArena({{.min = {90.0f, 0.0f, 99.0f}, .max = {110.0f, 4.0f, 101.0f}}});
    Assert::AreEqual(0.0f, BlockedShare(walled, EARS, {100.0f, 1.5f, 99.0f}), 0.0f);
  }

  TEST_METHOD(ARiseInTheGroundBlocksLikeCover)
  {
    Assert::AreEqual(1.0f, BlockedShare(RidgeArena(), EARS, {100.0f, 1.4f, 120.0f}), 0.0f);
  }

  TEST_METHOD(ASoundOnTopOfTheEarsIsNotBlocked)
  {
    const Game::Arena walled = LevelArena({{.min = {90.0f, 0.0f, 99.0f}, .max = {110.0f, 4.0f, 101.0f}}});
    Assert::AreEqual(0.0f, BlockedShare(walled, EARS, EARS), 0.0f);
  }
};

} // namespace GameAppTests
