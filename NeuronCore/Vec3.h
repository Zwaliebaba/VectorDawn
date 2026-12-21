#pragma once

#include <cmath>

namespace Neuron
{

/// A point or a direction in the world. The world is left-handed with +Y up, in meters (ADR-007).
struct Vec3
{
  float x = 0.0f;
  float y = 0.0f;
  float z = 0.0f;
};

[[nodiscard]] constexpr Vec3 operator+(const Vec3& _a, const Vec3& _b) noexcept
{
  return {_a.x + _b.x, _a.y + _b.y, _a.z + _b.z};
}

[[nodiscard]] constexpr Vec3 operator-(const Vec3& _a, const Vec3& _b) noexcept
{
  return {_a.x - _b.x, _a.y - _b.y, _a.z - _b.z};
}

[[nodiscard]] constexpr Vec3 operator*(const Vec3& _a, float _scale) noexcept
{
  return {_a.x * _scale, _a.y * _scale, _a.z * _scale};
}

[[nodiscard]] constexpr float Dot(const Vec3& _a, const Vec3& _b) noexcept
{
  return _a.x * _b.x + _a.y * _b.y + _a.z * _b.z;
}

[[nodiscard]] constexpr Vec3 Cross(const Vec3& _a, const Vec3& _b) noexcept
{
  return {_a.y * _b.z - _a.z * _b.y, _a.z * _b.x - _a.x * _b.z, _a.x * _b.y - _a.y * _b.x};
}

[[nodiscard]] inline float Length(const Vec3& _a) noexcept
{
  return std::sqrt(Dot(_a, _a));
}

/// The direction of a vector at length one. A vector too short to have a direction comes back as zero.
[[nodiscard]] inline Vec3 Normalize(const Vec3& _a) noexcept
{
  const float length = Length(_a);
  if (length < 1.0e-6f)
  {
    return {};
  }
  return _a * (1.0f / length);
}

} // namespace Neuron
