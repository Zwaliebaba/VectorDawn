#include "pch.h"

#include "FacetGround.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <utility>

using namespace DirectX;

namespace Game
{

namespace
{

// A ray is marched in steps of this, then closed in on. No facet has a corner nearer than 2 m to another (ADR-074).
constexpr float RAY_STEP_METERS = 1.0f;
// Smaller than this, seen from above, and a facet stands on its edge.
constexpr float NO_AREA = 1.0e-6f;

// A facet seen from above: where a place lies in it, as the share of its second and of its third corner.
struct Seen
{
  float alongSecond = 0.0f;
  float alongThird = 0.0f;
  bool hasArea = false;
};

[[nodiscard]] Seen SeeFrom(const SolidTriangle& _facet, float _xMeters, float _zMeters) noexcept
{
  const float sideOneX = _facet.second.x - _facet.first.x;
  const float sideOneZ = _facet.second.z - _facet.first.z;
  const float sideTwoX = _facet.third.x - _facet.first.x;
  const float sideTwoZ = _facet.third.z - _facet.first.z;
  const float area = sideOneX * sideTwoZ - sideOneZ * sideTwoX;
  if (std::abs(area) < NO_AREA)
  {
    return {};
  }
  const float x = _xMeters - _facet.first.x;
  const float z = _zMeters - _facet.first.z;
  return {.alongSecond = (x * sideTwoZ - z * sideTwoX) / area, .alongThird = (sideOneX * z - sideOneZ * x) / area, .hasArea = true};
}

// How far outside a facet a place is, as a share of the facet: zero inside it.
[[nodiscard]] float Outside(const Seen& _seen) noexcept
{
  return std::max({0.0f, -_seen.alongSecond, -_seen.alongThird, _seen.alongSecond + _seen.alongThird - 1.0f});
}

[[nodiscard]] std::uint32_t SquareAlong(float _meters, float _firstMeters, std::uint32_t _squares) noexcept
{
  const float along = std::clamp((_meters - _firstMeters) / FacetGround::SQUARE_METERS, 0.0f, static_cast<float>(_squares - 1));
  return static_cast<std::uint32_t>(along);
}

} // namespace

FacetGround::FacetGround(std::vector<SolidTriangle> _facets)
  : m_facets(std::move(_facets))
{
  if (m_facets.empty())
  {
    m_squares.assign(1, Square{});
    return;
  }
  m_minXMeters = std::numeric_limits<float>::max();
  m_minZMeters = std::numeric_limits<float>::max();
  m_maxXMeters = std::numeric_limits<float>::lowest();
  m_maxZMeters = std::numeric_limits<float>::lowest();
  for (const SolidTriangle& facet : m_facets)
  {
    for (const XMFLOAT3& corner : {facet.first, facet.second, facet.third})
    {
      m_minXMeters = std::min(m_minXMeters, corner.x);
      m_maxXMeters = std::max(m_maxXMeters, corner.x);
      m_minZMeters = std::min(m_minZMeters, corner.z);
      m_maxZMeters = std::max(m_maxZMeters, corner.z);
    }
  }
  m_squaresX = std::max<std::uint32_t>(1, static_cast<std::uint32_t>(std::ceil((m_maxXMeters - m_minXMeters) / SQUARE_METERS)));
  m_squaresZ = std::max<std::uint32_t>(1, static_cast<std::uint32_t>(std::ceil((m_maxZMeters - m_minZMeters) / SQUARE_METERS)));

  // Twice over the facets: first how many each square holds, then which.
  const std::size_t squares = std::size_t{m_squaresX} * m_squaresZ;
  m_squares.assign(squares, Square{});
  const auto eachSquareOf = [this](const SolidTriangle& _facet, const auto& _do)
  {
    const auto [lowX, highX] = std::minmax({_facet.first.x, _facet.second.x, _facet.third.x});
    const auto [lowZ, highZ] = std::minmax({_facet.first.z, _facet.second.z, _facet.third.z});
    const std::uint32_t lastX = SquareAlong(highX, m_minXMeters, m_squaresX);
    const std::uint32_t lastZ = SquareAlong(highZ, m_minZMeters, m_squaresZ);
    for (std::uint32_t squareZ = SquareAlong(lowZ, m_minZMeters, m_squaresZ); squareZ <= lastZ; ++squareZ)
    {
      for (std::uint32_t squareX = SquareAlong(lowX, m_minXMeters, m_squaresX); squareX <= lastX; ++squareX)
      {
        _do(std::size_t{squareZ} * m_squaresX + squareX);
      }
    }
  };
  for (const SolidTriangle& facet : m_facets)
  {
    eachSquareOf(facet, [this](std::size_t _square) { ++m_squares[_square].count; });
  }
  std::uint32_t first = 0;
  for (Square& square : m_squares)
  {
    square.first = first;
    first += square.count;
    square.count = 0;
  }
  m_items.assign(first, 0);
  for (std::uint32_t facet = 0; facet < m_facets.size(); ++facet)
  {
    eachSquareOf(m_facets[facet],
                 [this, facet](std::size_t _square)
                 {
                   Square& square = m_squares[_square];
                   m_items[std::size_t{square.first} + square.count] = facet;
                   ++square.count;
                 });
  }
}

const SolidTriangle* FacetGround::FacetUnder(float _xMeters, float _zMeters) const noexcept
{
  const std::size_t at =
    std::size_t{SquareAlong(_zMeters, m_minZMeters, m_squaresZ)} * m_squaresX + SquareAlong(_xMeters, m_minXMeters, m_squaresX);
  const Square& square = m_squares[at];
  const SolidTriangle* nearest = nullptr;
  float nearestOutside = std::numeric_limits<float>::max();
  for (std::uint32_t item = 0; item < square.count; ++item)
  {
    const SolidTriangle& facet = m_facets[m_items[std::size_t{square.first} + item]];
    const Seen seen = SeeFrom(facet, _xMeters, _zMeters);
    if (!seen.hasArea)
    {
      continue;
    }
    const float outside = Outside(seen);
    if (outside < nearestOutside)
    {
      nearestOutside = outside;
      nearest = &facet;
      if (outside == 0.0f)
      {
        break;
      }
    }
  }
  return nearest;
}

float FacetGround::HeightMeters(float _xMeters, float _zMeters) const noexcept
{
  const float x = std::clamp(_xMeters, m_minXMeters, m_maxXMeters);
  const float z = std::clamp(_zMeters, m_minZMeters, m_maxZMeters);
  const SolidTriangle* facet = FacetUnder(x, z);
  if (facet == nullptr)
  {
    return 0.0f;
  }
  // Over a gap the place is held to the facet, so that the height is one the facet has.
  Seen seen = SeeFrom(*facet, x, z);
  seen.alongSecond = std::clamp(seen.alongSecond, 0.0f, 1.0f);
  seen.alongThird = std::clamp(seen.alongThird, 0.0f, 1.0f - seen.alongSecond);
  return facet->first.y + seen.alongSecond * (facet->second.y - facet->first.y) + seen.alongThird * (facet->third.y - facet->first.y);
}

XMFLOAT2 FacetGround::SlopeAt(float _xMeters, float _zMeters) const noexcept
{
  const SolidTriangle* facet =
    FacetUnder(std::clamp(_xMeters, m_minXMeters, m_maxXMeters), std::clamp(_zMeters, m_minZMeters, m_maxZMeters));
  if (facet == nullptr)
  {
    return {0.0f, 0.0f};
  }
  // The facet's flat is y = first.y + slopeX * (x - first.x) + slopeZ * (z - first.z).
  const float sideOneX = facet->second.x - facet->first.x;
  const float sideOneZ = facet->second.z - facet->first.z;
  const float sideOneY = facet->second.y - facet->first.y;
  const float sideTwoX = facet->third.x - facet->first.x;
  const float sideTwoZ = facet->third.z - facet->first.z;
  const float sideTwoY = facet->third.y - facet->first.y;
  const float area = sideOneX * sideTwoZ - sideOneZ * sideTwoX;
  return {(sideOneY * sideTwoZ - sideTwoY * sideOneZ) / area, (sideOneX * sideTwoY - sideTwoX * sideOneY) / area};
}

std::optional<float> XM_CALLCONV FacetGround::RayMeters(FXMVECTOR _origin, FXMVECTOR _direction, float _maxMeters) const noexcept
{
  const auto heightAbove = [&](float _meters)
  {
    const XMVECTOR point = XMVectorAdd(_origin, XMVectorScale(_direction, _meters));
    return XMVectorGetY(point) - HeightMeters(XMVectorGetX(point), XMVectorGetZ(point));
  };

  if (heightAbove(0.0f) < 0.0f)
  {
    return 0.0f;
  }

  // March, then close in on the crossing, as `Heightfield::RayMeters` does.
  float aboveMeters = 0.0f;
  while (aboveMeters < _maxMeters)
  {
    const float nextMeters = std::min(aboveMeters + RAY_STEP_METERS, _maxMeters);
    if (heightAbove(nextMeters) < 0.0f)
    {
      float belowMeters = nextMeters;
      for (int pass = 0; pass < 12; ++pass)
      {
        const float middleMeters = (aboveMeters + belowMeters) * 0.5f;
        if (heightAbove(middleMeters) < 0.0f)
        {
          belowMeters = middleMeters;
        }
        else
        {
          aboveMeters = middleMeters;
        }
      }
      return belowMeters;
    }
    aboveMeters = nextMeters;
  }
  return std::nullopt;
}

Heightfield FacetGround::OnGrid(const Heightfield::Desc& _desc) const
{
  std::vector<float> heightsMeters;
  heightsMeters.reserve((std::size_t{_desc.cellsX} + 1) * (std::size_t{_desc.cellsZ} + 1));
  for (std::uint32_t sampleZ = 0; sampleZ <= _desc.cellsZ; ++sampleZ)
  {
    for (std::uint32_t sampleX = 0; sampleX <= _desc.cellsX; ++sampleX)
    {
      heightsMeters.push_back(HeightMeters(_desc.originXMeters + static_cast<float>(sampleX) * _desc.spacingMeters,
                                           _desc.originZMeters + static_cast<float>(sampleZ) * _desc.spacingMeters));
    }
  }
  return Heightfield(_desc, std::move(heightsMeters));
}

} // namespace Game
