#include "pch.h"

#include "GroundRelief.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace Game
{

namespace
{

// The light of the relief: where it comes from, as a vector to it of about length one. It is not the sun of the
// picture. Maps are lit from the northwest, and a hill lit from below reads as a hole.
constexpr float LIGHT_EAST = -0.5f;
constexpr float LIGHT_UP = 0.72f;
constexpr float LIGHT_NORTH = 0.48f;
// Ground turned away from the light keeps this much of it, so that a steep side is still ground.
constexpr float LEAST_LIGHT = 0.38f;
// The lowest ground has this share of the light of the highest.
constexpr float LOWEST_SHARE = 0.35f;
// How bright the brightest texel is. The marks on the map have to be brighter than the ground under them.
constexpr float BRIGHTEST = 0.75f;

struct HeightRange
{
  float lowestMeters = std::numeric_limits<float>::max();
  float highestMeters = std::numeric_limits<float>::lowest();
};

[[nodiscard]] HeightRange RangeOf(const Heightfield& _ground) noexcept
{
  HeightRange range;
  for (std::uint32_t z = 0; z <= _ground.Description().cellsZ; ++z)
  {
    for (std::uint32_t x = 0; x <= _ground.Description().cellsX; ++x)
    {
      const float height = _ground.SampleMeters(x, z);
      range.lowestMeters = std::min(range.lowestMeters, height);
      range.highestMeters = std::max(range.highestMeters, height);
    }
  }
  return range;
}

[[nodiscard]] float AmountAt(const Heightfield& _ground, const HeightRange& _range, float _xMeters, float _zMeters) noexcept
{
  const DirectX::XMFLOAT2 slope = _ground.SlopeAt(_xMeters, _zMeters);
  const float facing = (LIGHT_UP - slope.x * LIGHT_EAST - slope.y * LIGHT_NORTH) / std::sqrt(slope.x * slope.x + slope.y * slope.y + 1.0f);
  const float light = std::clamp(facing, LEAST_LIGHT, 1.0f);
  const float span = _range.highestMeters - _range.lowestMeters;
  const float height = span > 0.0f ? (_ground.HeightMeters(_xMeters, _zMeters) - _range.lowestMeters) / span : 0.0f;
  // The amount is used in linear light, and the light above is how bright it should look.
  return std::pow(light, 2.2f) * (LOWEST_SHARE + (1.0f - LOWEST_SHARE) * height) * BRIGHTEST;
}

} // namespace

std::uint32_t GroundReliefSideTexels(const Heightfield& _ground) noexcept
{
  const float sideMeters = std::max(_ground.MaxXMeters() - _ground.MinXMeters(), _ground.MaxZMeters() - _ground.MinZMeters());
  const auto blocks = static_cast<std::uint32_t>(std::ceil(std::max(sideMeters, 1.0f) / static_cast<float>(Neuron::BLOCK_SIDE_TEXELS)));
  return std::clamp(blocks * Neuron::BLOCK_SIDE_TEXELS, LEAST_GROUND_RELIEF_SIDE_TEXELS, Neuron::MAX_TEXTURE_SIDE_TEXELS);
}

Neuron::DdsImage MakeGroundRelief(const Heightfield& _ground)
{
  const std::uint32_t sideTexels = GroundReliefSideTexels(_ground);
  const std::uint32_t blocks = sideTexels / Neuron::BLOCK_SIDE_TEXELS;
  constexpr std::size_t BLOCK_BYTES = Neuron::BlockBytesOf(Neuron::TextureFormat::Bc4Unorm);
  Neuron::DdsImage image{.widthTexels = sideTexels, .heightTexels = sideTexels, .mipCount = 1, .format = Neuron::TextureFormat::Bc4Unorm};
  image.blocks.resize(std::size_t{blocks} * blocks * BLOCK_BYTES);

  const HeightRange range = RangeOf(_ground);
  const float metersPerTexelX = (_ground.MaxXMeters() - _ground.MinXMeters()) / static_cast<float>(sideTexels);
  const float metersPerTexelZ = (_ground.MaxZMeters() - _ground.MinZMeters()) / static_cast<float>(sideTexels);
  for (std::uint32_t block = 0; block < blocks * blocks; ++block)
  {
    float amounts[16] = {};
    for (std::uint32_t texel = 0; texel < 16; ++texel)
    {
      const std::uint32_t across = block % blocks * Neuron::BLOCK_SIDE_TEXELS + texel % Neuron::BLOCK_SIDE_TEXELS;
      const std::uint32_t down = block / blocks * Neuron::BLOCK_SIDE_TEXELS + texel / Neuron::BLOCK_SIDE_TEXELS;
      amounts[texel] = AmountAt(_ground, range, _ground.MinXMeters() + (static_cast<float>(across) + 0.5f) * metersPerTexelX,
                                _ground.MaxZMeters() - (static_cast<float>(down) + 0.5f) * metersPerTexelZ);
    }
    PackBc4Block(amounts, image.blocks.data() + block * BLOCK_BYTES);
  }
  return image;
}

DirectX::XMFLOAT2 ReliefPointOf(const Heightfield& _ground, float _xMeters, float _zMeters) noexcept
{
  return {(_xMeters - _ground.MinXMeters()) / (_ground.MaxXMeters() - _ground.MinXMeters()),
          (_ground.MaxZMeters() - _zMeters) / (_ground.MaxZMeters() - _ground.MinZMeters())};
}

void PackBc4Block(const float (&_amounts)[16], std::byte* _outBlock) noexcept
{
  const auto [least, most] = std::ranges::minmax_element(_amounts);
  const auto toByte = [](float _amount) { return static_cast<std::uint8_t>(std::lround(std::clamp(_amount, 0.0f, 1.0f) * 255.0f)); };
  const std::uint8_t high = toByte(*most);
  const std::uint8_t low = toByte(*least);
  _outBlock[0] = std::byte{high};
  _outBlock[1] = std::byte{low};

  // With the first end above the second, a pick of 0 is the first, 1 the second, and 2 to 7 are the six steps
  // from the first down to the second. With both ends the same every pick is 0.
  std::uint64_t picks = 0;
  if (high > low)
  {
    for (std::size_t texel = 0; texel < 16; ++texel)
    {
      const float below = (static_cast<float>(high) - std::clamp(_amounts[texel], 0.0f, 1.0f) * 255.0f) / static_cast<float>(high - low);
      const long step = std::clamp(std::lround(below * 7.0f), 0L, 7L);
      const std::uint64_t pick = step == 0 ? 0U : (step == 7 ? 1U : static_cast<std::uint64_t>(step) + 1U);
      picks |= pick << (texel * 3);
    }
  }
  for (std::size_t index = 0; index < 6; ++index)
  {
    _outBlock[2 + index] = static_cast<std::byte>((picks >> (index * 8)) & 0xFFU);
  }
}

} // namespace Game
