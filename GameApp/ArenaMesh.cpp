#include "pch.h"

#include "ArenaMesh.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace Game
{

namespace
{

using Neuron::MeshVertex;
using Neuron::Vec3;

// Placeholder colors, sRGB. The ground runs from the first in the hollows to the second on the crests.
struct Rgb
{
  std::uint8_t red;
  std::uint8_t green;
  std::uint8_t blue;
};
constexpr Rgb HOLLOW_COLOR{62, 84, 74};
constexpr Rgb CREST_COLOR{164, 150, 108};
constexpr Rgb COVER_COLOR{196, 118, 62};

[[nodiscard]] std::uint8_t Blend(std::uint8_t _from, std::uint8_t _to, float _amount) noexcept
{
  return static_cast<std::uint8_t>(
    std::lround(static_cast<float>(_from) + (static_cast<float>(_to) - static_cast<float>(_from)) * _amount));
}

// One triangle, its corners given clockwise as seen from the side it faces.
void AddTriangle(std::vector<MeshVertex>& _vertices, const Vec3& _first, const Vec3& _second, const Vec3& _third, std::uint32_t _colorSrgb)
{
  const Vec3 normal = Neuron::Normalize(Neuron::Cross(_second - _first, _third - _first));
  _vertices.push_back({.position = _first, .normal = normal, .colorSrgb = _colorSrgb});
  _vertices.push_back({.position = _second, .normal = normal, .colorSrgb = _colorSrgb});
  _vertices.push_back({.position = _third, .normal = normal, .colorSrgb = _colorSrgb});
}

// A flat four-sided face, its corners given clockwise as seen from the side it faces.
void AddFace(std::vector<MeshVertex>& _vertices, const Vec3& _first, const Vec3& _second, const Vec3& _third, const Vec3& _fourth,
             std::uint32_t _colorSrgb)
{
  AddTriangle(_vertices, _first, _second, _third, _colorSrgb);
  AddTriangle(_vertices, _first, _third, _fourth, _colorSrgb);
}

} // namespace

std::vector<MeshVertex> MakeGroundVertices(const Heightfield& _ground)
{
  const Heightfield::Desc& desc = _ground.Description();

  float lowestMeters = _ground.SampleMeters(0, 0);
  float highestMeters = lowestMeters;
  for (std::uint32_t sampleZ = 0; sampleZ <= desc.cellsZ; ++sampleZ)
  {
    for (std::uint32_t sampleX = 0; sampleX <= desc.cellsX; ++sampleX)
    {
      lowestMeters = std::min(lowestMeters, _ground.SampleMeters(sampleX, sampleZ));
      highestMeters = std::max(highestMeters, _ground.SampleMeters(sampleX, sampleZ));
    }
  }
  const float reliefMeters = std::max(highestMeters - lowestMeters, 1.0e-3f);

  const auto corner = [&](std::uint32_t _sampleX, std::uint32_t _sampleZ) -> Vec3
  {
    return {desc.originXMeters + static_cast<float>(_sampleX) * desc.spacingMeters, _ground.SampleMeters(_sampleX, _sampleZ),
            desc.originZMeters + static_cast<float>(_sampleZ) * desc.spacingMeters};
  };
  // A triangle takes one color, by the height of its middle.
  const auto colorOf = [&](const Vec3& _first, const Vec3& _second, const Vec3& _third)
  {
    const float amount = std::clamp(((_first.y + _second.y + _third.y) / 3.0f - lowestMeters) / reliefMeters, 0.0f, 1.0f);
    return Neuron::PackColor(Blend(HOLLOW_COLOR.red, CREST_COLOR.red, amount), Blend(HOLLOW_COLOR.green, CREST_COLOR.green, amount),
                             Blend(HOLLOW_COLOR.blue, CREST_COLOR.blue, amount));
  };

  std::vector<MeshVertex> vertices;
  vertices.reserve(static_cast<std::size_t>(desc.cellsX) * static_cast<std::size_t>(desc.cellsZ) * 6);
  for (std::uint32_t cellZ = 0; cellZ < desc.cellsZ; ++cellZ)
  {
    for (std::uint32_t cellX = 0; cellX < desc.cellsX; ++cellX)
    {
      const Vec3 nearLeft = corner(cellX, cellZ);
      const Vec3 nearRight = corner(cellX + 1, cellZ);
      const Vec3 farLeft = corner(cellX, cellZ + 1);
      const Vec3 farRight = corner(cellX + 1, cellZ + 1);
      // The diagonal runs from the near-left corner to the far-right one, as Heightfield::HeightMeters has it.
      AddTriangle(vertices, nearLeft, farRight, nearRight, colorOf(nearLeft, farRight, nearRight));
      AddTriangle(vertices, nearLeft, farLeft, farRight, colorOf(nearLeft, farLeft, farRight));
    }
  }
  return vertices;
}

std::vector<MeshVertex> MakeCoverVertices(std::span<const Box> _cover)
{
  const std::uint32_t color = Neuron::PackColor(COVER_COLOR.red, COVER_COLOR.green, COVER_COLOR.blue);

  std::vector<MeshVertex> vertices;
  vertices.reserve(_cover.size() * 36);
  for (const Box& box : _cover)
  {
    // The eight corners, named by which end of each axis they are at: x, then y, then z.
    const Vec3 lowLowLow{box.min.x, box.min.y, box.min.z};
    const Vec3 highLowLow{box.max.x, box.min.y, box.min.z};
    const Vec3 lowHighLow{box.min.x, box.max.y, box.min.z};
    const Vec3 highHighLow{box.max.x, box.max.y, box.min.z};
    const Vec3 lowLowHigh{box.min.x, box.min.y, box.max.z};
    const Vec3 highLowHigh{box.max.x, box.min.y, box.max.z};
    const Vec3 lowHighHigh{box.min.x, box.max.y, box.max.z};
    const Vec3 highHighHigh{box.max.x, box.max.y, box.max.z};

    AddFace(vertices, lowHighLow, lowHighHigh, highHighHigh, highHighLow, color); // top, facing +Y
    AddFace(vertices, lowLowLow, highLowLow, highLowHigh, lowLowHigh, color);     // bottom, facing -Y
    AddFace(vertices, lowLowLow, lowHighLow, highHighLow, highLowLow, color);     // near, facing -Z
    AddFace(vertices, highLowHigh, highHighHigh, lowHighHigh, lowLowHigh, color); // far, facing +Z
    AddFace(vertices, lowLowHigh, lowHighHigh, lowHighLow, lowLowLow, color);     // left, facing -X
    AddFace(vertices, highLowLow, highHighLow, highHighHigh, highLowHigh, color); // right, facing +X
  }
  return vertices;
}

} // namespace Game
