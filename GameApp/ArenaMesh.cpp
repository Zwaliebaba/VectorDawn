#include "pch.h"

#include "ArenaMesh.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>

using namespace DirectX;

namespace Game
{

namespace
{

using Neuron::MeshVertex;

// Colors, sRGB.
struct Rgb
{
  std::uint8_t red;
  std::uint8_t green;
  std::uint8_t blue;
};
// Rock (ADR-046): cool gray where the ground is level, the gray of the far land around it, and a dusty
// brown on the slopes of the hills. The brown is grayer than it looks here, because the sun warms it.
constexpr Rgb COOL_ROCK_COLOR{143, 140, 136};
constexpr Rgb WARM_ROCK_COLOR{161, 138, 124};
// Ground flatter than the first is all cool, and steeper than the second all warm. Sites, ways and the
// ground people fight on are flatter than the first.
constexpr float COOL_BELOW_DEGREES = 7.0f;
constexpr float WARM_ABOVE_DEGREES = 28.0f;
// Toward the edge of the field the brown fades, because the far land that begins there is all cool.
constexpr float EDGE_FADE_METERS = 40.0f;
constexpr Rgb COVER_COLOR{196, 118, 62};

[[nodiscard]] std::uint8_t Blend(std::uint8_t _from, std::uint8_t _to, float _amount) noexcept
{
  return static_cast<std::uint8_t>(
    std::lround(static_cast<float>(_from) + (static_cast<float>(_to) - static_cast<float>(_from)) * _amount));
}

// One triangle, its corners given clockwise as seen from the side it faces.
void XM_CALLCONV AddTriangle(std::vector<MeshVertex>& _vertices, FXMVECTOR _first, FXMVECTOR _second, FXMVECTOR _third,
                             std::uint32_t _colorSrgb)
{
  const XMVECTOR normal = XMVector3Normalize(XMVector3Cross(XMVectorSubtract(_second, _first), XMVectorSubtract(_third, _first)));
  for (const XMVECTOR corner : {_first, _second, _third})
  {
    MeshVertex& vertex = _vertices.emplace_back();
    XMStoreFloat3(&vertex.position, corner);
    XMStoreFloat3(&vertex.normal, normal);
    vertex.colorSrgb = _colorSrgb;
  }
}

// A flat four-sided face, its corners given clockwise as seen from the side it faces.
void XM_CALLCONV AddFace(std::vector<MeshVertex>& _vertices, FXMVECTOR _first, FXMVECTOR _second, FXMVECTOR _third, GXMVECTOR _fourth,
                         std::uint32_t _colorSrgb)
{
  AddTriangle(_vertices, _first, _second, _third, _colorSrgb);
  AddTriangle(_vertices, _first, _third, _fourth, _colorSrgb);
}

} // namespace

std::uint32_t RockColorOf(float _slopeDegrees, float _fromEdgeMeters) noexcept
{
  // How much of something there is, from none at the first value to all at the second, eased at both ends.
  const auto eased = [](float _none, float _all, float _value)
  {
    const float share = std::clamp((_value - _none) / (_all - _none), 0.0f, 1.0f);
    return share * share * (3.0f - 2.0f * share);
  };
  const float warmth = eased(COOL_BELOW_DEGREES, WARM_ABOVE_DEGREES, _slopeDegrees) * eased(0.0f, EDGE_FADE_METERS, _fromEdgeMeters);
  return Neuron::PackColor(Blend(COOL_ROCK_COLOR.red, WARM_ROCK_COLOR.red, warmth),
                           Blend(COOL_ROCK_COLOR.green, WARM_ROCK_COLOR.green, warmth),
                           Blend(COOL_ROCK_COLOR.blue, WARM_ROCK_COLOR.blue, warmth));
}

std::vector<MeshVertex> MakeGroundVertices(const Heightfield& _ground)
{
  const Heightfield::Desc& desc = _ground.Description();

  const auto corner = [&](std::uint32_t _sampleX, std::uint32_t _sampleZ)
  {
    return XMVectorSet(desc.originXMeters + static_cast<float>(_sampleX) * desc.spacingMeters, _ground.SampleMeters(_sampleX, _sampleZ),
                       desc.originZMeters + static_cast<float>(_sampleZ) * desc.spacingMeters, 0.0f);
  };
  // A triangle takes one color, by how steep it is.
  const auto colorOf = [&](FXMVECTOR _first, FXMVECTOR _second, FXMVECTOR _third)
  {
    const XMVECTOR normal = XMVector3Normalize(XMVector3Cross(XMVectorSubtract(_second, _first), XMVectorSubtract(_third, _first)));
    const float slopeDegrees = XMConvertToDegrees(std::acos(std::clamp(XMVectorGetY(normal), -1.0f, 1.0f)));
    const float fromEdgeMeters = std::min({XMVectorGetX(_first) - _ground.MinXMeters(), _ground.MaxXMeters() - XMVectorGetX(_first),
                                           XMVectorGetZ(_first) - _ground.MinZMeters(), _ground.MaxZMeters() - XMVectorGetZ(_first)});
    return RockColorOf(slopeDegrees, fromEdgeMeters);
  };

  std::vector<MeshVertex> vertices;
  vertices.reserve(static_cast<std::size_t>(desc.cellsX) * static_cast<std::size_t>(desc.cellsZ) * 6);
  for (std::uint32_t cellZ = 0; cellZ < desc.cellsZ; ++cellZ)
  {
    for (std::uint32_t cellX = 0; cellX < desc.cellsX; ++cellX)
    {
      const XMVECTOR nearLeft = corner(cellX, cellZ);
      const XMVECTOR nearRight = corner(cellX + 1, cellZ);
      const XMVECTOR farLeft = corner(cellX, cellZ + 1);
      const XMVECTOR farRight = corner(cellX + 1, cellZ + 1);
      // The diagonal runs from the near-left corner to the far-right one, as Heightfield::HeightMeters has it.
      AddTriangle(vertices, nearLeft, farRight, nearRight, colorOf(nearLeft, farRight, nearRight));
      AddTriangle(vertices, nearLeft, farLeft, farRight, colorOf(nearLeft, farLeft, farRight));
    }
  }
  return vertices;
}

std::vector<MeshVertex> MakeCoverVertices(std::span<const Box> _cover)
{
  return MakeBoxVertices(_cover, Neuron::PackColor(COVER_COLOR.red, COVER_COLOR.green, COVER_COLOR.blue));
}

std::vector<MeshVertex> MakeBoxVertices(std::span<const Box> _boxes, std::uint32_t _colorSrgb)
{
  const std::uint32_t color = _colorSrgb;

  std::vector<MeshVertex> vertices;
  vertices.reserve(_boxes.size() * 36);
  for (const Box& box : _boxes)
  {
    // The eight corners, named by which end of each axis they are at: x, then y, then z.
    const XMVECTOR lowLowLow = XMVectorSet(box.min.x, box.min.y, box.min.z, 0.0f);
    const XMVECTOR highLowLow = XMVectorSet(box.max.x, box.min.y, box.min.z, 0.0f);
    const XMVECTOR lowHighLow = XMVectorSet(box.min.x, box.max.y, box.min.z, 0.0f);
    const XMVECTOR highHighLow = XMVectorSet(box.max.x, box.max.y, box.min.z, 0.0f);
    const XMVECTOR lowLowHigh = XMVectorSet(box.min.x, box.min.y, box.max.z, 0.0f);
    const XMVECTOR highLowHigh = XMVectorSet(box.max.x, box.min.y, box.max.z, 0.0f);
    const XMVECTOR lowHighHigh = XMVectorSet(box.min.x, box.max.y, box.max.z, 0.0f);
    const XMVECTOR highHighHigh = XMVectorSet(box.max.x, box.max.y, box.max.z, 0.0f);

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
