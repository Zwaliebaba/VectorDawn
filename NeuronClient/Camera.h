#pragma once

#include <DirectXMath.h>

namespace Neuron
{

/// Where the picture is taken from. Angles follow ADR-007: a yaw of zero faces +Z and a positive yaw
/// turns right toward +X; a positive pitch looks up.
struct Camera
{
  DirectX::XMFLOAT3 positionMeters{};
  float yawRadians = 0.0f;
  float pitchRadians = 0.0f;
  float verticalFovRadians = 1.0f; // about 57 degrees
  float nearMeters = 0.1f;
  // Far enough for the land that is only looked at (ADR-040). Depth runs backward, from one at the near
  // plane to zero at the far one, which is what lets a far plane this distant stand behind a near one this close.
  float farMeters = 7000.0f;
};

/// What a free camera is asked to do in one frame.
struct FreeCameraInput
{
  float forward = 0.0f;    // -1 to 1, along the view direction
  float right = 0.0f;      // -1 to 1, level
  float up = 0.0f;         // -1 to 1, along +Y
  float yawRadians = 0.0f; // how far to turn
  float pitchRadians = 0.0f;
  bool fast = false;
};

inline constexpr float FREE_CAMERA_METERS_PER_SECOND = 12.0f;
inline constexpr float FREE_CAMERA_FAST_SCALE = 5.0f;
/// A camera that looks straight up or down has no level right, so the pitch stops short of it.
inline constexpr float CAMERA_PITCH_LIMIT_RADIANS = 1.55f;

/// The direction the camera looks in, at length one.
[[nodiscard]] DirectX::XMVECTOR XM_CALLCONV Forward(const Camera& _camera) noexcept;

/// The camera's right, level with the ground, at length one.
[[nodiscard]] DirectX::XMVECTOR XM_CALLCONV Right(const Camera& _camera) noexcept;

/// Turn and fly a camera that nothing holds: it goes where it looks and passes through everything.
void MoveFreeCamera(Camera& _camera, const FreeCameraInput& _input, float _seconds) noexcept;

/// The matrix that takes a world position, as a row vector, to clip space. `_aspect` is width over height.
[[nodiscard]] DirectX::XMMATRIX XM_CALLCONV ViewProjection(const Camera& _camera, float _aspect) noexcept;

/// The directions a picture is made of. The point of the picture at (x, y), each from -1 to 1 and up being
/// positive, is seen along `forward + right * x + up * y`.
struct ViewRays
{
  DirectX::XMFLOAT3 forward{}; // length one
  DirectX::XMFLOAT3 right{};   // to the right edge of the picture, one meter ahead
  DirectX::XMFLOAT3 up{};      // and to its upper edge
};

[[nodiscard]] ViewRays ViewRaysOf(const Camera& _camera, float _aspect) noexcept;

} // namespace Neuron
