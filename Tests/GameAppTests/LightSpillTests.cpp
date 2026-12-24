#include "pch.h"

#include "Arena.h"
#include "LightSpill.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <set>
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
  const long side = static_cast<long>(_light.sideBlocks) * static_cast<long>(Neuron::GROUND_LIGHT_BLOCK_STEPS);
  if (across < 0 || along < 0 || across >= side || along >= side)
  {
    return {};
  }
  const auto column = static_cast<std::size_t>(across);
  const auto row = static_cast<std::size_t>(along);
  constexpr std::size_t STEPS = Neuron::GROUND_LIGHT_BLOCK_STEPS;
  const std::uint32_t first = _light.values.at(row / STEPS * _light.sideBlocks + column / STEPS);
  return first == 0 ? XMFLOAT3{}
                    : Neuron::UnpackGroundLight(_light.values.at(first + row % STEPS * Neuron::GROUND_LIGHT_BLOCK_SIDE + column % STEPS));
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
    for (const std::uint32_t sample : light.values)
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

  TEST_METHOD(OnlyTheGroundALampReachesHasSamples)
  {
    // Without a lamp there is no light and no grid, however wide the land is.
    const Neuron::GroundLight none = Game::MakeGroundLight({}, LevelArena());
    Assert::AreEqual(0U, none.sideBlocks);
    Assert::IsTrue(none.values.empty());

    // Two doors at the far ends of two kilometers of land, which would be sixteen million samples in one piece.
    const Game::Arena wide(
      Game::Heightfield::Flat({.cellsX = 250, .cellsZ = 250, .spacingMeters = 8.0f, .originXMeters = -1000.0f, .originZMeters = -1000.0f},
                              2.0f),
      {});
    std::vector<Neuron::MeshVertex> doors;
    for (const float at : {-900.0f, 900.0f})
    {
      for (Neuron::MeshVertex vertex : Door(GREEN_LIGHT))
      {
        vertex.position.x += at;
        vertex.position.z += at;
        doors.push_back(vertex);
      }
    }
    const Neuron::GroundLight light = Game::MakeGroundLight(doors, wide);
    Assert::IsTrue(LightAt(light, -900.0f, -898.0f).y > 0.0f && LightAt(light, 900.0f, 902.0f).y > 0.0f);
    Assert::AreEqual(0.0f, LightAt(light, 0.0f, 2.0f).y);
    const std::size_t table = std::size_t{light.sideBlocks} * light.sideBlocks;
    constexpr std::size_t BLOCK = std::size_t{Neuron::GROUND_LIGHT_BLOCK_SIDE} * Neuron::GROUND_LIGHT_BLOCK_SIDE;
    Assert::AreEqual(std::size_t{0}, (light.values.size() - table) % BLOCK);
    Assert::IsTrue((light.values.size() - table) / BLOCK <= 18);
    // Each lit block starts where the list says, and no two at one place.
    std::set<std::uint32_t> starts;
    for (std::size_t block = 0; block < table; ++block)
    {
      const std::uint32_t first = light.values[block];
      if (first != 0)
      {
        Assert::IsTrue(first >= table && (first - table) % BLOCK == 0 && first + BLOCK <= light.values.size());
        Assert::IsTrue(starts.insert(first).second);
      }
    }
    Assert::AreEqual((light.values.size() - table) / BLOCK, starts.size());
  }

  TEST_METHOD(TwoBlocksAgreeOnTheSamplesTheyShare)
  {
    // The door stands four meters from a line between blocks, and a box on the line keeps the light off it.
    const Game::Box block{.min = {-4.5f, 2.0f, 2.0f}, .max = {-3.5f, 5.0f, 5.0f}};
    const Neuron::GroundLight light = Game::MakeGroundLight(Door(GREEN_LIGHT), LevelArena({block}));
    const std::size_t side = light.sideBlocks;
    Assert::IsTrue(side >= 2);
    std::size_t lit = 0;
    std::size_t covered = 0;
    for (std::size_t row = 0; row < side; ++row)
    {
      for (std::size_t column = 0; column + 1 < side; ++column)
      {
        const std::uint32_t left = light.values[row * side + column];
        const std::uint32_t right = light.values[row * side + column + 1];
        for (std::size_t along = 0; left != 0 && right != 0 && along < Neuron::GROUND_LIGHT_BLOCK_SIDE; ++along)
        {
          const std::size_t rowStart = along * Neuron::GROUND_LIGHT_BLOCK_SIDE;
          const std::uint32_t shared = light.values[right + rowStart];
          Assert::AreEqual(shared, light.values[left + rowStart + Neuron::GROUND_LIGHT_BLOCK_STEPS]);
          lit += shared != 0 ? 1U : 0U;
          covered += shared == 0 ? 1U : 0U;
        }
      }
    }
    Assert::IsTrue(lit > 0 && covered > 0);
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
