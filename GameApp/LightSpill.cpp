#include "pch.h"

#include "LightSpill.h"

#include "Box.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <vector>

using namespace DirectX;

namespace Game
{

namespace
{

constexpr float SAMPLE_SPACING_METERS = 0.5f;
// Beyond this a lamp adds nothing. It fades to nothing before, so that the reach shows no edge.
constexpr float REACH_METERS = 16.0f;
// How much light a square meter of glowing face throws, in the unit the sun's color is in. By eye, from
// pictures: a door lights the ground some meters before it about as much as the sky does.
constexpr float LIGHT_PER_SQUARE_METER = 24.0f;
// A glowing face is lit from points, one for each part of it no larger than this.
constexpr float PART_SQUARE_METERS = 2.0f;
constexpr float SMALLEST_PART_SQUARE_METERS = 0.01f;
// A block that starts this close to the ground covers it.
constexpr float COVERS_GROUND_BELOW_METERS = 0.5f;

struct Lamp
{
  XMFLOAT3 position{};
  XMFLOAT3 facing{};
  XMFLOAT3 color{}; // in linear light
  float squareMeters = 0.0f;
};

[[nodiscard]] XMFLOAT3 LinearOf(std::uint32_t _colorSrgb) noexcept
{
  // The same curve as in the pixel stages.
  const auto channel = [_colorSrgb](std::uint32_t _shift) noexcept
  { return std::pow(static_cast<float>((_colorSrgb >> _shift) & 0xFFU) / 255.0f, 2.2f); };
  return {channel(0U), channel(8U), channel(16U)};
}

[[nodiscard]] bool Glows(const Neuron::MeshVertex& _vertex) noexcept
{
  return (_vertex.colorSrgb >> 24U) == 0;
}

// Points of light over every glowing triangle.
[[nodiscard]] std::vector<Lamp> LampsOf(std::span<const Neuron::MeshVertex> _site)
{
  std::vector<Lamp> lamps;
  for (std::size_t first = 0; first + 2 < _site.size(); first += 3)
  {
    if (!Glows(_site[first]))
    {
      continue;
    }
    const XMVECTOR corner = XMLoadFloat3(&_site[first].position);
    const XMVECTOR along = XMVectorSubtract(XMLoadFloat3(&_site[first + 1].position), corner);
    const XMVECTOR across = XMVectorSubtract(XMLoadFloat3(&_site[first + 2].position), corner);
    const float squareMeters = XMVectorGetX(XMVector3Length(XMVector3Cross(along, across))) * 0.5f;
    if (squareMeters < SMALLEST_PART_SQUARE_METERS)
    {
      continue;
    }
    // Cut along each side into as many pieces, the triangle falls into that many squared, all alike.
    const auto cuts = static_cast<std::uint32_t>(std::ceil(std::sqrt(squareMeters / PART_SQUARE_METERS)));
    const auto place = [&](float _u, float _v)
    {
      Lamp& lamp = lamps.emplace_back();
      const float whole = static_cast<float>(cuts);
      XMStoreFloat3(&lamp.position, XMVectorAdd(corner, XMVectorAdd(XMVectorScale(along, _u / whole), XMVectorScale(across, _v / whole))));
      lamp.facing = _site[first].normal;
      lamp.color = LinearOf(_site[first].colorSrgb);
      lamp.squareMeters = squareMeters / (whole * whole);
    };
    constexpr float THIRD = 1.0f / 3.0f;
    for (std::uint32_t row = 0; row < cuts; ++row)
    {
      for (std::uint32_t piece = 0; piece + row < cuts; ++piece)
      {
        place(static_cast<float>(row) + THIRD, static_cast<float>(piece) + THIRD);
        if (piece + row + 1 < cuts)
        {
          place(static_cast<float>(row) + 2.0f * THIRD, static_cast<float>(piece) + 2.0f * THIRD);
        }
      }
    }
  }
  return lamps;
}

// The samples from the first at or after `_from` to the last at or before `_to`, along one side of a block.
struct SampleRange
{
  std::uint32_t begin = 0;
  std::uint32_t end = 0; // one past the last
};

[[nodiscard]] SampleRange SamplesBetween(float _from, float _to, float _first) noexcept
{
  constexpr float SIDE = static_cast<float>(Neuron::GROUND_LIGHT_BLOCK_SIDE);
  const float begin = std::clamp(std::ceil((_from - _first) / SAMPLE_SPACING_METERS), 0.0f, SIDE);
  const float end = std::clamp(std::floor((_to - _first) / SAMPLE_SPACING_METERS) + 1.0f, begin, SIDE);
  return {.begin = static_cast<std::uint32_t>(begin), .end = static_cast<std::uint32_t>(end)};
}

constexpr float BLOCK_METERS = static_cast<float>(Neuron::GROUND_LIGHT_BLOCK_STEPS) * SAMPLE_SPACING_METERS;
constexpr std::size_t BLOCK_SAMPLES = std::size_t{Neuron::GROUND_LIGHT_BLOCK_SIDE} * Neuron::GROUND_LIGHT_BLOCK_SIDE;

// A piece of the ground that a lamp reaches, with the light on it as it adds up.
struct Block
{
  XMFLOAT2 firstMeters{};
  std::vector<float> heights;
  std::vector<XMFLOAT3> sums;
};

[[nodiscard]] Block MakeBlock(const XMFLOAT2& _firstMeters, const Arena& _arena)
{
  Block block{.firstMeters = _firstMeters, .heights = {}, .sums = std::vector<XMFLOAT3>(BLOCK_SAMPLES)};
  // Many lamps reach the same samples, so each sample asks the ground for its height once.
  block.heights.reserve(BLOCK_SAMPLES);
  for (std::uint32_t row = 0; row < Neuron::GROUND_LIGHT_BLOCK_SIDE; ++row)
  {
    const float z = _firstMeters.y + static_cast<float>(row) * SAMPLE_SPACING_METERS;
    for (std::uint32_t column = 0; column < Neuron::GROUND_LIGHT_BLOCK_SIDE; ++column)
    {
      block.heights.push_back(_arena.GroundMeters(_firstMeters.x + static_cast<float>(column) * SAMPLE_SPACING_METERS, z));
    }
  }
  return block;
}

void AddLamp(const Lamp& _lamp, Block& _block)
{
  const SampleRange rows = SamplesBetween(_lamp.position.z - REACH_METERS, _lamp.position.z + REACH_METERS, _block.firstMeters.y);
  const SampleRange columns = SamplesBetween(_lamp.position.x - REACH_METERS, _lamp.position.x + REACH_METERS, _block.firstMeters.x);
  for (std::uint32_t row = rows.begin; row < rows.end; ++row)
  {
    const float z = _block.firstMeters.y + static_cast<float>(row) * SAMPLE_SPACING_METERS;
    for (std::uint32_t column = columns.begin; column < columns.end; ++column)
    {
      const float x = _block.firstMeters.x + static_cast<float>(column) * SAMPLE_SPACING_METERS;
      const std::size_t sample = std::size_t{row} * Neuron::GROUND_LIGHT_BLOCK_SIDE + column;
      const XMFLOAT3 toLamp{_lamp.position.x - x, _lamp.position.y - _block.heights[sample], _lamp.position.z - z};
      const float squared = toLamp.x * toLamp.x + toLamp.y * toLamp.y + toLamp.z * toLamp.z;
      if (toLamp.y <= 0.0f || squared >= REACH_METERS * REACH_METERS)
      {
        continue;
      }
      const float distance = std::sqrt(squared);
      // How squarely the lamp faces the ground here, and the ground, taken as level, the lamp.
      const float leaving = -(toLamp.x * _lamp.facing.x + toLamp.y * _lamp.facing.y + toLamp.z * _lamp.facing.z) / distance;
      if (leaving <= 0.0f)
      {
        continue;
      }
      const float arriving = toLamp.y / distance;
      const float fade = 1.0f - squared / (REACH_METERS * REACH_METERS);
      // The area under the line keeps a lamp that is close from being brighter than its own face.
      const float amount =
        LIGHT_PER_SQUARE_METER * _lamp.squareMeters * leaving * arriving * fade * fade / (XM_PI * squared + _lamp.squareMeters);
      XMFLOAT3& sum = _block.sums[sample];
      sum.x += _lamp.color.x * amount;
      sum.y += _lamp.color.y * amount;
      sum.z += _lamp.color.z * amount;
    }
  }
}

// The blocks between two places along one side of the grid, the last one too.
struct BlockRange
{
  std::uint32_t begin = 0;
  std::uint32_t end = 0; // one past the last
};

[[nodiscard]] BlockRange BlocksBetween(float _from, float _to, float _first, std::uint32_t _side) noexcept
{
  const float side = static_cast<float>(_side);
  const float begin = std::clamp(std::floor((_from - _first) / BLOCK_METERS), 0.0f, side);
  const float end = std::clamp(std::floor((_to - _first) / BLOCK_METERS) + 1.0f, begin, side);
  return {.begin = static_cast<std::uint32_t>(begin), .end = static_cast<std::uint32_t>(end)};
}

} // namespace

Neuron::GroundLight MakeGroundLight(std::span<const Neuron::MeshVertex> _site, const Arena& _arena)
{
  const std::vector<Lamp> lamps = LampsOf(_site);
  if (lamps.empty())
  {
    return {.spacingMeters = SAMPLE_SPACING_METERS};
  }
  // The grid lies over all of the ground, from its corner, so that the samples do not move when a lamp is added.
  const Heightfield& ground = _arena.Ground();
  const float sideMeters = std::max(ground.MaxXMeters() - ground.MinXMeters(), ground.MaxZMeters() - ground.MinZMeters());
  Neuron::GroundLight light{.firstMeters = {ground.MinXMeters(), ground.MinZMeters()},
                            .spacingMeters = SAMPLE_SPACING_METERS,
                            .sideBlocks = static_cast<std::uint32_t>(std::ceil(sideMeters / BLOCK_METERS)),
                            .values = {}};
  const std::size_t tableValues = std::size_t{light.sideBlocks} * light.sideBlocks;
  light.values.assign(tableValues, 0U);

  // A block is made when the first lamp reaches it, and where its samples will start is known then.
  std::vector<Block> blocks;
  for (const Lamp& lamp : lamps)
  {
    const BlockRange rows =
      BlocksBetween(lamp.position.z - REACH_METERS, lamp.position.z + REACH_METERS, light.firstMeters.y, light.sideBlocks);
    const BlockRange columns =
      BlocksBetween(lamp.position.x - REACH_METERS, lamp.position.x + REACH_METERS, light.firstMeters.x, light.sideBlocks);
    for (std::uint32_t row = rows.begin; row < rows.end; ++row)
    {
      for (std::uint32_t column = columns.begin; column < columns.end; ++column)
      {
        std::uint32_t& first = light.values[std::size_t{row} * light.sideBlocks + column];
        if (first == 0)
        {
          first = static_cast<std::uint32_t>(tableValues + blocks.size() * BLOCK_SAMPLES);
          blocks.push_back(MakeBlock(
            {light.firstMeters.x + static_cast<float>(column) * BLOCK_METERS, light.firstMeters.y + static_cast<float>(row) * BLOCK_METERS},
            _arena));
        }
        AddLamp(lamp, blocks[(first - tableValues) / BLOCK_SAMPLES]);
      }
    }
  }

  for (const Box& box : _arena.Cover())
  {
    const float middleX = (box.min.x + box.max.x) * 0.5f;
    const float middleZ = (box.min.z + box.max.z) * 0.5f;
    if (box.min.y > _arena.GroundMeters(middleX, middleZ) + COVERS_GROUND_BELOW_METERS)
    {
      continue;
    }
    // A step more on the near side, for the last row of samples of a block is the first of the next.
    const BlockRange blockRows = BlocksBetween(box.min.z - SAMPLE_SPACING_METERS, box.max.z, light.firstMeters.y, light.sideBlocks);
    const BlockRange blockColumns = BlocksBetween(box.min.x - SAMPLE_SPACING_METERS, box.max.x, light.firstMeters.x, light.sideBlocks);
    for (std::uint32_t blockRow = blockRows.begin; blockRow < blockRows.end; ++blockRow)
    {
      for (std::uint32_t blockColumn = blockColumns.begin; blockColumn < blockColumns.end; ++blockColumn)
      {
        const std::uint32_t first = light.values[std::size_t{blockRow} * light.sideBlocks + blockColumn];
        if (first == 0)
        {
          continue;
        }
        Block& block = blocks[(first - tableValues) / BLOCK_SAMPLES];
        const SampleRange rows = SamplesBetween(box.min.z, box.max.z, block.firstMeters.y);
        const SampleRange columns = SamplesBetween(box.min.x, box.max.x, block.firstMeters.x);
        for (std::uint32_t row = rows.begin; row < rows.end; ++row)
        {
          for (std::uint32_t column = columns.begin; column < columns.end; ++column)
          {
            block.sums[std::size_t{row} * Neuron::GROUND_LIGHT_BLOCK_SIDE + column] = {};
          }
        }
      }
    }
  }

  light.values.reserve(tableValues + blocks.size() * BLOCK_SAMPLES);
  for (const Block& block : blocks)
  {
    std::ranges::transform(block.sums, std::back_inserter(light.values), Neuron::PackGroundLight);
  }
  return light;
}

} // namespace Game
