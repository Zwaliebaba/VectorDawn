#pragma once

#include <DirectXMath.h>

#include <algorithm>

namespace Neuron
{

// The math of a skeleton (ADR-019) is DirectXMath's own (ADR-024): a rotation is a quaternion in an
// `XMVECTOR`, turned by `XMVector3Rotate` and joined by `XMQuaternionMultiply`, and a matrix is an
// `XMMATRIX` used the way the shaders use it: a point is a row vector on the left, `point * matrix`, and
// the translation is the fourth row. A pose is kept as translation, rotation and scale rather than as
// matrices, because two poses blend bone by bone in that form and do not as matrices.

/// Where a bone is in its parent: scaled, then turned, then moved. This is how a pose is stored; load
/// its fields to work with them.
struct BoneTransform
{
  DirectX::XMFLOAT3 translation{};
  DirectX::XMFLOAT4 rotation{0.0f, 0.0f, 0.0f, 1.0f}; // a quaternion at length one
  DirectX::XMFLOAT3 scale{1.0f, 1.0f, 1.0f};
};

inline constexpr DirectX::XMFLOAT4X4 IDENTITY_MATRIX{1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
                                                     0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f};

/// The turn that pitches a body facing +Z: a positive angle lifts what points forward (ADR-007).
[[nodiscard]] inline DirectX::XMVECTOR XM_CALLCONV PitchRotation(float _pitchRadians) noexcept
{
  return DirectX::XMQuaternionRotationNormal(DirectX::g_XMIdentityR0, -_pitchRadians);
}

/// The turn that yaws a body facing +Z: a positive angle turns it right, toward +X (ADR-007).
[[nodiscard]] inline DirectX::XMVECTOR XM_CALLCONV YawRotation(float _yawRadians) noexcept
{
  return DirectX::XMQuaternionRotationNormal(DirectX::g_XMIdentityR1, _yawRadians);
}

/// Part of the way from one bone transform to another, the rotation along the shorter arc. `_amount` runs from 0 to 1.
[[nodiscard]] inline BoneTransform Blend(const BoneTransform& _from, const BoneTransform& _to, float _amount) noexcept
{
  BoneTransform blended;
  DirectX::XMStoreFloat3(&blended.translation, DirectX::XMVectorLerp(DirectX::XMLoadFloat3(&_from.translation),
                                                                     DirectX::XMLoadFloat3(&_to.translation), _amount));
  DirectX::XMStoreFloat4(&blended.rotation, DirectX::XMQuaternionNormalize(DirectX::XMQuaternionSlerp(
                                              DirectX::XMLoadFloat4(&_from.rotation), DirectX::XMLoadFloat4(&_to.rotation), _amount)));
  DirectX::XMStoreFloat3(&blended.scale,
                         DirectX::XMVectorLerp(DirectX::XMLoadFloat3(&_from.scale), DirectX::XMLoadFloat3(&_to.scale), _amount));
  return blended;
}

/// A value eased from 0 to 1: it starts and ends without speed, so a blend driven by it has no kink at either end.
[[nodiscard]] constexpr float SmoothStep(float _amount) noexcept
{
  const float clamped = std::clamp(_amount, 0.0f, 1.0f);
  return clamped * clamped * (3.0f - 2.0f * clamped);
}

/// The matrix that does what a bone transform says.
[[nodiscard]] inline DirectX::XMMATRIX XM_CALLCONV ToMatrix(const BoneTransform& _transform) noexcept
{
  return DirectX::XMMatrixAffineTransformation(DirectX::XMLoadFloat3(&_transform.scale), DirectX::XMVectorZero(),
                                               DirectX::XMLoadFloat4(&_transform.rotation), DirectX::XMLoadFloat3(&_transform.translation));
}

/// Take a matrix apart into a bone transform. False for a matrix that holds a value that is not a number,
/// or that flattens an axis to nothing: neither has a rotation to find. A mirrored matrix comes back with
/// a negative scale along X.
[[nodiscard]] bool XM_CALLCONV FromMatrix(DirectX::FXMMATRIX _matrix, BoneTransform& _outTransform) noexcept;

} // namespace Neuron
