#include "pch.h"

#include "BoneTransform.h"

#include <cmath>
#include <limits>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace NeuronClientTests
{

namespace
{

constexpr float QUARTER_TURN_RADIANS = 1.57079633f;

void AssertNear(const Neuron::Vec3& _expected, const Neuron::Vec3& _actual, float _tolerance = 1.0e-5f)
{
  Assert::AreEqual(_expected.x, _actual.x, _tolerance);
  Assert::AreEqual(_expected.y, _actual.y, _tolerance);
  Assert::AreEqual(_expected.z, _actual.z, _tolerance);
}

// A turn about an axis by the right-hand rule, for building cases.
[[nodiscard]] Neuron::Quaternion AxisAngle(const Neuron::Vec3& _axis, float _radians)
{
  const Neuron::Vec3 unit = Neuron::Normalize(_axis);
  const float sine = std::sin(_radians * 0.5f);
  return {unit.x * sine, unit.y * sine, unit.z * sine, std::cos(_radians * 0.5f)};
}

} // namespace

TEST_CLASS(BoneTransformTests)
{
public:
  TEST_METHOD(AnglesFollowTheWorldConventions)
  {
    // ADR-007: a positive yaw turns what faces +Z toward +X, and a positive pitch lifts it.
    AssertNear({1.0f, 0.0f, 0.0f}, Neuron::Rotate(Neuron::YawRotation(QUARTER_TURN_RADIANS), {0.0f, 0.0f, 1.0f}));
    AssertNear({0.0f, 1.0f, 0.0f}, Neuron::Rotate(Neuron::PitchRotation(QUARTER_TURN_RADIANS), {0.0f, 0.0f, 1.0f}));
    Assert::IsTrue(Neuron::Rotate(Neuron::PitchRotation(-0.3f), {0.0f, 0.0f, 1.0f}).y < 0.0f);
  }

  TEST_METHOD(ConcatenateDoesTheFirstTurnFirst)
  {
    const Neuron::Quaternion first = AxisAngle({1.0f, 2.0f, 0.5f}, 0.9f);
    const Neuron::Quaternion then = AxisAngle({-0.3f, 0.2f, 1.0f}, -1.7f);
    const Neuron::Vec3 vector{0.3f, -1.2f, 2.0f};
    AssertNear(Neuron::Rotate(then, Neuron::Rotate(first, vector)), Neuron::Rotate(Neuron::Concatenate(first, then), vector));
    AssertNear(vector, Neuron::Rotate(Neuron::Concatenate(first, Neuron::Conjugate(first)), vector));
  }

  TEST_METHOD(AMatrixScalesThenTurnsThenMoves)
  {
    const Neuron::BoneTransform transform{
      .translation = {5.0f, 6.0f, 7.0f}, .rotation = Neuron::YawRotation(QUARTER_TURN_RADIANS), .scale = {2.0f, 1.0f, 3.0f}};
    const DirectX::XMFLOAT4X4 matrix = Neuron::ToMatrix(transform);
    // (0, 0, 1) is stretched to three long, turned from +Z to +X, and then moved.
    AssertNear({8.0f, 6.0f, 7.0f}, Neuron::TransformPoint({0.0f, 0.0f, 1.0f}, matrix));
    AssertNear({3.0f, 0.0f, 0.0f}, Neuron::TransformDirection({0.0f, 0.0f, 1.0f}, matrix));
  }

  TEST_METHOD(ConcatenatedMatricesDoTheFirstOneFirst)
  {
    const DirectX::XMFLOAT4X4 turn = Neuron::ToMatrix({.rotation = Neuron::YawRotation(QUARTER_TURN_RADIANS)});
    const DirectX::XMFLOAT4X4 move = Neuron::ToMatrix({.translation = {0.0f, 0.0f, 10.0f}});
    AssertNear({1.0f, 0.0f, 10.0f}, Neuron::TransformPoint({0.0f, 0.0f, 1.0f}, Neuron::Concatenate(turn, move)));
    AssertNear({11.0f, 0.0f, 0.0f}, Neuron::TransformPoint({0.0f, 0.0f, 1.0f}, Neuron::Concatenate(move, turn)));

    // And the matrix of two turns in a row is the two matrices in a row.
    const Neuron::Quaternion first = AxisAngle({1.0f, 0.0f, 1.0f}, 0.7f);
    const Neuron::Quaternion then = AxisAngle({0.0f, 1.0f, 0.2f}, 2.1f);
    const DirectX::XMFLOAT4X4 together = Neuron::ToMatrix({.rotation = Neuron::Concatenate(first, then)});
    const DirectX::XMFLOAT4X4 inARow = Neuron::Concatenate(Neuron::ToMatrix({.rotation = first}), Neuron::ToMatrix({.rotation = then}));
    const Neuron::Vec3 vector{0.4f, 0.5f, -0.6f};
    AssertNear(Neuron::TransformPoint(vector, inARow), Neuron::TransformPoint(vector, together));
  }

  TEST_METHOD(AMatrixComesApartIntoWhatMadeIt)
  {
    // One case for each way the rotation is found: a small turn, and half turns about each axis.
    const Neuron::Quaternion turns[] = {AxisAngle({1.0f, 2.0f, 3.0f}, 0.4f), AxisAngle({1.0f, 0.1f, 0.1f}, 3.1f),
                                        AxisAngle({0.1f, 1.0f, 0.1f}, 3.1f), AxisAngle({0.1f, 0.1f, 1.0f}, 3.1f)};
    for (const Neuron::Quaternion& turn : turns)
    {
      const Neuron::BoneTransform made{.translation = {1.0f, -2.0f, 3.0f}, .rotation = turn, .scale = {1.0f, 2.0f, 0.5f}};
      Neuron::BoneTransform found;
      Assert::IsTrue(Neuron::FromMatrix(Neuron::ToMatrix(made), found));
      AssertNear(made.translation, found.translation);
      AssertNear(made.scale, found.scale);
      for (const Neuron::Vec3& vector : {Neuron::Vec3{1.0f, 0.0f, 0.0f}, Neuron::Vec3{0.0f, 1.0f, 0.0f}, Neuron::Vec3{0.0f, 0.0f, 1.0f}})
      {
        AssertNear(Neuron::Rotate(made.rotation, vector), Neuron::Rotate(found.rotation, vector), 1.0e-4f);
      }
    }
  }

  TEST_METHOD(AMirrorComesApartAsANegativeScale)
  {
    DirectX::XMFLOAT4X4 mirrored = Neuron::ToMatrix({.rotation = AxisAngle({0.0f, 1.0f, 0.0f}, 0.5f)});
    for (float& value : mirrored.m[0])
    {
      value = -value;
    }
    Neuron::BoneTransform found;
    Assert::IsTrue(Neuron::FromMatrix(mirrored, found));
    Assert::AreEqual(-1.0f, found.scale.x, 1.0e-5f);
    const Neuron::Vec3 point{0.3f, 0.4f, 0.5f};
    AssertNear(Neuron::TransformPoint(point, mirrored), Neuron::TransformPoint(point, Neuron::ToMatrix(found)));
  }

  TEST_METHOD(AMatrixWithoutARotationIsRefused)
  {
    Neuron::BoneTransform found;
    DirectX::XMFLOAT4X4 flat = Neuron::IDENTITY_MATRIX;
    flat.m[1][1] = 0.0f;
    Assert::IsFalse(Neuron::FromMatrix(flat, found));

    DirectX::XMFLOAT4X4 notANumber = Neuron::IDENTITY_MATRIX;
    notANumber.m[3][0] = std::numeric_limits<float>::quiet_NaN();
    Assert::IsFalse(Neuron::FromMatrix(notANumber, found));
    notANumber.m[3][0] = std::numeric_limits<float>::infinity();
    Assert::IsFalse(Neuron::FromMatrix(notANumber, found));
  }

  TEST_METHOD(ABlendGoesTheShortWayRound)
  {
    const Neuron::Quaternion from = Neuron::YawRotation(0.2f);
    const Neuron::Quaternion to = Neuron::YawRotation(1.0f);
    // The same turn written as its negative: the blend must not go the long way to reach it.
    const Neuron::Quaternion toNegated{-to.x, -to.y, -to.z, -to.w};
    const Neuron::Vec3 forward{0.0f, 0.0f, 1.0f};
    AssertNear(Neuron::Rotate(from, forward), Neuron::Rotate(Neuron::Slerp(from, toNegated, 0.0f), forward));
    AssertNear(Neuron::Rotate(to, forward), Neuron::Rotate(Neuron::Slerp(from, toNegated, 1.0f), forward));
    AssertNear(Neuron::Rotate(Neuron::YawRotation(0.6f), forward), Neuron::Rotate(Neuron::Slerp(from, toNegated, 0.5f), forward));
    // Two turns that are nearly the same blend without dividing by nearly nothing.
    AssertNear(Neuron::Rotate(from, forward), Neuron::Rotate(Neuron::Slerp(from, from, 0.5f), forward));
  }

  TEST_METHOD(ABoneBlendsPartByPart)
  {
    const Neuron::BoneTransform from{.translation = {0.0f, 1.0f, 0.0f}};
    const Neuron::BoneTransform to{.translation = {2.0f, 1.0f, 4.0f}, .rotation = Neuron::YawRotation(1.0f), .scale = {3.0f, 3.0f, 3.0f}};
    const Neuron::BoneTransform middle = Neuron::Blend(from, to, 0.5f);
    AssertNear({1.0f, 1.0f, 2.0f}, middle.translation);
    AssertNear({2.0f, 2.0f, 2.0f}, middle.scale);
    AssertNear(Neuron::Rotate(Neuron::YawRotation(0.5f), {0.0f, 0.0f, 1.0f}), Neuron::Rotate(middle.rotation, {0.0f, 0.0f, 1.0f}));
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

  TEST_METHOD(AQuaternionOfNoLengthIsNoTurn)
  {
    const Neuron::Quaternion none = Neuron::NormalizeRotation({0.0f, 0.0f, 0.0f, 0.0f});
    Assert::AreEqual(1.0f, none.w, 0.0f);
    AssertNear({1.0f, 2.0f, 3.0f}, Neuron::Rotate(none, {1.0f, 2.0f, 3.0f}));
  }
};

} // namespace NeuronClientTests
