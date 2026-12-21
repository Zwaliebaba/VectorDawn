#pragma once

#include "Vec3.h"

#include <DirectXMath.h>

#include <algorithm>
#include <cmath>

namespace Neuron
{

// The math of a skeleton (ADR-019). A matrix is a `DirectX::XMFLOAT4X4` used the way the shaders use it:
// a point is a row vector on the left, `point * matrix`, and the translation is the fourth row. A pose is
// kept as translation, rotation and scale rather than as matrices, because two poses blend bone by bone
// in that form and do not as matrices.

/// A rotation at length one. Turning a vector by it is the usual `q v q*`.
struct Quaternion
{
  float x = 0.0f;
  float y = 0.0f;
  float z = 0.0f;
  float w = 1.0f;
};

/// Where a bone is in its parent: scaled, then turned, then moved.
struct BoneTransform
{
  Vec3 translation;
  Quaternion rotation;
  Vec3 scale{1.0f, 1.0f, 1.0f};
};

inline constexpr DirectX::XMFLOAT4X4 IDENTITY_MATRIX{1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
                                                     0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f};

/// The opposite turn.
[[nodiscard]] constexpr Quaternion Conjugate(const Quaternion& _a) noexcept
{
  return {-_a.x, -_a.y, -_a.z, _a.w};
}

/// One turn followed by another, as one turn.
[[nodiscard]] constexpr Quaternion Concatenate(const Quaternion& _first, const Quaternion& _then) noexcept
{
  return {_then.w * _first.x + _then.x * _first.w + _then.y * _first.z - _then.z * _first.y,
          _then.w * _first.y - _then.x * _first.z + _then.y * _first.w + _then.z * _first.x,
          _then.w * _first.z + _then.x * _first.y - _then.y * _first.x + _then.z * _first.w,
          _then.w * _first.w - _then.x * _first.x - _then.y * _first.y - _then.z * _first.z};
}

/// The quaternion at length one. One too short to have a direction comes back as no turn at all.
[[nodiscard]] inline Quaternion NormalizeRotation(const Quaternion& _a) noexcept
{
  const float length = std::sqrt(_a.x * _a.x + _a.y * _a.y + _a.z * _a.z + _a.w * _a.w);
  if (!(length > 1.0e-12f))
  {
    return {};
  }
  const float scale = 1.0f / length;
  return {_a.x * scale, _a.y * scale, _a.z * scale, _a.w * scale};
}

/// A vector turned by a rotation.
[[nodiscard]] constexpr Vec3 Rotate(const Quaternion& _rotation, const Vec3& _vector) noexcept
{
  const Vec3 axis{_rotation.x, _rotation.y, _rotation.z};
  const Vec3 once = Cross(axis, _vector);
  const Vec3 twice = Cross(axis, once);
  return _vector + (once * _rotation.w + twice) * 2.0f;
}

/// The turn that pitches a body facing +Z: a positive angle lifts what points forward (ADR-007).
[[nodiscard]] inline Quaternion PitchRotation(float _pitchRadians) noexcept
{
  return {-std::sin(_pitchRadians * 0.5f), 0.0f, 0.0f, std::cos(_pitchRadians * 0.5f)};
}

/// The turn that yaws a body facing +Z: a positive angle turns it right, toward +X (ADR-007).
[[nodiscard]] inline Quaternion YawRotation(float _yawRadians) noexcept
{
  return {0.0f, std::sin(_yawRadians * 0.5f), 0.0f, std::cos(_yawRadians * 0.5f)};
}

/// Part of the way from one turn to another along the shorter arc. `_amount` runs from 0 to 1.
[[nodiscard]] inline Quaternion Slerp(const Quaternion& _from, const Quaternion& _to, float _amount) noexcept
{
  float cosine = _from.x * _to.x + _from.y * _to.y + _from.z * _to.z + _from.w * _to.w;
  // A quaternion and its negative are the same turn. Going to the nearer of the two is the shorter arc.
  const float sign = cosine < 0.0f ? -1.0f : 1.0f;
  cosine *= sign;
  float fromWeight = 1.0f - _amount;
  float toWeight = _amount;
  if (cosine < 0.9995f)
  {
    const float angle = std::acos(cosine);
    const float sine = std::sin(angle);
    fromWeight = std::sin((1.0f - _amount) * angle) / sine;
    toWeight = std::sin(_amount * angle) / sine;
  }
  toWeight *= sign;
  return NormalizeRotation({_from.x * fromWeight + _to.x * toWeight, _from.y * fromWeight + _to.y * toWeight,
                            _from.z * fromWeight + _to.z * toWeight, _from.w * fromWeight + _to.w * toWeight});
}

/// Part of the way from one bone transform to another. `_amount` runs from 0 to 1.
[[nodiscard]] inline BoneTransform Blend(const BoneTransform& _from, const BoneTransform& _to, float _amount) noexcept
{
  return {.translation = _from.translation + (_to.translation - _from.translation) * _amount,
          .rotation = Slerp(_from.rotation, _to.rotation, _amount),
          .scale = _from.scale + (_to.scale - _from.scale) * _amount};
}

/// A value eased from 0 to 1: it starts and ends without speed, so a blend driven by it has no kink at either end.
[[nodiscard]] constexpr float SmoothStep(float _amount) noexcept
{
  const float clamped = std::clamp(_amount, 0.0f, 1.0f);
  return clamped * clamped * (3.0f - 2.0f * clamped);
}

/// The matrix that does what a bone transform says.
[[nodiscard]] constexpr DirectX::XMFLOAT4X4 ToMatrix(const BoneTransform& _transform) noexcept
{
  const Vec3 rowX = Rotate(_transform.rotation, {1.0f, 0.0f, 0.0f}) * _transform.scale.x;
  const Vec3 rowY = Rotate(_transform.rotation, {0.0f, 1.0f, 0.0f}) * _transform.scale.y;
  const Vec3 rowZ = Rotate(_transform.rotation, {0.0f, 0.0f, 1.0f}) * _transform.scale.z;
  const Vec3& move = _transform.translation;
  return {rowX.x, rowX.y, rowX.z, 0.0f, rowY.x, rowY.y, rowY.z, 0.0f, rowZ.x, rowZ.y, rowZ.z, 0.0f, move.x, move.y, move.z, 1.0f};
}

/// One matrix followed by another, as one matrix.
[[nodiscard]] inline DirectX::XMFLOAT4X4 Concatenate(const DirectX::XMFLOAT4X4& _first, const DirectX::XMFLOAT4X4& _then) noexcept
{
  DirectX::XMFLOAT4X4 result{};
  for (int row = 0; row < 4; ++row)
  {
    for (int column = 0; column < 4; ++column)
    {
      result.m[row][column] = _first.m[row][0] * _then.m[0][column] + _first.m[row][1] * _then.m[1][column] +
                              _first.m[row][2] * _then.m[2][column] + _first.m[row][3] * _then.m[3][column];
    }
  }
  return result;
}

/// A point taken through a matrix.
[[nodiscard]] inline Vec3 TransformPoint(const Vec3& _point, const DirectX::XMFLOAT4X4& _matrix) noexcept
{
  return {_point.x * _matrix.m[0][0] + _point.y * _matrix.m[1][0] + _point.z * _matrix.m[2][0] + _matrix.m[3][0],
          _point.x * _matrix.m[0][1] + _point.y * _matrix.m[1][1] + _point.z * _matrix.m[2][1] + _matrix.m[3][1],
          _point.x * _matrix.m[0][2] + _point.y * _matrix.m[1][2] + _point.z * _matrix.m[2][2] + _matrix.m[3][2]};
}

/// A direction taken through a matrix: turned and scaled, not moved.
[[nodiscard]] inline Vec3 TransformDirection(const Vec3& _direction, const DirectX::XMFLOAT4X4& _matrix) noexcept
{
  return {_direction.x * _matrix.m[0][0] + _direction.y * _matrix.m[1][0] + _direction.z * _matrix.m[2][0],
          _direction.x * _matrix.m[0][1] + _direction.y * _matrix.m[1][1] + _direction.z * _matrix.m[2][1],
          _direction.x * _matrix.m[0][2] + _direction.y * _matrix.m[1][2] + _direction.z * _matrix.m[2][2]};
}

/// Take a matrix apart into a bone transform. False for a matrix that holds a value that is not a number,
/// or that flattens an axis to nothing: neither has a rotation to find. A mirrored matrix comes back with
/// a negative scale along X.
[[nodiscard]] bool FromMatrix(const DirectX::XMFLOAT4X4& _matrix, BoneTransform& _outTransform) noexcept;

} // namespace Neuron
