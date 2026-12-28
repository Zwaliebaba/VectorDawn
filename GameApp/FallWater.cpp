#include "pch.h"

#include "FallWater.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <iterator>

namespace Game
{

namespace
{

// A fall of 4.6 m to either side has pieces of a size of one, and the far one, with 17, almost the largest.
constexpr float SCALE_OF_NO_WIDTH = 0.35f;
constexpr float SCALE_PER_HALF_WIDTH_METER = 0.14f;
constexpr float SMALLEST_SCALE = 0.7f;
constexpr float LARGEST_SCALE = 3.0f;
// A fall has a pool where it lands this near the pool a river starts with, across the ground and up.
constexpr float POOL_WITHIN_METERS = 8.0f;
constexpr float POOL_WITHIN_HEIGHT_METERS = 1.5f;
// The falls that stand this near the start of the river are seen in it.
constexpr float AT_THE_RIVER_METERS = 60.0f;

[[nodiscard]] bool ComesDown(const Fall& _fall) noexcept
{
  return _fall.lipMeters.y > _fall.footMeters && _fall.halfWidthMeters > 0.0f;
}

} // namespace

float FallScaleOf(const Fall& _fall) noexcept
{
  return std::clamp(SCALE_OF_NO_WIDTH + SCALE_PER_HALF_WIDTH_METER * _fall.halfWidthMeters, SMALLEST_SCALE, LARGEST_SCALE);
}

std::vector<Neuron::Cascade> CascadesOf(std::span<const Fall> _falls, std::span<const RiverPoint> _river)
{
  std::vector<Neuron::Cascade> cascades;
  cascades.reserve(_falls.size());
  for (const Fall& fall : _falls)
  {
    if (!ComesDown(fall))
    {
      continue;
    }
    Neuron::Cascade& cascade = cascades.emplace_back(Neuron::Cascade{.lipMeters = fall.lipMeters,
                                                                     .halfWidthMeters = fall.halfWidthMeters,
                                                                     .along = fall.along,
                                                                     .outward = fall.outward,
                                                                     .runMeters = fall.runMeters,
                                                                     .footMeters = fall.footMeters,
                                                                     .poolMeters = fall.footMeters,
                                                                     .scale = FallScaleOf(fall)});
    if (_river.empty())
    {
      continue;
    }
    const RiverPoint& start = _river.front();
    const float apartMeters = std::hypot(fall.lipMeters.x + fall.outward.x * fall.runMeters - start.xMeters,
                                         fall.lipMeters.z + fall.outward.y * fall.runMeters - start.zMeters);
    if (apartMeters <= start.halfWidthMeters + POOL_WITHIN_METERS &&
        std::abs(start.waterMeters - fall.footMeters) <= POOL_WITHIN_HEIGHT_METERS)
    {
      cascade.poolMeters = start.waterMeters;
      cascade.hasPool = 1.0f;
    }
  }
  return cascades;
}

std::vector<Neuron::Cascade> CascadesAtTheRiver(std::span<const Neuron::Cascade> _cascades, std::span<const RiverPoint> _river)
{
  std::vector<Neuron::Cascade> near;
  if (_river.empty())
  {
    return near;
  }
  std::ranges::copy_if(
    _cascades, std::back_inserter(near), [&start = _river.front()](const Neuron::Cascade& _cascade)
    { return std::hypot(_cascade.lipMeters.x - start.xMeters, _cascade.lipMeters.z - start.zMeters) <= AT_THE_RIVER_METERS; });
  std::ranges::stable_sort(near, std::ranges::greater{}, &Neuron::Cascade::halfWidthMeters);
  return near;
}

std::vector<Neuron::RiverCorner> MakeRiverCorners(const RiverFacets& _river)
{
  std::vector<Neuron::RiverCorner> corners;
  corners.reserve(_river.corners.size());
  for (const RiverFacetCorner& corner : _river.corners)
  {
    corners.push_back({.placeMeters = {corner.xMeters, corner.waterMeters, corner.zMeters},
                       .deepMeters = corner.deepMeters,
                       .flowMetersPerSecond = corner.flowMetersPerSecond,
                       .foam = corner.foam});
  }
  return corners;
}

} // namespace Game
