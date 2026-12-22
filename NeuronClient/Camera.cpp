#include "pch.h"

#include "Camera.h"

#include <algorithm>
#include <cmath>

using namespace DirectX;

namespace Neuron
{

XMVECTOR XM_CALLCONV Forward(const Camera& _camera) noexcept
{
  const float level = std::cos(_camera.pitchRadians);
  return XMVectorSet(std::sin(_camera.yawRadians) * level, std::sin(_camera.pitchRadians), std::cos(_camera.yawRadians) * level, 0.0f);
}

XMVECTOR XM_CALLCONV Right(const Camera& _camera) noexcept
{
  return XMVectorSet(std::cos(_camera.yawRadians), 0.0f, -std::sin(_camera.yawRadians), 0.0f);
}

void MoveFreeCamera(Camera& _camera, const FreeCameraInput& _input, float _seconds) noexcept
{
  _camera.yawRadians += _input.yawRadians;
  _camera.pitchRadians = std::clamp(_camera.pitchRadians + _input.pitchRadians, -CAMERA_PITCH_LIMIT_RADIANS, CAMERA_PITCH_LIMIT_RADIANS);

  const float meters = FREE_CAMERA_METERS_PER_SECOND * (_input.fast ? FREE_CAMERA_FAST_SCALE : 1.0f) * _seconds;
  const XMVECTOR asked =
    XMVectorAdd(XMVectorAdd(XMVectorScale(Forward(_camera), _input.forward), XMVectorScale(Right(_camera), _input.right)),
                XMVectorScale(g_XMIdentityR1, _input.up));
  XMStoreFloat3(&_camera.positionMeters, XMVectorAdd(XMLoadFloat3(&_camera.positionMeters), XMVectorScale(asked, meters)));
}

XMMATRIX XM_CALLCONV ViewProjection(const Camera& _camera, float _aspect) noexcept
{
  const XMMATRIX view = XMMatrixLookToLH(XMLoadFloat3(&_camera.positionMeters), Forward(_camera), g_XMIdentityR1);
  // The two planes change places, and that is all of reversed depth on this side: the near plane lands on
  // one and the far plane on zero. A float has most of its steps near zero, and a projection spends most of
  // the depth range near the camera; turned around, the two even out (ADR-040).
  const XMMATRIX projection = XMMatrixPerspectiveFovLH(_camera.verticalFovRadians, _aspect, _camera.farMeters, _camera.nearMeters);
  return XMMatrixMultiply(view, projection);
}

ViewRays ViewRaysOf(const Camera& _camera, float _aspect) noexcept
{
  const float halfHeight = std::tan(_camera.verticalFovRadians * 0.5f);
  const XMVECTOR forward = Forward(_camera);
  const XMVECTOR right = Right(_camera);
  ViewRays rays;
  XMStoreFloat3(&rays.forward, forward);
  XMStoreFloat3(&rays.right, XMVectorScale(right, halfHeight * _aspect));
  XMStoreFloat3(&rays.up, XMVectorScale(XMVector3Cross(forward, right), halfHeight));
  return rays;
}

} // namespace Neuron
