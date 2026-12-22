#include "pch.h"

#include "Camera.h"

using namespace DirectX;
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
  float depth; // 1 at the near plane, 0 at the far one: depth is reversed (ADR-040)
  float w;     // positive in front of the camera
};

// A world position through the matrix the shader uses, the way the shader uses it: a row vector on the left.
[[nodiscard]] ClipPoint XM_CALLCONV Project(const Neuron::Camera& _camera, FXMVECTOR _point)
{
  XMFLOAT4 clip;
  XMStoreFloat4(&clip, XMVector3Transform(_point, Neuron::ViewProjection(_camera, 16.0f / 9.0f)));
  return {clip.x / clip.w, clip.y / clip.w, clip.z / clip.w, clip.w};
}

// The point a camera sees `_meters` straight ahead of it.
[[nodiscard]] XMVECTOR XM_CALLCONV Ahead(const Neuron::Camera& _camera, float _meters)
{
  return XMVectorAdd(XMLoadFloat3(&_camera.positionMeters), XMVectorScale(Neuron::Forward(_camera), _meters));
}

} // namespace

TEST_CLASS(CameraTests)
{
public:
  TEST_METHOD(AnglesFollowTheWorldConventions)
  {
    // ADR-007: a yaw of zero faces +Z, a positive yaw turns right toward +X, a positive pitch looks up.
    Neuron::Camera camera;
    Assert::AreEqual(1.0f, XMVectorGetZ(Neuron::Forward(camera)), 1.0e-5f);
    Assert::AreEqual(1.0f, XMVectorGetX(Neuron::Right(camera)), 1.0e-5f);

    camera.yawRadians = QUARTER_TURN_RADIANS;
    Assert::AreEqual(1.0f, XMVectorGetX(Neuron::Forward(camera)), 1.0e-5f);
    Assert::AreEqual(-1.0f, XMVectorGetZ(Neuron::Right(camera)), 1.0e-5f);

    camera.pitchRadians = 0.5f;
    Assert::IsTrue(XMVectorGetY(Neuron::Forward(camera)) > 0.0f);
    Assert::AreEqual(1.0f, XMVectorGetX(XMVector3Length(Neuron::Forward(camera))), 1.0e-5f);
  }

  TEST_METHOD(WhatIsAheadLandsInTheMiddleOfThePicture)
  {
    Neuron::Camera camera;
    camera.positionMeters = {5.0f, 2.0f, -3.0f};
    camera.yawRadians = 0.7f;
    camera.pitchRadians = -0.3f;
    const ClipPoint ahead = Project(camera, Ahead(camera, 10.0f));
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
    const XMVECTOR ahead = Ahead(camera, 10.0f);
    Assert::IsTrue(Project(camera, XMVectorAdd(ahead, Neuron::Right(camera))).x > 0.0f);
    Assert::IsTrue(Project(camera, XMVectorAdd(ahead, g_XMIdentityR1)).y > 0.0f);
  }

  TEST_METHOD(DepthFallsFromOneAtTheNearPlaneToZeroAtTheFar)
  {
    const Neuron::Camera camera;
    Assert::AreEqual(1.0f, Project(camera, XMVectorSet(0.0f, 0.0f, camera.nearMeters, 0.0f)).depth, 1.0e-4f);
    Assert::AreEqual(0.0f, Project(camera, XMVectorSet(0.0f, 0.0f, camera.farMeters, 0.0f)).depth, 1.0e-6f);
    const ClipPoint close = Project(camera, XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f));
    const ClipPoint distant = Project(camera, XMVectorSet(0.0f, 0.0f, 200.0f, 0.0f));
    Assert::IsTrue(close.depth > distant.depth);
    Assert::IsTrue(Project(camera, XMVectorSet(0.0f, 0.0f, -5.0f, 0.0f)).w < 0.0f); // behind the camera
  }

  TEST_METHOD(TheFarLandIsInsideTheFarPlane)
  {
    // The sea of the far land ends six kilometers from the middle of the world (ADR-040).
    const Neuron::Camera camera;
    Assert::IsTrue(camera.farMeters >= 7000.0f);
  }

  TEST_METHOD(DepthTellsSurfacesApartFromArmsLengthToTheHorizon)
  {
    // With the far plane seven kilometers out, two faces this far apart at this distance still get
    // depths a float tells apart, and by a wide margin: a thousand of its steps or more. The old way
    // round, a centimeter at fifty meters was under a step.
    struct Pair
    {
      float atMeters;
      float apartMeters;
    };
    const Neuron::Camera camera;
    for (const Pair& pair : {Pair{1.0f, 0.01f}, Pair{50.0f, 0.01f}, Pair{500.0f, 0.1f}, Pair{2000.0f, 1.0f}, Pair{6000.0f, 5.0f}})
    {
      const float nearer = Project(camera, XMVectorSet(0.0f, 0.0f, pair.atMeters, 0.0f)).depth;
      const float farther = Project(camera, XMVectorSet(0.0f, 0.0f, pair.atMeters + pair.apartMeters, 0.0f)).depth;
      const float step = std::nextafter(nearer, 0.0f) - nearer;
      Assert::IsTrue((farther - nearer) / step > 1000.0f);
    }
  }

  TEST_METHOD(ThePictureIsMadeOfTheRaysThatTheSkyIsSeenAlong)
  {
    // The sky is drawn along these rays and the world through the matrix. A point on a ray has to land where
    // in the picture the ray is, or the sky slides over the hills when the camera turns.
    constexpr float ASPECT = 16.0f / 9.0f;
    const Neuron::Camera camera{.positionMeters = {3.0f, 20.0f, -7.0f}, .yawRadians = 2.1f, .pitchRadians = 0.35f};
    const Neuron::ViewRays rays = Neuron::ViewRaysOf(camera, ASPECT);
    const XMMATRIX viewProjection = Neuron::ViewProjection(camera, ASPECT);
    for (const XMFLOAT2 at : {XMFLOAT2{0.0f, 0.0f}, XMFLOAT2{1.0f, 1.0f}, XMFLOAT2{-1.0f, 0.4f}, XMFLOAT2{0.3f, -1.0f}})
    {
      const XMVECTOR ray = XMVectorAdd(XMVectorAdd(XMLoadFloat3(&rays.forward), XMVectorScale(XMLoadFloat3(&rays.right), at.x)),
                                       XMVectorScale(XMLoadFloat3(&rays.up), at.y));
      const XMVECTOR point = XMVectorAdd(XMLoadFloat3(&camera.positionMeters), XMVectorScale(ray, 40.0f));
      const XMVECTOR landed = XMVector3TransformCoord(point, viewProjection);
      Assert::AreEqual(at.x, XMVectorGetX(landed), 1.0e-3f);
      Assert::AreEqual(at.y, XMVectorGetY(landed), 1.0e-3f);
    }
  }

  TEST_METHOD(AFreeCameraFliesWhereItLooks)
  {
    Neuron::Camera camera;
    camera.pitchRadians = 0.4f;
    XMFLOAT3 forward;
    XMStoreFloat3(&forward, Neuron::Forward(camera));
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
