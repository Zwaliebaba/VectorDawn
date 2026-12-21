#include "pch.h"

#include "Arena.h"

#include "Tuning.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace Game
{

namespace
{

constexpr float EDGE_MARGIN_METERS = 1.0f;

// A character can stand on a box when its feet are no more than a step below the top.
[[nodiscard]] bool CanStandOn(const Box& _box, const Neuron::Vec3& _feet) noexcept
{
  return _feet.y + STEP_HEIGHT_METERS >= _box.max.y;
}

} // namespace

Arena::Arena(Heightfield _ground, std::vector<Box> _cover)
  : m_ground(std::move(_ground)),
    m_cover(std::move(_cover))
{
}

float Arena::FloorMeters(const Neuron::Vec3& _feet) const noexcept
{
  float floorMeters = m_ground.HeightMeters(_feet.x, _feet.z);
  for (const Box& box : m_cover)
  {
    const bool over = _feet.x >= box.min.x && _feet.x <= box.max.x && _feet.z >= box.min.z && _feet.z <= box.max.z;
    if (over && CanStandOn(box, _feet))
    {
      floorMeters = std::max(floorMeters, box.max.y);
    }
  }
  return floorMeters;
}

Neuron::Vec3 Arena::KeepClear(const Neuron::Vec3& _feet) const noexcept
{
  Neuron::Vec3 feet = _feet;
  for (const Box& box : m_cover)
  {
    const bool besideIt = feet.y < box.max.y && feet.y + CHARACTER_HEIGHT_METERS > box.min.y;
    if (!besideIt || CanStandOn(box, feet))
    {
      continue;
    }

    const float nearestX = std::clamp(feet.x, box.min.x, box.max.x);
    const float nearestZ = std::clamp(feet.z, box.min.z, box.max.z);
    const float awayX = feet.x - nearestX;
    const float awayZ = feet.z - nearestZ;
    const float distanceSquared = awayX * awayX + awayZ * awayZ;
    if (distanceSquared >= CHARACTER_RADIUS_METERS * CHARACTER_RADIUS_METERS)
    {
      continue;
    }

    if (distanceSquared > 1.0e-8f)
    {
      // The center is outside the box and the body overlaps a face or a corner: back off along the shortest line.
      const float distance = std::sqrt(distanceSquared);
      const float push = (CHARACTER_RADIUS_METERS - distance) / distance;
      feet.x += awayX * push;
      feet.z += awayZ * push;
      continue;
    }

    // The center is inside the box: leave by the nearest face.
    const float toMinX = feet.x - box.min.x;
    const float toMaxX = box.max.x - feet.x;
    const float toMinZ = feet.z - box.min.z;
    const float toMaxZ = box.max.z - feet.z;
    const float nearest = std::min({toMinX, toMaxX, toMinZ, toMaxZ});
    if (nearest == toMinX)
    {
      feet.x = box.min.x - CHARACTER_RADIUS_METERS;
    }
    else if (nearest == toMaxX)
    {
      feet.x = box.max.x + CHARACTER_RADIUS_METERS;
    }
    else if (nearest == toMinZ)
    {
      feet.z = box.min.z - CHARACTER_RADIUS_METERS;
    }
    else
    {
      feet.z = box.max.z + CHARACTER_RADIUS_METERS;
    }
  }

  feet.x = std::clamp(feet.x, m_ground.MinXMeters() + EDGE_MARGIN_METERS, m_ground.MaxXMeters() - EDGE_MARGIN_METERS);
  feet.z = std::clamp(feet.z, m_ground.MinZMeters() + EDGE_MARGIN_METERS, m_ground.MaxZMeters() - EDGE_MARGIN_METERS);
  return feet;
}

std::optional<float> Arena::RayMeters(const Neuron::Vec3& _origin, const Neuron::Vec3& _direction, float _maxMeters) const noexcept
{
  std::optional<float> nearest = m_ground.RayMeters(_origin, _direction, _maxMeters);
  for (const Box& box : m_cover)
  {
    const std::optional<float> hit = RayBoxMeters(_origin, _direction, nearest.value_or(_maxMeters), box);
    if (hit.has_value())
    {
      nearest = hit;
    }
  }
  return nearest;
}

Arena MakeMvpArena()
{
  constexpr std::uint32_t CELLS = 125;
  constexpr float SPACING_METERS = 2.0f;
  constexpr float HALF_METERS = static_cast<float>(CELLS) * SPACING_METERS * 0.5f;

  const Heightfield::Desc desc{
    .cellsX = CELLS, .cellsZ = CELLS, .spacingMeters = SPACING_METERS, .originXMeters = -HALF_METERS, .originZMeters = -HALF_METERS};

  // Three waves of different length and heading: rolling ground with sightlines that open and close,
  // a few meters from crest to hollow, and gentle enough to run on everywhere.
  std::vector<float> heightsMeters;
  heightsMeters.reserve((static_cast<std::size_t>(CELLS) + 1) * (static_cast<std::size_t>(CELLS) + 1));
  for (std::uint32_t sampleZ = 0; sampleZ <= CELLS; ++sampleZ)
  {
    for (std::uint32_t sampleX = 0; sampleX <= CELLS; ++sampleX)
    {
      const float xMeters = desc.originXMeters + static_cast<float>(sampleX) * SPACING_METERS;
      const float zMeters = desc.originZMeters + static_cast<float>(sampleZ) * SPACING_METERS;
      const float broad = 2.2f * std::sin(xMeters * 0.035f) * std::cos(zMeters * 0.028f);
      const float cross = 1.1f * std::sin((xMeters + zMeters) * 0.061f + 1.3f);
      const float fine = 0.4f * std::cos(xMeters * 0.13f - zMeters * 0.11f);
      heightsMeters.push_back(broad + cross + fine);
    }
  }
  Heightfield ground(desc, std::move(heightsMeters));

  // Cover around the middle of the chunk, where the player starts: center X, center Z, half width, half depth, height.
  struct Placement
  {
    float xMeters;
    float zMeters;
    float halfWidthMeters;
    float halfDepthMeters;
    float heightMeters;
  };
  constexpr Placement PLACEMENTS[] = {
    {6.0f, 10.0f, 1.5f, 0.6f, 1.3f},   {-9.0f, 14.0f, 0.6f, 2.0f, 1.3f},  {14.0f, 24.0f, 2.0f, 2.0f, 2.6f},
    {-18.0f, 30.0f, 1.2f, 1.2f, 2.6f}, {0.0f, 36.0f, 3.0f, 0.6f, 1.3f},   {24.0f, 8.0f, 0.6f, 2.5f, 1.3f},
    {-26.0f, 6.0f, 2.0f, 0.6f, 1.3f},  {10.0f, -12.0f, 1.5f, 1.5f, 2.6f}, {-12.0f, -16.0f, 2.5f, 0.6f, 1.3f},
    {30.0f, 34.0f, 1.2f, 1.2f, 2.6f},  {-34.0f, 26.0f, 0.6f, 2.0f, 1.3f}, {4.0f, 52.0f, 2.0f, 2.0f, 2.6f},
    {-22.0f, 50.0f, 3.0f, 0.6f, 1.3f}, {22.0f, 50.0f, 0.6f, 3.0f, 1.3f},  {40.0f, -6.0f, 1.5f, 1.5f, 2.6f},
    {-40.0f, -8.0f, 1.5f, 1.5f, 2.6f},
  };

  std::vector<Box> cover;
  cover.reserve(std::size(PLACEMENTS));
  for (const Placement& placement : PLACEMENTS)
  {
    // A box is sunk half a meter so that no corner hangs over a slope.
    const float groundMeters = ground.HeightMeters(placement.xMeters, placement.zMeters);
    cover.push_back(
      Box{.min = {placement.xMeters - placement.halfWidthMeters, groundMeters - 0.5f, placement.zMeters - placement.halfDepthMeters},
          .max = {placement.xMeters + placement.halfWidthMeters, groundMeters + placement.heightMeters,
                  placement.zMeters + placement.halfDepthMeters}});
  }

  return {std::move(ground), std::move(cover)};
}

} // namespace Game
