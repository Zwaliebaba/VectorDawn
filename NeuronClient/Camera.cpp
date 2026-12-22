#include "pch.h"

#include "Camera.h"

#include <algorithm>
#include <cmath>

namespace Neuron
{

DirectX::XMVECTOR XM_CALLCONV Forward(const Camera& _camera) noexcept
{
  const float level = std::cos(_camera.pitchRadians);
  return DirectX::XMVectorSet(std::sin(_camera.yawRadians) * level, std::sin(_camera.pitchRadians), std::cos(_camera.yawRadians) * level,
                              0.0f);
}

DirectX::XMVECTOR XM_CALLCONV Right(const Camera& _camera) noexcept
{
  return DirectX::XMVectorSet(std::cos(_camera.yawRadians), 0.0f, -std::sin(_camera.yawRadians), 0.0f);
}

void MoveFreeCamera(Camera& _camera, const FreeCameraInput& _input, float _seconds) noexcept
{
  _camera.yawRadians += _input.yawRadians;
  _camera.pitchRadians = std::clamp(_camera.pitchRadians + _input.pitchRadians, -CAMERA_PITCH_LIMIT_RADIANS, CAMERA_PITCH_LIMIT_RADIANS);

  const float meters = FREE_CAMERA_METERS_PER_SECOND * (_input.fast ? FREE_CAMERA_FAST_SCALE : 1.0f) * _seconds;
  const DirectX::XMVECTOR asked = DirectX::XMVectorAdd(
    DirectX::XMVectorAdd(DirectX::XMVectorScale(Forward(_camera), _input.forward), DirectX::XMVectorScale(Right(_camera), _input.right)),
    DirectX::XMVectorScale(DirectX::g_XMIdentityR1, _input.up));
  DirectX::XMStoreFloat3(&_camera.positionMeters,
                         DirectX::XMVectorAdd(DirectX::XMLoadFloat3(&_camera.positionMeters), DirectX::XMVectorScale(asked, meters)));
}

DirectX::XMMATRIX XM_CALLCONV ViewProjection(const Camera& _camera, float _aspect) noexcept
{
  const DirectX::XMMATRIX view =
    DirectX::XMMatrixLookToLH(DirectX::XMLoadFloat3(&_camera.positionMeters), Forward(_camera), DirectX::g_XMIdentityR1);
  const DirectX::XMMATRIX projection =
    DirectX::XMMatrixPerspectiveFovLH(_camera.verticalFovRadians, _aspect, _camera.nearMeters, _camera.farMeters);
  return DirectX::XMMatrixMultiply(view, projection);
}

} // namespace Neuron
