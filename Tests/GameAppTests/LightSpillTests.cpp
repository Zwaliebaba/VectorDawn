#include "pch.h"

#include "Arena.h"
#include "LightSpill.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

using namespace DirectX;
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

namespace
{

constexpr std::uint32_t GREEN_LIGHT = Neuron::PackLight(140, 255, 31);
constexpr std::uint32_t WALL_COLOR = Neuron::PackColor(140, 255, 31);

// A level field of forty meters around the origin, at a height of two.
[[nodiscard]] Game::Arena LevelArena(std::vector<Game::Box> _cover = {})
{
  return {
    Game::Heightfield::Flat({.cellsX = 20, .cellsZ = 20, .spacingMeters = 2.0f, .originXMeters = -20.0f, .originZMeters = -20.0f}, 2.0f),
    std::move(_cover)};
}

// A door two meters wide and high on the line z = 0, looking toward +Z.
[[nodiscard]] std::vector<Neuron::MeshVertex> Door(std::uint32_t _color)
{
  std::vector<Neuron::MeshVertex> vertices;
  for (const XMFLOAT3& corner : {XMFLOAT3{1.0f, 2.0f, 0.0f}, XMFLOAT3{1.0f, 4.0f, 0.0f}, XMFLOAT3{-1.0f, 4.0f, 0.0f},
                                 XMFLOAT3{1.0f, 2.0f, 0.0f}, XMFLOAT3{-1.0f, 4.0f, 0.0f}, XMFLOAT3{-1.0f, 2.0f, 0.0f}})
  {
    vertices.push_back({.position = corner, .normal = {0.0f, 0.0f, 1.0f}, .colorSrgb = _color});
  }
  return vertices;
}

// The light on the sample nearest to a place. Outside the grid there is none, as the shaders have it.
[[nodiscard]] XMFLOAT3 LightAt(const Neuron::GroundLight& _light, float _x, float _z)
{
  const long across = std::lround((_x - _light.firstMeters.x) / _light.spacingMeters);
  const long along = std::lround((_z - _light.firstMeters.y) / _light.spacingMeters);
  if (across < 0 || along < 0 || across >= static_cast<long>(_light.sideSamples) || along >= static_cast<long>(_light.sideSamples))
  {
    return {};
  }
  const auto column = static_cast<std::size_t>(across);
  const auto row = static_cast<std::size_t>(along);
  return Neuron::UnpackGroundLight(_light.samples.at(row * _light.sideSamples + column));
}

} // namespace

TEST_CLASS(LightSpillTests)
{
public:
  TEST_METHOD(ADoorLightsTheGroundBeforeItInItsOwnColor)
  {
    const Neuron::GroundLight light = Game::MakeGroundLight(Door(GREEN_LIGHT), LevelArena());
    const XMFLOAT3 before = LightAt(light, 0.0f, 1.5f);
    Assert::IsTrue(before.y > 0.1f);
    Assert::IsTrue(before.y > before.x && before.x > before.z);
    // Less of it farther off, none behind the door, and none beyond its reach.
    Assert::IsTrue(LightAt(light, 0.0f, 6.0f).y < before.y * 0.5f);
    Assert::AreEqual(0.0f, LightAt(light, 0.0f, -1.5f).y);
    Assert::AreEqual(0.0f, LightAt(light, 0.0f, 18.0f).y);
  }

  TEST_METHOD(AFaceThatDoesNotGlowLightsNothing)
  {
    const Neuron::GroundLight light = Game::MakeGroundLight(Door(WALL_COLOR), LevelArena());
    for (const std::uint32_t sample : light.samples)
    {
      Assert::AreEqual(0U, sample);
    }
  }

  TEST_METHOD(UnderABlockItIsDark)
  {
    const Game::Box block{.min = {-1.0f, 2.0f, 1.0f}, .max = {1.0f, 5.0f, 3.0f}};
    const Neuron::GroundLight light = Game::MakeGroundLight(Door(GREEN_LIGHT), LevelArena({block}));
    Assert::AreEqual(0.0f, LightAt(light, 0.0f, 2.0f).y);
    Assert::IsTrue(LightAt(light, 2.0f, 2.0f).y > 0.0f);
    // A roof overhead that one can stand under covers nothing.
    const Game::Box roof{.min = {-1.0f, 6.0f, 1.0f}, .max = {1.0f, 7.0f, 3.0f}};
    Assert::IsTrue(LightAt(Game::MakeGroundLight(Door(GREEN_LIGHT), LevelArena({roof})), 0.0f, 2.0f).y > 0.0f);
  }

  TEST_METHOD(TheGridCoversWhatTheLampsReachAndNoMore)
  {
    // Without a lamp there is no light and no grid, however wide the land is.
    const Neuron::GroundLight none = Game::MakeGroundLight({}, LevelArena());
    Assert::AreEqual(0U, none.sideSamples);
    Assert::IsTrue(none.samples.empty());

    // A door in the middle of a field of 40 m: the grid starts on a sample of the field and holds the
    // ground the door lights, and not the whole field.
    const Neuron::GroundLight light = Game::MakeGroundLight(Door(GREEN_LIGHT), LevelArena());
    Assert::AreEqual(static_cast<std::size_t>(light.sideSamples) * light.sideSamples, light.samples.size());
    const float sideMeters = static_cast<float>(light.sideSamples - 1) * light.spacingMeters;
    Assert::IsTrue(light.firstMeters.x >= -20.0f && light.firstMeters.y >= -20.0f);
    Assert::IsTrue(sideMeters < 40.0f);
    Assert::AreEqual(0.0f, std::remainder(light.firstMeters.x + 20.0f, light.spacingMeters), 1.0e-4f);
    Assert::IsTrue(LightAt(light, 0.0f, 2.0f).y > 0.0f);
  }

  TEST_METHOD(APackedLightComesBackNearlyTheSame)
  {
    const XMFLOAT3 light{0.02f, 0.7f, 3.9f};
    const XMFLOAT3 back = Neuron::UnpackGroundLight(Neuron::PackGroundLight(light));
    Assert::AreEqual(light.x, back.x, 0.001f);
    Assert::AreEqual(light.y, back.y, 0.003f);
    Assert::AreEqual(light.z, back.z, 0.005f);
    // Brighter than the brightest is the brightest.
    Assert::AreEqual(Neuron::BRIGHTEST_GROUND_LIGHT, Neuron::UnpackGroundLight(Neuron::PackGroundLight({9.0f, 0.0f, 0.0f})).x);
  }
};

} // namespace GameAppTests
