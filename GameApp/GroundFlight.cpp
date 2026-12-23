#include "pch.h"

#include "GroundFlight.h"

#include <algorithm>
#include <cmath>

using namespace DirectX;

namespace Game
{

namespace
{

// How many places of the path the ground is read at for the height of one eye, and over what part of the circle.
constexpr int HEIGHT_SAMPLES = 17;
constexpr float HEIGHT_STRETCH = 1.0f / 16.0f;

} // namespace

GroundFlightEye GroundFlightEyeAt(const Heightfield& _ground, float _around) noexcept
{
  const float middleX = (_ground.MinXMeters() + _ground.MaxXMeters()) * 0.5f;
  const float middleZ = (_ground.MinZMeters() + _ground.MaxZMeters()) * 0.5f;
  const float radius = std::min(_ground.MaxXMeters() - _ground.MinXMeters(), _ground.MaxZMeters() - _ground.MinZMeters()) * 0.25f;
  const auto placeAt = [&](float _part)
  {
    const float angle = _part * XM_2PI;
    return XMFLOAT2{middleX + radius * std::sin(angle), middleZ + radius * std::cos(angle)};
  };

  float sum = 0.0f;
  for (int sample = 0; sample < HEIGHT_SAMPLES; ++sample)
  {
    const float part = _around + (static_cast<float>(sample) / static_cast<float>(HEIGHT_SAMPLES - 1) - 0.5f) * HEIGHT_STRETCH;
    const XMFLOAT2 place = placeAt(part);
    sum += _ground.HeightMeters(place.x, place.y);
  }
  const XMFLOAT2 here = placeAt(_around);
  const float height =
    std::max(sum / static_cast<float>(HEIGHT_SAMPLES) + FLIGHT_HEIGHT_METERS, _ground.HeightMeters(here.x, here.y) + FLIGHT_CLEAR_METERS);
  // Going around with a growing angle, the way ahead is a quarter turn on from the line out of the middle.
  return {.positionMeters = {here.x, height, here.y}, .yawRadians = _around * XM_2PI + XM_PIDIV2};
}

} // namespace Game
