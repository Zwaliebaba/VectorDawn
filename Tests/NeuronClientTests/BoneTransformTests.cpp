#include "pch.h"

#include "BoneTransform.h"

#include <cmath>
#include <limits>

using namespace DirectX;
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace NeuronClientTests
{

namespace
{

constexpr float QUARTER_TURN_RADIANS = 1.57079633f;

void XM_CALLCONV AssertNear(FXMVECTOR _expected, FXMVECTOR _actual, float _tolerance = 1.0e-5f)
{
  Assert::AreEqual(XMVectorGetX(_expected), XMVectorGetX(_actual), _tolerance);
  Assert::AreEqual(XMVectorGetY(_expected), XMVectorGetY(_actual), _tolerance);
  Assert::AreEqual(XMVectorGetZ(_expected), XMVectorGetZ(_actual), _tolerance);
}

[[nodiscard]] XMVECTOR XM_CALLCONV AxisAngle(float _x, float _y, float _z, float _radians)
{
  return XMQuaternionRotationAxis(XMVectorSet(_x, _y, _z, 0.0f), _radians);
}

[[nodiscard]] Neuron::BoneTransform XM_CALLCONV Turned(FXMVECTOR _rotation)
{
  Neuron::BoneTransform transform;
  XMStoreFloat4(&transform.rotation, _rotation);
  return transform;
}

const XMVECTORF32 FORWARD = {{{0.0f, 0.0f, 1.0f, 0.0f}}};

} // namespace

TEST_CLASS(BoneTransformTests)
{
public:
  TEST_METHOD(AnglesFollowTheWorldConventions)
  {
    // ADR-007: a positive yaw turns what faces +Z toward +X, and a positive pitch lifts it.
    AssertNear(XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f), XMVector3Rotate(FORWARD, Neuron::YawRotation(QUARTER_TURN_RADIANS)));
    AssertNear(XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f), XMVector3Rotate(FORWARD, Neuron::PitchRotation(QUARTER_TURN_RADIANS)));
    Assert::IsTrue(XMVectorGetY(XMVector3Rotate(FORWARD, Neuron::PitchRotation(-0.3f))) < 0.0f);
  }

  TEST_METHOD(AProductOfTurnsDoesTheFirstOneFirst)
  {
    // The order the animator relies on: XMQuaternionMultiply(first, then).
    const XMVECTOR first = AxisAngle(1.0f, 2.0f, 0.5f, 0.9f);
    const XMVECTOR then = AxisAngle(-0.3f, 0.2f, 1.0f, -1.7f);
    const XMVECTOR vector = XMVectorSet(0.3f, -1.2f, 2.0f, 0.0f);
    AssertNear(XMVector3Rotate(XMVector3Rotate(vector, first), then), XMVector3Rotate(vector, XMQuaternionMultiply(first, then)));
    AssertNear(vector, XMVector3Rotate(vector, XMQuaternionMultiply(first, XMQuaternionConjugate(first))));
  }

  TEST_METHOD(AMatrixScalesThenTurnsThenMoves)
  {
    Neuron::BoneTransform transform = Turned(Neuron::YawRotation(QUARTER_TURN_RADIANS));
    transform.translation = {5.0f, 6.0f, 7.0f};
    transform.scale = {2.0f, 1.0f, 3.0f};
    const XMMATRIX matrix = Neuron::ToMatrix(transform);
    // (0, 0, 1) is stretched to three long, turned from +Z to +X, and then moved.
    AssertNear(XMVectorSet(8.0f, 6.0f, 7.0f, 0.0f), XMVector3Transform(FORWARD, matrix));
    AssertNear(XMVectorSet(3.0f, 0.0f, 0.0f, 0.0f), XMVector3TransformNormal(FORWARD, matrix));
  }

  TEST_METHOD(AProductOfMatricesDoesTheFirstOneFirst)
  {
    const XMMATRIX turn = Neuron::ToMatrix(Turned(Neuron::YawRotation(QUARTER_TURN_RADIANS)));
    const XMMATRIX move = Neuron::ToMatrix({.translation = {0.0f, 0.0f, 10.0f}});
    AssertNear(XMVectorSet(1.0f, 0.0f, 10.0f, 0.0f), XMVector3Transform(FORWARD, XMMatrixMultiply(turn, move)));
    AssertNear(XMVectorSet(11.0f, 0.0f, 0.0f, 0.0f), XMVector3Transform(FORWARD, XMMatrixMultiply(move, turn)));

    // And the matrix of two turns in a row is the two matrices in a row.
    const XMVECTOR first = AxisAngle(1.0f, 0.0f, 1.0f, 0.7f);
    const XMVECTOR then = AxisAngle(0.0f, 1.0f, 0.2f, 2.1f);
    const XMMATRIX together = Neuron::ToMatrix(Turned(XMQuaternionMultiply(first, then)));
    const XMMATRIX inARow = XMMatrixMultiply(Neuron::ToMatrix(Turned(first)), Neuron::ToMatrix(Turned(then)));
    const XMVECTOR vector = XMVectorSet(0.4f, 0.5f, -0.6f, 0.0f);
    AssertNear(XMVector3Transform(vector, inARow), XMVector3Transform(vector, together));
  }

  TEST_METHOD(AMatrixComesApartIntoWhatMadeIt)
  {
    // One case for each way the rotation is found: a small turn, and half turns about each axis.
    const XMFLOAT4 turns[] = {{1.0f, 2.0f, 3.0f, 0.4f}, {1.0f, 0.1f, 0.1f, 3.1f}, {0.1f, 1.0f, 0.1f, 3.1f}, {0.1f, 0.1f, 1.0f, 3.1f}};
    for (const XMFLOAT4& turn : turns)
    {
      Neuron::BoneTransform made = Turned(AxisAngle(turn.x, turn.y, turn.z, turn.w));
      made.translation = {1.0f, -2.0f, 3.0f};
      made.scale = {1.0f, 2.0f, 0.5f};
      Neuron::BoneTransform found;
      Assert::IsTrue(Neuron::FromMatrix(Neuron::ToMatrix(made), found));
      AssertNear(XMLoadFloat3(&made.translation), XMLoadFloat3(&found.translation));
      AssertNear(XMLoadFloat3(&made.scale), XMLoadFloat3(&found.scale));
      for (const XMVECTORF32& axis : {g_XMIdentityR0, g_XMIdentityR1, g_XMIdentityR2})
      {
        AssertNear(XMVector3Rotate(axis, XMLoadFloat4(&made.rotation)), XMVector3Rotate(axis, XMLoadFloat4(&found.rotation)), 1.0e-4f);
      }
    }
  }

  TEST_METHOD(AMirrorComesApartAsANegativeScale)
  {
    XMMATRIX mirrored = Neuron::ToMatrix(Turned(AxisAngle(0.0f, 1.0f, 0.0f, 0.5f)));
    mirrored.r[0] = XMVectorNegate(mirrored.r[0]);
    Neuron::BoneTransform found;
    Assert::IsTrue(Neuron::FromMatrix(mirrored, found));
    Assert::AreEqual(-1.0f, found.scale.x, 1.0e-5f);
    const XMVECTOR point = XMVectorSet(0.3f, 0.4f, 0.5f, 0.0f);
    AssertNear(XMVector3Transform(point, mirrored), XMVector3Transform(point, Neuron::ToMatrix(found)));
  }

  TEST_METHOD(AMatrixWithoutARotationIsRefused)
  {
    Neuron::BoneTransform found;
    XMFLOAT4X4 flat = Neuron::IDENTITY_MATRIX;
    flat.m[1][1] = 0.0f;
    Assert::IsFalse(Neuron::FromMatrix(XMLoadFloat4x4(&flat), found));

    XMFLOAT4X4 notANumber = Neuron::IDENTITY_MATRIX;
    notANumber.m[3][0] = std::numeric_limits<float>::quiet_NaN();
    Assert::IsFalse(Neuron::FromMatrix(XMLoadFloat4x4(&notANumber), found));
    notANumber.m[3][0] = std::numeric_limits<float>::infinity();
    Assert::IsFalse(Neuron::FromMatrix(XMLoadFloat4x4(&notANumber), found));
  }

  TEST_METHOD(ABlendGoesTheShortWayRound)
  {
    const Neuron::BoneTransform from = Turned(Neuron::YawRotation(0.2f));
    const XMVECTOR to = Neuron::YawRotation(1.0f);
    // The same turn written as its negative: the blend must not go the long way to reach it.
    const Neuron::BoneTransform toNegated = Turned(XMVectorNegate(to));
    const auto facing = [](const Neuron::BoneTransform& _from, const Neuron::BoneTransform& _to, float _amount)
    {
      const Neuron::BoneTransform blended = Neuron::Blend(_from, _to, _amount);
      return XMVector3Rotate(FORWARD, XMLoadFloat4(&blended.rotation));
    };
    AssertNear(XMVector3Rotate(FORWARD, Neuron::YawRotation(0.2f)), facing(from, toNegated, 0.0f));
    AssertNear(XMVector3Rotate(FORWARD, to), facing(from, toNegated, 1.0f));
    AssertNear(XMVector3Rotate(FORWARD, Neuron::YawRotation(0.6f)), facing(from, toNegated, 0.5f));
    // Two turns that are the same blend without dividing by nothing.
    AssertNear(XMVector3Rotate(FORWARD, Neuron::YawRotation(0.2f)), facing(from, from, 0.5f));
  }

  TEST_METHOD(ABoneBlendsPartByPart)
  {
    const Neuron::BoneTransform from{.translation = {0.0f, 1.0f, 0.0f}};
    Neuron::BoneTransform to = Turned(Neuron::YawRotation(1.0f));
    to.translation = {2.0f, 1.0f, 4.0f};
    to.scale = {3.0f, 3.0f, 3.0f};
    const Neuron::BoneTransform middle = Neuron::Blend(from, to, 0.5f);
    AssertNear(XMVectorSet(1.0f, 1.0f, 2.0f, 0.0f), XMLoadFloat3(&middle.translation));
    AssertNear(XMVectorSet(2.0f, 2.0f, 2.0f, 0.0f), XMLoadFloat3(&middle.scale));
    AssertNear(XMVector3Rotate(FORWARD, Neuron::YawRotation(0.5f)), XMVector3Rotate(FORWARD, XMLoadFloat4(&middle.rotation)));
  }

  TEST_METHOD(AnEaseStartsAndEndsAtRest)
  {
    Assert::AreEqual(0.0f, Neuron::SmoothStep(-1.0f), 0.0f);
    Assert::AreEqual(0.0f, Neuron::SmoothStep(0.0f), 0.0f);
    Assert::AreEqual(0.5f, Neuron::SmoothStep(0.5f), 1.0e-6f);
    Assert::AreEqual(1.0f, Neuron::SmoothStep(1.0f), 0.0f);
    Assert::AreEqual(1.0f, Neuron::SmoothStep(7.0f), 0.0f);
    Assert::IsTrue(Neuron::SmoothStep(0.01f) < 0.001f);
    Assert::IsTrue(Neuron::SmoothStep(0.99f) > 0.999f);
  }
};

} // namespace NeuronClientTests
