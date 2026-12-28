#include "pch.h"

#include "ArenaMesh.h"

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
// Rock (ADR-046) is one cool gray, the gray of the far land around it. It was a dusty brown on slopes
// until 2026-12-23, when the ground and the far land were seen beside each other.
constexpr Rgb ROCK_COLOR{143, 140, 136};
constexpr Rgb COVER_COLOR{196, 118, 62};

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

std::uint32_t RockColor() noexcept
{
  return Neuron::PackColor(ROCK_COLOR.red, ROCK_COLOR.green, ROCK_COLOR.blue, Neuron::Surface::Rock);
}

std::vector<MeshVertex> MakeFacetVertices(const FacetGround& _ground)
{
  const std::uint32_t rock = RockColor();
  std::vector<MeshVertex> vertices;
  vertices.reserve(_ground.Facets().size() * 3);
  for (const SolidTriangle& facet : _ground.Facets())
  {
    AddTriangle(vertices, XMLoadFloat3(&facet.first), XMLoadFloat3(&facet.second), XMLoadFloat3(&facet.third), rock);
  }
  return vertices;
}

std::vector<MeshVertex> MakeGroundVertices(const Heightfield& _ground)
{
  const Heightfield::Desc& desc = _ground.Description();

  const auto corner = [&](std::uint32_t _sampleX, std::uint32_t _sampleZ)
  {
    return XMVectorSet(desc.originXMeters + static_cast<float>(_sampleX) * desc.spacingMeters, _ground.SampleMeters(_sampleX, _sampleZ),
                       desc.originZMeters + static_cast<float>(_sampleZ) * desc.spacingMeters, 0.0f);
  };
  const std::uint32_t rock = RockColor();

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
      AddTriangle(vertices, nearLeft, farRight, nearRight, rock);
      AddTriangle(vertices, nearLeft, farLeft, farRight, rock);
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
