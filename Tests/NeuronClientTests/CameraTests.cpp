#include "pch.h"

#include "Camera.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace NeuronClientTests
{

namespace
{

constexpr float QUARTER_TURN_RADIANS = 1.57079633f;

struct ClipPoint
{
  float x;     // -1 at the left edge of the picture, 1 at the right
  float y;     // -1 at the bottom, 1 at the top
  float depth; // 0 at the near plane, 1 at the far one
  float w;     // positive in front of the camera
};

// A world position through the matrix the shader uses, the way the shader uses it: a row vector on the left.
[[nodiscard]] ClipPoint Project(const Neuron::Camera& _camera, const Neuron::Vec3& _point)
{
  const DirectX::XMFLOAT4X4 matrix = Neuron::ViewProjection(_camera, 16.0f / 9.0f);
  const float x = _point.x * matrix.m[0][0] + _point.y * matrix.m[1][0] + _point.z * matrix.m[2][0] + matrix.m[3][0];
  const float y = _point.x * matrix.m[0][1] + _point.y * matrix.m[1][1] + _point.z * matrix.m[2][1] + matrix.m[3][1];
  const float z = _point.x * matrix.m[0][2] + _point.y * matrix.m[1][2] + _point.z * matrix.m[2][2] + matrix.m[3][2];
  const float w = _point.x * matrix.m[0][3] + _point.y * matrix.m[1][3] + _point.z * matrix.m[2][3] + matrix.m[3][3];
  return {x / w, y / w, z / w, w};
}

} // namespace

TEST_CLASS(CameraTests)
{
public:
  TEST_METHOD(AnglesFollowTheWorldConventions)
  {
    // ADR-007: a yaw of zero faces +Z, a positive yaw turns right toward +X, a positive pitch looks up.
    Neuron::Camera camera;
    Assert::AreEqual(1.0f, Neuron::Forward(camera).z, 1.0e-5f);
    Assert::AreEqual(1.0f, Neuron::Right(camera).x, 1.0e-5f);

    camera.yawRadians = QUARTER_TURN_RADIANS;
    Assert::AreEqual(1.0f, Neuron::Forward(camera).x, 1.0e-5f);
    Assert::AreEqual(-1.0f, Neuron::Right(camera).z, 1.0e-5f);

    camera.pitchRadians = 0.5f;
    Assert::IsTrue(Neuron::Forward(camera).y > 0.0f);
    Assert::AreEqual(1.0f, Neuron::Length(Neuron::Forward(camera)), 1.0e-5f);
  }

  TEST_METHOD(WhatIsAheadLandsInTheMiddleOfThePicture)
  {
    Neuron::Camera camera;
    camera.positionMeters = {5.0f, 2.0f, -3.0f};
    camera.yawRadians = 0.7f;
    camera.pitchRadians = -0.3f;
    const ClipPoint ahead = Project(camera, camera.positionMeters + Neuron::Forward(camera) * 10.0f);
    Assert::AreEqual(0.0f, ahead.x, 1.0e-4f);
    Assert::AreEqual(0.0f, ahead.y, 1.0e-4f);
    Assert::IsTrue(ahead.w > 0.0f);
    Assert::IsTrue(ahead.depth > 0.0f && ahead.depth < 1.0f);
  }

  TEST_METHOD(RightIsRightAndUpIsUp)
  {
    // A left-handed world drawn mirrored would pass every other test here.
    Neuron::Camera camera;
    camera.yawRadians = 0.7f;
    const Neuron::Vec3 ahead = camera.positionMeters + Neuron::Forward(camera) * 10.0f;
    Assert::IsTrue(Project(camera, ahead + Neuron::Right(camera)).x > 0.0f);
    Assert::IsTrue(Project(camera, ahead + Neuron::Vec3{0.0f, 1.0f, 0.0f}).y > 0.0f);
  }

  TEST_METHOD(DepthGrowsWithDistance)
  {
    const Neuron::Camera camera;
    const ClipPoint close = Project(camera, {0.0f, 0.0f, 1.0f});
    const ClipPoint distant = Project(camera, {0.0f, 0.0f, 200.0f});
    Assert::IsTrue(close.depth < distant.depth);
    Assert::IsTrue(Project(camera, {0.0f, 0.0f, -5.0f}).w < 0.0f); // behind the camera
  }

  TEST_METHOD(AFreeCameraFliesWhereItLooks)
  {
    Neuron::Camera camera;
    camera.pitchRadians = 0.4f;
    const Neuron::Vec3 forward = Neuron::Forward(camera);
    Neuron::MoveFreeCamera(camera, {.forward = 1.0f}, 2.0f);
    const float meters = Neuron::FREE_CAMERA_METERS_PER_SECOND * 2.0f;
    Assert::AreEqual(forward.y * meters, camera.positionMeters.y, 1.0e-3f);
    Assert::AreEqual(forward.z * meters, camera.positionMeters.z, 1.0e-3f);

    Neuron::Camera fast;
    Neuron::MoveFreeCamera(fast, {.right = 1.0f, .fast = true}, 1.0f);
    Assert::AreEqual(Neuron::FREE_CAMERA_METERS_PER_SECOND * Neuron::FREE_CAMERA_FAST_SCALE, fast.positionMeters.x, 1.0e-3f);
  }

  TEST_METHOD(AFreeCameraCannotLookPastStraightUp)
  {
    Neuron::Camera camera;
    Neuron::MoveFreeCamera(camera, {.pitchRadians = 9.0f}, 0.0f);
    Assert::AreEqual(Neuron::CAMERA_PITCH_LIMIT_RADIANS, camera.pitchRadians, 1.0e-6f);
    Neuron::MoveFreeCamera(camera, {.pitchRadians = -19.0f}, 0.0f);
    Assert::AreEqual(-Neuron::CAMERA_PITCH_LIMIT_RADIANS, camera.pitchRadians, 1.0e-6f);
  }
};

} // namespace NeuronClientTests
