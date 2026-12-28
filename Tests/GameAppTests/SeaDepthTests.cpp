#include "pch.h"

#include "Arena.h"
#include "TestRig.h"

#include <algorithm>
#include <cstddef>
#include <optional>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

namespace
{

// The sea has no waves where the map says it is less deep than this: CALM_DEPTH in SeaVS.hlsl.
constexpr float CALM_METERS = 0.8f;

// How deep the map says it is, as the shaders read it: between four places, and past the edge as at the edge.
[[nodiscard]] float DepthAt(const Game::SeaDepths& _sea, float _xMeters, float _zMeters)
{
  const float most = static_cast<float>(_sea.side) - 1.001f;
  const float across = std::clamp((_xMeters - _sea.firstXMeters) / _sea.stepMeters, 0.0f, most);
  const float up = std::clamp((_zMeters - _sea.firstZMeters) / _sea.stepMeters, 0.0f, most);
  const std::size_t column = static_cast<std::size_t>(across);
  const std::size_t row = static_cast<std::size_t>(up);
  const float right = across - static_cast<float>(column);
  const float north = up - static_cast<float>(row);
  const std::size_t first = row * _sea.side + column;
  const float low = _sea.depthMeters.at(first) * (1.0f - right) + _sea.depthMeters.at(first + 1) * right;
  const float high = _sea.depthMeters.at(first + _sea.side) * (1.0f - right) + _sea.depthMeters.at(first + _sea.side + 1) * right;
  return low * (1.0f - north) + high * north;
}

} // namespace

TEST_CLASS(SeaDepthTests)
{
public:
  TEST_METHOD(OnTheDeployedLandTheSeaIsCalmWhereItIsWadedAndDeepOffTheCoast)
  {
    const std::optional<Game::Arena> land = Game::LoadLandscapeArena(Game::FindLandscapeDirectory(FindGameAssetRoot()));
    if (!land.has_value())
    {
      Assert::Fail(L"The landscape is not deployed.");
      return;
    }
    const Game::SeaDepths& sea = land->SeaDepthMap();
    const float seaMeters = land->SeaMeters().value_or(0.0f);
    Assert::AreEqual(-24.0f, seaMeters);
    Assert::AreEqual(std::size_t{sea.side} * sea.side, sea.depthMeters.size());
    std::size_t waded = 0;
    std::size_t rough = 0;
    std::size_t open = 0;
    for (int column = -990; column < 990; column += 3)
    {
      for (int row = -990; row < 990; row += 3)
      {
        const float x = static_cast<float>(column);
        const float z = static_cast<float>(row);
        const float deep = seaMeters - land->GroundMeters(x, z);
        const float mapped = DepthAt(sea, x, z);
        if (deep > 0.0f && deep < Game::DEEPEST_WADE_METERS)
        {
          ++waded;
          rough += mapped > CALM_METERS ? 1 : 0;
        }
        open += mapped > 10.0f ? 1 : 0;
      }
    }
    Assert::IsTrue(waded > 100);
    Assert::AreEqual(std::size_t{0}, rough);
    Assert::IsTrue(open > 10000);
    // To the west there is nothing but sea, and to the east nothing but land.
    Assert::IsTrue(DepthAt(sea, -6000.0f, 0.0f) > 10.0f);
    Assert::IsTrue(DepthAt(sea, 6000.0f, 0.0f) < 0.0f);
  }
};

} // namespace GameAppTests
