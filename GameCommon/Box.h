#pragma once

#include "Vec3.h"

#include <algorithm>
#include <optional>

namespace Game
{

/// An axis-aligned box: a piece of cover, or a hit volume of the blocky soldier.
struct Box
{
  Neuron::Vec3 min;
  Neuron::Vec3 max;
};

/// The distance along a ray at which it enters a box, if it does so within `_maxMeters`.
/// `_direction` has length one. A ray that starts inside the box hits at distance zero.
[[nodiscard]] inline std::optional<float> RayBoxMeters(const Neuron::Vec3& _origin, const Neuron::Vec3& _direction, float _maxMeters,
                                                       const Box& _box) noexcept
{
  float nearMeters = 0.0f;
  float farMeters = _maxMeters;
  const float origin[3] = {_origin.x, _origin.y, _origin.z};
  const float direction[3] = {_direction.x, _direction.y, _direction.z};
  const float boxMin[3] = {_box.min.x, _box.min.y, _box.min.z};
  const float boxMax[3] = {_box.max.x, _box.max.y, _box.max.z};
  for (int axis = 0; axis < 3; ++axis)
  {
    if (direction[axis] > -1.0e-8f && direction[axis] < 1.0e-8f)
    {
      if (origin[axis] < boxMin[axis] || origin[axis] > boxMax[axis])
      {
        return std::nullopt;
      }
      continue;
    }
    const float inverse = 1.0f / direction[axis];
    const float first = (boxMin[axis] - origin[axis]) * inverse;
    const float second = (boxMax[axis] - origin[axis]) * inverse;
    nearMeters = std::max(nearMeters, std::min(first, second));
    farMeters = std::min(farMeters, std::max(first, second));
    if (nearMeters > farMeters)
    {
      return std::nullopt;
    }
  }
  return nearMeters;
}

} // namespace Game
