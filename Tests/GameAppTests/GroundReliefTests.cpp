#include "pch.h"

#include "GroundRelief.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

namespace
{

// One texel of a relief as the GPU decodes it.
[[nodiscard]] float TexelOf(std::span<const std::byte> _blocks, std::uint32_t _blocksAcross, std::uint32_t _across, std::uint32_t _down)
{
  const std::span<const std::byte> block = _blocks.subspan((std::size_t{_down / 4} * _blocksAcross + _across / 4) * 8, 8);
  const float first = static_cast<float>(std::to_integer<int>(block[0]));
  const float second = static_cast<float>(std::to_integer<int>(block[1]));
  std::uint64_t picks = 0;
  for (std::size_t index = 0; index < 6; ++index)
  {
    picks |= std::to_integer<std::uint64_t>(block[2 + index]) << (index * 8);
  }
  const auto pick = static_cast<std::uint32_t>((picks >> ((_down % 4 * 4 + _across % 4) * 3)) & 7U);
  if (pick < 2)
  {
    return (pick == 0 ? first : second) / 255.0f;
  }
  const float step = static_cast<float>(pick - 1);
  return (first * (7.0f - step) + second * step) / 7.0f / 255.0f;
}

[[nodiscard]] float TexelOf(const Neuron::DdsImage& _image, std::uint32_t _across, std::uint32_t _down)
{
  return TexelOf(_image.blocks, _image.widthTexels / 4, _across, _down);
}

// A field of 64 by 64 meters around the middle of the world.
constexpr Game::Heightfield::Desc FIELD{
  .cellsX = 32, .cellsZ = 32, .spacingMeters = 2.0f, .originXMeters = -32.0f, .originZMeters = -32.0f};

// The field with every sample as high as a function of its place says.
template <typename Fn> [[nodiscard]] Game::Heightfield FieldOf(Fn _heightOf)
{
  std::vector<float> heights;
  heights.reserve(std::size_t{33} * 33);
  for (int z = 0; z <= 32; ++z)
  {
    for (int x = 0; x <= 32; ++x)
    {
      heights.push_back(_heightOf(static_cast<float>(x) * 2.0f - 32.0f, static_cast<float>(z) * 2.0f - 32.0f));
    }
  }
  return {FIELD, heights};
}

} // namespace

TEST_CLASS(GroundReliefTests)
{
public:
  TEST_METHOD(ABlockKeepsItsAmountsWithinAStep)
  {
    std::array<std::byte, 8> block{};
    float amounts[16] = {};
    for (std::size_t texel = 0; texel < 16; ++texel)
    {
      amounts[texel] = 0.2f + 0.04f * static_cast<float>(texel);
    }
    Game::PackBc4Block(amounts, block.data());
    for (std::uint32_t texel = 0; texel < 16; ++texel)
    {
      // Eight amounts over a spread of 0.6: none is further from one of them than half of a seventh, and a rounding.
      Assert::AreEqual(amounts[texel], TexelOf(block, 1, texel % 4, texel / 4), 0.6f / 14.0f + 0.004f);
    }
  }

  TEST_METHOD(ABlockOfOneAmountIsThatAmount)
  {
    std::array<std::byte, 8> block{};
    float amounts[16] = {};
    std::ranges::fill(amounts, 0.5f);
    Game::PackBc4Block(amounts, block.data());
    Assert::AreEqual(0.5f, TexelOf(block, 1, 0, 0), 0.003f);
    Assert::AreEqual(0.5f, TexelOf(block, 1, 3, 3), 0.003f);
  }

  TEST_METHOD(TheReliefIsOneWholeImage)
  {
    const Neuron::DdsImage relief = Game::MakeGroundRelief(Game::Heightfield::Flat(FIELD, 3.0f));
    Assert::IsTrue(relief.widthTexels == Game::LEAST_GROUND_RELIEF_SIDE_TEXELS &&
                   relief.heightTexels == Game::LEAST_GROUND_RELIEF_SIDE_TEXELS);
    Assert::IsTrue(relief.mipCount == 1);
    Assert::IsTrue(Neuron::MipOf(relief, 0).size() ==
                   std::size_t{Game::LEAST_GROUND_RELIEF_SIDE_TEXELS} * Game::LEAST_GROUND_RELIEF_SIDE_TEXELS / 2);
    // Level ground is the same everywhere, and it is not nothing.
    Assert::IsTrue(TexelOf(relief, 5, 5) > 0.02f);
    Assert::AreEqual(TexelOf(relief, 5, 5), TexelOf(relief, 500, 300), 0.0f);
  }

  TEST_METHOD(AWiderGroundHasATexelForEveryMeter)
  {
    const auto sideOf = [](std::uint32_t _cells)
    { return Game::GroundReliefSideTexels(Game::Heightfield::Flat({.cellsX = _cells, .cellsZ = 8, .spacingMeters = 2.0f}, 0.0f)); };
    Assert::AreEqual(Game::LEAST_GROUND_RELIEF_SIDE_TEXELS, sideOf(32));
    Assert::AreEqual(512U, sideOf(256));
    Assert::AreEqual(2000U, sideOf(1000));
    Assert::AreEqual(Neuron::MAX_TEXTURE_SIDE_TEXELS, sideOf(4000));
  }

  TEST_METHOD(NorthIsUpAndTheLightComesFromTheNorthwest)
  {
    // A ridge that runs from west to east through the middle: its north side falls away to the north, and is lit.
    const Neuron::DdsImage ridge = Game::MakeGroundRelief(FieldOf([](float, float _z) { return 16.0f - std::abs(_z) * 0.5f; }));
    Assert::IsTrue(TexelOf(ridge, 256, 200) > TexelOf(ridge, 256, 311) * 1.5f);
    // One that runs from south to north: its west side is lit.
    const Neuron::DdsImage spine = Game::MakeGroundRelief(FieldOf([](float _x, float) { return 16.0f - std::abs(_x) * 0.5f; }));
    Assert::IsTrue(TexelOf(spine, 200, 256) > TexelOf(spine, 311, 256) * 1.5f);
  }

  TEST_METHOD(HighGroundIsLighterThanLowGround)
  {
    // Two levels with a step between them.
    const Neuron::DdsImage relief = Game::MakeGroundRelief(FieldOf([](float _x, float) { return _x < 0.0f ? 0.0f : 10.0f; }));
    Assert::IsTrue(TexelOf(relief, 400, 256) > TexelOf(relief, 100, 256) * 2.0f);
  }

  TEST_METHOD(APointOfTheGroundIsFoundInTheRelief)
  {
    const Game::Heightfield field = Game::Heightfield::Flat(FIELD, 0.0f);
    const DirectX::XMFLOAT2 northwest = Game::ReliefPointOf(field, -32.0f, 32.0f);
    Assert::AreEqual(0.0f, northwest.x, 1e-6f);
    Assert::AreEqual(0.0f, northwest.y, 1e-6f);
    const DirectX::XMFLOAT2 southOfTheMiddle = Game::ReliefPointOf(field, 0.0f, -16.0f);
    Assert::AreEqual(0.5f, southOfTheMiddle.x, 1e-6f);
    Assert::AreEqual(0.75f, southOfTheMiddle.y, 1e-6f);
  }
};

} // namespace GameAppTests
