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

// The samples from the first at or after `_from` to the last at or before `_to`, along one side of the grid.
struct SampleRange
{
  std::uint32_t begin = 0;
  std::uint32_t end = 0; // one past the last
};

[[nodiscard]] SampleRange SamplesBetween(float _from, float _to, float _first, std::uint32_t _side) noexcept
{
  const float side = static_cast<float>(_side);
  const float begin = std::clamp(std::ceil((_from - _first) / SAMPLE_SPACING_METERS), 0.0f, side);
  const float end = std::clamp(std::floor((_to - _first) / SAMPLE_SPACING_METERS) + 1.0f, begin, side);
  return {.begin = static_cast<std::uint32_t>(begin), .end = static_cast<std::uint32_t>(end)};
}

} // namespace

Neuron::GroundLight MakeGroundLight(std::span<const Neuron::MeshVertex> _site, const Arena& _arena)
{
  // The grid is a square around what the lamps reach, on the ground and no farther: land without lamps
  // has no samples, however wide it is.
  const std::vector<Lamp> lamps = LampsOf(_site);
  if (lamps.empty())
  {
    return {.spacingMeters = SAMPLE_SPACING_METERS};
  }
  const Heightfield& ground = _arena.Ground();
  XMFLOAT2 first{ground.MaxXMeters(), ground.MaxZMeters()};
  XMFLOAT2 last{ground.MinXMeters(), ground.MinZMeters()};
  for (const Lamp& lamp : lamps)
  {
    first.x = std::min(first.x, lamp.position.x - REACH_METERS);
    first.y = std::min(first.y, lamp.position.z - REACH_METERS);
    last.x = std::max(last.x, lamp.position.x + REACH_METERS);
    last.y = std::max(last.y, lamp.position.z + REACH_METERS);
  }
  // On whole steps from the ground's corner, so that the samples do not move when a lamp is added.
  const auto stepDown = [](float _meters, float _from)
  { return _from + std::floor(std::max(_meters - _from, 0.0f) / SAMPLE_SPACING_METERS) * SAMPLE_SPACING_METERS; };
  first = {stepDown(first.x, ground.MinXMeters()), stepDown(first.y, ground.MinZMeters())};
  last = {std::min(last.x, ground.MaxXMeters()), std::min(last.y, ground.MaxZMeters())};
  const float sideMeters = std::max({last.x - first.x, last.y - first.y, SAMPLE_SPACING_METERS});
  Neuron::GroundLight light{.firstMeters = first,
                            .spacingMeters = SAMPLE_SPACING_METERS,
                            .sideSamples = static_cast<std::uint32_t>(std::ceil(sideMeters / SAMPLE_SPACING_METERS)) + 1};
  const std::size_t side = light.sideSamples;
  std::vector<XMFLOAT3> sums(side * side);
  // Many lamps reach the same samples, so each sample asks the ground for its height once.
  std::vector<float> heights;
  heights.reserve(sums.size());
  for (std::uint32_t row = 0; row < light.sideSamples; ++row)
  {
    const float z = light.firstMeters.y + static_cast<float>(row) * SAMPLE_SPACING_METERS;
    for (std::uint32_t column = 0; column < light.sideSamples; ++column)
    {
      heights.push_back(_arena.GroundMeters(light.firstMeters.x + static_cast<float>(column) * SAMPLE_SPACING_METERS, z));
    }
  }
  for (const Lamp& lamp : lamps)
  {
    const SampleRange rows =
      SamplesBetween(lamp.position.z - REACH_METERS, lamp.position.z + REACH_METERS, light.firstMeters.y, light.sideSamples);
    const SampleRange columns =
      SamplesBetween(lamp.position.x - REACH_METERS, lamp.position.x + REACH_METERS, light.firstMeters.x, light.sideSamples);
    for (std::uint32_t row = rows.begin; row < rows.end; ++row)
    {
      const float z = light.firstMeters.y + static_cast<float>(row) * SAMPLE_SPACING_METERS;
      for (std::uint32_t column = columns.begin; column < columns.end; ++column)
      {
        const float x = light.firstMeters.x + static_cast<float>(column) * SAMPLE_SPACING_METERS;
        const XMFLOAT3 toLamp{lamp.position.x - x, lamp.position.y - heights[row * side + column], lamp.position.z - z};
        const float squared = toLamp.x * toLamp.x + toLamp.y * toLamp.y + toLamp.z * toLamp.z;
        if (toLamp.y <= 0.0f || squared >= REACH_METERS * REACH_METERS)
        {
          continue;
        }
        const float distance = std::sqrt(squared);
        // How squarely the lamp faces the ground here, and the ground, taken as level, the lamp.
        const float leaving = -(toLamp.x * lamp.facing.x + toLamp.y * lamp.facing.y + toLamp.z * lamp.facing.z) / distance;
        if (leaving <= 0.0f)
        {
          continue;
        }
        const float arriving = toLamp.y / distance;
        const float fade = 1.0f - squared / (REACH_METERS * REACH_METERS);
        // The area under the line keeps a lamp that is close from being brighter than its own face.
        const float amount =
          LIGHT_PER_SQUARE_METER * lamp.squareMeters * leaving * arriving * fade * fade / (XM_PI * squared + lamp.squareMeters);
        XMFLOAT3& sum = sums[row * side + column];
        sum.x += lamp.color.x * amount;
        sum.y += lamp.color.y * amount;
        sum.z += lamp.color.z * amount;
      }
    }
  }
  for (const Box& block : _arena.Cover())
  {
    const float middleX = (block.min.x + block.max.x) * 0.5f;
    const float middleZ = (block.min.z + block.max.z) * 0.5f;
    if (block.min.y > _arena.GroundMeters(middleX, middleZ) + COVERS_GROUND_BELOW_METERS)
    {
      continue;
    }
    const SampleRange rows = SamplesBetween(block.min.z, block.max.z, light.firstMeters.y, light.sideSamples);
    const SampleRange columns = SamplesBetween(block.min.x, block.max.x, light.firstMeters.x, light.sideSamples);
    for (std::uint32_t row = rows.begin; row < rows.end; ++row)
    {
      for (std::uint32_t column = columns.begin; column < columns.end; ++column)
      {
        sums[row * side + column] = {};
      }
    }
  }
  light.samples.reserve(sums.size());
  std::ranges::transform(sums, std::back_inserter(light.samples), Neuron::PackGroundLight);
  return light;
}

} // namespace Game
