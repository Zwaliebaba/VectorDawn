#include "pch.h"

#include "SeaSwell.h"

#include <array>
#include <cmath>
#include <numbers>
#include <utility>

using namespace DirectX;

namespace Game
{

namespace
{

// The sea's one tone (style guide, section 5).
constexpr std::uint32_t SEA_COLOR = Neuron::PackColor(62, 85, 104);

// One long wave: from crest to crest, how high a crest stands over the still sea, from one crest to the next
// at a place, which way it runs as X and Z, and where in its turn it is at the origin when the time is zero.
struct Wave
{
  float lengthMeters;
  float heightMeters;
  float periodSeconds;
  float wayX;
  float wayZ;
  float startTurns;
};

// They run toward the land, which lies east of the sea, each a little off the others so that the crests cross.
// They are steep enough that the light on a facet changes as they pass, which a real swell of this height is
// not, and take half again as long as water would: it is the slowness that makes it a swell.
constexpr std::array<Wave, 3> WAVES{
  {{.lengthMeters = 300.0f, .heightMeters = 2.2f, .periodSeconds = 21.0f, .wayX = 0.94f, .wayZ = 0.342f, .startTurns = 0.0f},
   {.lengthMeters = 190.0f, .heightMeters = 1.3f, .periodSeconds = 16.5f, .wayX = 0.966f, .wayZ = -0.259f, .startTurns = 0.37f},
   {.lengthMeters = 120.0f, .heightMeters = 0.8f, .periodSeconds = 13.0f, .wayX = 0.819f, .wayZ = 0.574f, .startTurns = 0.71f}}};

} // namespace

float SwellMetersAt(float _xMeters, float _zMeters, double _seconds) noexcept
{
  float meters = 0.0f;
  for (const Wave& wave : WAVES)
  {
    // In turns, and the whole turns taken off before anything is narrowed: after hours the time is large.
    const double turns = static_cast<double>(_xMeters * wave.wayX + _zMeters * wave.wayZ) / static_cast<double>(wave.lengthMeters) -
                         _seconds / static_cast<double>(wave.periodSeconds) + static_cast<double>(wave.startTurns);
    meters += wave.heightMeters * std::sin(static_cast<float>(turns - std::floor(turns)) * 2.0f * std::numbers::pi_v<float>);
  }
  return meters;
}

float HighestSwellMeters() noexcept
{
  float meters = 0.0f;
  for (const Wave& wave : WAVES)
  {
    meters += wave.heightMeters;
  }
  return meters;
}

SeaSwell::SeaSwell(const SeaFacets& _sea, float _seaMeters)
  : m_corners(_sea.corners),
    m_seaMeters(_seaMeters)
{
  m_heights.resize(m_corners.size());
  m_triangles.reserve(_sea.triangles.size());
  for (std::size_t first = 0; first + 2 < _sea.triangles.size(); first += 3)
  {
    std::uint32_t a = _sea.triangles[first];
    std::uint32_t b = _sea.triangles[first + 1];
    std::uint32_t c = _sea.triangles[first + 2];
    if (a >= m_corners.size() || b >= m_corners.size() || c >= m_corners.size())
    {
      continue; // a triangle of corners there are not is none
    }
    // Clockwise seen from above, whichever way it came: that is the order whose normal points up.
    const float turned = (m_corners[b].zMeters - m_corners[a].zMeters) * (m_corners[c].xMeters - m_corners[a].xMeters) -
                         (m_corners[b].xMeters - m_corners[a].xMeters) * (m_corners[c].zMeters - m_corners[a].zMeters);
    if (turned == 0.0f)
    {
      continue; // it has no area
    }
    if (turned < 0.0f)
    {
      std::swap(b, c);
    }
    m_triangles.push_back(a);
    m_triangles.push_back(b);
    m_triangles.push_back(c);
  }
}

void SeaSwell::At(double _seconds, std::vector<Neuron::MeshVertex>& _outVertices)
{
  for (std::size_t corner = 0; corner < m_corners.size(); ++corner)
  {
    const SeaCorner& at = m_corners[corner];
    m_heights[corner] = m_seaMeters + (at.swellShare > 0.0f ? at.swellShare * SwellMetersAt(at.xMeters, at.zMeters, _seconds) : 0.0f);
  }
  _outVertices.clear();
  _outVertices.reserve(m_triangles.size());
  for (std::size_t first = 0; first + 2 < m_triangles.size(); first += 3)
  {
    std::array<XMVECTOR, 3> places{};
    for (std::size_t corner = 0; corner < places.size(); ++corner)
    {
      const std::uint32_t number = m_triangles[first + corner];
      places.at(corner) = XMVectorSet(m_corners[number].xMeters, m_heights[number], m_corners[number].zMeters, 0.0f);
    }
    const XMVECTOR normal =
      XMVector3Normalize(XMVector3Cross(XMVectorSubtract(places[1], places[0]), XMVectorSubtract(places[2], places[0])));
    for (const XMVECTOR place : places)
    {
      Neuron::MeshVertex& vertex = _outVertices.emplace_back();
      XMStoreFloat3(&vertex.position, place);
      XMStoreFloat3(&vertex.normal, normal);
      vertex.colorSrgb = SEA_COLOR;
    }
  }
}

} // namespace Game
