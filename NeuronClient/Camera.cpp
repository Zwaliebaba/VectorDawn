#include "pch.h"

#include "Camera.h"

#include <algorithm>
#include <cmath>

namespace Neuron
{

Vec3 Forward(const Camera& _camera) noexcept
{
  const float level = std::cos(_camera.pitchRadians);
  return {std::sin(_camera.yawRadians) * level, std::sin(_camera.pitchRadians), std::cos(_camera.yawRadians) * level};
}

Vec3 Right(const Camera& _camera) noexcept
{
  return {std::cos(_camera.yawRadians), 0.0f, -std::sin(_camera.yawRadians)};
}

void MoveFreeCamera(Camera& _camera, const FreeCameraInput& _input, float _seconds) noexcept
{
  _camera.yawRadians += _input.yawRadians;
  _camera.pitchRadians = std::clamp(_camera.pitchRadians + _input.pitchRadians, -CAMERA_PITCH_LIMIT_RADIANS, CAMERA_PITCH_LIMIT_RADIANS);

  const float meters = FREE_CAMERA_METERS_PER_SECOND * (_input.fast ? FREE_CAMERA_FAST_SCALE : 1.0f) * _seconds;
  const Vec3 up{0.0f, 1.0f, 0.0f};
  _camera.positionMeters =
    _camera.positionMeters + (Forward(_camera) * _input.forward + Right(_camera) * _input.right + up * _input.up) * meters;
}

DirectX::XMFLOAT4X4 ViewProjection(const Camera& _camera, float _aspect) noexcept
{
  const Vec3 forward = Forward(_camera);
  const DirectX::XMMATRIX view =
    DirectX::XMMatrixLookToLH(DirectX::XMVectorSet(_camera.positionMeters.x, _camera.positionMeters.y, _camera.positionMeters.z, 1.0f),
                              DirectX::XMVectorSet(forward.x, forward.y, forward.z, 0.0f), DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f));
  const DirectX::XMMATRIX projection =
    DirectX::XMMatrixPerspectiveFovLH(_camera.verticalFovRadians, _aspect, _camera.nearMeters, _camera.farMeters);

  DirectX::XMFLOAT4X4 viewProjection{};
  DirectX::XMStoreFloat4x4(&viewProjection, DirectX::XMMatrixMultiply(view, projection));
  return viewProjection;
}

} // namespace Neuron
