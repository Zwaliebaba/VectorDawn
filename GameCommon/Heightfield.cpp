#include "pch.h"

#include "Heightfield.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

using namespace DirectX;

namespace Game
{

Heightfield::Heightfield(const Desc& _desc, std::vector<float> _heightsMeters)
  : m_desc(_desc),
    m_heightsMeters(std::move(_heightsMeters))
{
  m_desc.cellsX = std::max<std::uint32_t>(m_desc.cellsX, 1);
  m_desc.cellsZ = std::max<std::uint32_t>(m_desc.cellsZ, 1);
  // A field that was handed the wrong number of samples is made level rather than read out of bounds.
  m_heightsMeters.resize((static_cast<std::size_t>(m_desc.cellsX) + 1) * (static_cast<std::size_t>(m_desc.cellsZ) + 1), 0.0f);
}

Heightfield Heightfield::Flat(const Desc& _desc, float _heightMeters)
{
  Heightfield field(_desc, {});
  std::fill(field.m_heightsMeters.begin(), field.m_heightsMeters.end(), _heightMeters);
  return field;
}

float Heightfield::MaxXMeters() const noexcept
{
  return m_desc.originXMeters + static_cast<float>(m_desc.cellsX) * m_desc.spacingMeters;
}

float Heightfield::MaxZMeters() const noexcept
{
  return m_desc.originZMeters + static_cast<float>(m_desc.cellsZ) * m_desc.spacingMeters;
}

float Heightfield::SampleMeters(std::uint32_t _sampleX, std::uint32_t _sampleZ) const noexcept
{
  const std::size_t sampleX = std::min(_sampleX, m_desc.cellsX);
  const std::size_t sampleZ = std::min(_sampleZ, m_desc.cellsZ);
  return m_heightsMeters[sampleZ * (static_cast<std::size_t>(m_desc.cellsX) + 1) + sampleX];
}

float Heightfield::HeightMeters(float _xMeters, float _zMeters) const noexcept
{
  const float gridX = std::clamp((_xMeters - m_desc.originXMeters) / m_desc.spacingMeters, 0.0f, static_cast<float>(m_desc.cellsX));
  const float gridZ = std::clamp((_zMeters - m_desc.originZMeters) / m_desc.spacingMeters, 0.0f, static_cast<float>(m_desc.cellsZ));
  const std::uint32_t cellX = std::min(static_cast<std::uint32_t>(gridX), m_desc.cellsX - 1);
  const std::uint32_t cellZ = std::min(static_cast<std::uint32_t>(gridZ), m_desc.cellsZ - 1);
  const float alongX = gridX - static_cast<float>(cellX);
  const float alongZ = gridZ - static_cast<float>(cellZ);

  const float nearLeft = SampleMeters(cellX, cellZ);
  const float nearRight = SampleMeters(cellX + 1, cellZ);
  const float farLeft = SampleMeters(cellX, cellZ + 1);
  const float farRight = SampleMeters(cellX + 1, cellZ + 1);

  // Each cell is two triangles split along the diagonal from its near-left corner to its far-right one.
  if (alongX >= alongZ)
  {
    return nearLeft + alongX * (nearRight - nearLeft) + alongZ * (farRight - nearRight);
  }
  return nearLeft + alongX * (farRight - farLeft) + alongZ * (farLeft - nearLeft);
}

XMFLOAT2 Heightfield::SlopeAt(float _xMeters, float _zMeters) const noexcept
{
  const float gridX = std::clamp((_xMeters - m_desc.originXMeters) / m_desc.spacingMeters, 0.0f, static_cast<float>(m_desc.cellsX));
  const float gridZ = std::clamp((_zMeters - m_desc.originZMeters) / m_desc.spacingMeters, 0.0f, static_cast<float>(m_desc.cellsZ));
  const std::uint32_t cellX = std::min(static_cast<std::uint32_t>(gridX), m_desc.cellsX - 1);
  const std::uint32_t cellZ = std::min(static_cast<std::uint32_t>(gridZ), m_desc.cellsZ - 1);

  const float nearLeft = SampleMeters(cellX, cellZ);
  const float nearRight = SampleMeters(cellX + 1, cellZ);
  const float farLeft = SampleMeters(cellX, cellZ + 1);
  const float farRight = SampleMeters(cellX + 1, cellZ + 1);

  // The same two triangles as `HeightMeters`.
  if (gridX - static_cast<float>(cellX) >= gridZ - static_cast<float>(cellZ))
  {
    return {(nearRight - nearLeft) / m_desc.spacingMeters, (farRight - nearRight) / m_desc.spacingMeters};
  }
  return {(farRight - farLeft) / m_desc.spacingMeters, (farLeft - nearLeft) / m_desc.spacingMeters};
}

std::optional<float> XM_CALLCONV Heightfield::RayMeters(FXMVECTOR _origin, FXMVECTOR _direction, float _maxMeters) const noexcept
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

  // March at half the grid spacing, then close in on the crossing. A ridge thinner than a step can be missed;
  // at a two-meter grid nothing in the field is.
  const float stepMeters = m_desc.spacingMeters * 0.5f;
  float aboveMeters = 0.0f;
  while (aboveMeters < _maxMeters)
  {
    const float nextMeters = std::min(aboveMeters + stepMeters, _maxMeters);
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

} // namespace Game
