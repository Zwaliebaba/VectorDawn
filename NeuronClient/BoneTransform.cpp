#include "pch.h"

#include "BoneTransform.h"

namespace Neuron
{

namespace
{

constexpr float SMALLEST_SCALE = 1.0e-6f;

} // namespace

bool FromMatrix(const DirectX::XMFLOAT4X4& _matrix, BoneTransform& _outTransform) noexcept
{
  for (const auto& row : _matrix.m)
  {
    for (const float value : row)
    {
      if (!std::isfinite(value))
      {
        return false;
      }
    }
  }

  // The three rows are the bone's axes, each as long as the scale along it.
  Vec3 axes[3] = {{_matrix.m[0][0], _matrix.m[0][1], _matrix.m[0][2]},
                  {_matrix.m[1][0], _matrix.m[1][1], _matrix.m[1][2]},
                  {_matrix.m[2][0], _matrix.m[2][1], _matrix.m[2][2]}};
  float scales[3] = {};
  for (int axis = 0; axis < 3; ++axis)
  {
    scales[axis] = Length(axes[axis]);
    if (!(scales[axis] > SMALLEST_SCALE))
    {
      return false;
    }
    axes[axis] = axes[axis] * (1.0f / scales[axis]);
  }
  // Axes that run the wrong way round are a mirror. It is folded into the scale along X, which leaves a turn.
  if (Dot(Cross(axes[0], axes[1]), axes[2]) < 0.0f)
  {
    scales[0] = -scales[0];
    axes[0] = axes[0] * -1.0f;
  }

  // The rotation whose matrix has these axes as rows, by the largest of the four candidates so that the
  // division is never by something small.
  const float m00 = axes[0].x;
  const float m11 = axes[1].y;
  const float m22 = axes[2].z;
  Quaternion rotation;
  const float trace = m00 + m11 + m22;
  if (trace > 0.0f)
  {
    const float root = 2.0f * std::sqrt(trace + 1.0f);
    rotation = {(axes[1].z - axes[2].y) / root, (axes[2].x - axes[0].z) / root, (axes[0].y - axes[1].x) / root, 0.25f * root};
  }
  else if (m00 > m11 && m00 > m22)
  {
    const float root = 2.0f * std::sqrt(1.0f + m00 - m11 - m22);
    rotation = {0.25f * root, (axes[1].x + axes[0].y) / root, (axes[2].x + axes[0].z) / root, (axes[1].z - axes[2].y) / root};
  }
  else if (m11 > m22)
  {
    const float root = 2.0f * std::sqrt(1.0f + m11 - m00 - m22);
    rotation = {(axes[1].x + axes[0].y) / root, 0.25f * root, (axes[2].y + axes[1].z) / root, (axes[2].x - axes[0].z) / root};
  }
  else
  {
    const float root = 2.0f * std::sqrt(1.0f + m22 - m00 - m11);
    rotation = {(axes[2].x + axes[0].z) / root, (axes[2].y + axes[1].z) / root, 0.25f * root, (axes[0].y - axes[1].x) / root};
  }

  _outTransform = {.translation = {_matrix.m[3][0], _matrix.m[3][1], _matrix.m[3][2]},
                   .rotation = NormalizeRotation(rotation),
                   .scale = {scales[0], scales[1], scales[2]}};
  return true;
}

} // namespace Neuron
