#include "pch.h"

#include "MeshCopy.h"

#include <array>
#include <numbers>

using namespace DirectX;
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace NeuronClientTests
{

namespace
{

constexpr float NEAR_ENOUGH = 1.0e-5f;
constexpr float QUARTER_TURN = std::numbers::pi_v<float> * 0.5f;

} // namespace

TEST_CLASS(MeshCopyTests)
{
public:
  TEST_METHOD(ACopyThatIsNotTurnedOnlyMovesAndGrows)
  {
    const Neuron::MeshCopy copy{.placeMeters = {10.0f, 2.0f, -4.0f}, .scale = 1.2f, .turnRadians = 0.0f};
    const XMFLOAT3 place = Neuron::PlaceInCopy(copy, {1.0f, 5.0f, -2.0f});
    Assert::AreEqual(11.2f, place.x, NEAR_ENOUGH);
    Assert::AreEqual(8.0f, place.y, NEAR_ENOUGH);
    Assert::AreEqual(-6.4f, place.z, NEAR_ENOUGH);
  }

  TEST_METHOD(AQuarterTurnTakesTheFrontFromPlusZToPlusX)
  {
    // As a placed piece turns: to the right seen from above.
    const Neuron::MeshCopy copy{.placeMeters = {}, .scale = 1.0f, .turnRadians = QUARTER_TURN};
    const XMFLOAT3 front = Neuron::TurnedInCopy(copy, {0.0f, 0.0f, 1.0f});
    Assert::AreEqual(1.0f, front.x, NEAR_ENOUGH);
    Assert::AreEqual(0.0f, front.y, NEAR_ENOUGH);
    Assert::AreEqual(0.0f, front.z, NEAR_ENOUGH);
    const XMFLOAT3 right = Neuron::TurnedInCopy(copy, {1.0f, 0.0f, 0.0f});
    Assert::AreEqual(0.0f, right.x, NEAR_ENOUGH);
    Assert::AreEqual(-1.0f, right.z, NEAR_ENOUGH);
  }

  TEST_METHOD(ATurnLeavesUpAsItWasAndADirectionItsLength)
  {
    const Neuron::MeshCopy copy{.placeMeters = {3.0f, 0.0f, 3.0f}, .scale = 1.2f, .turnRadians = 0.7f};
    const XMFLOAT3 turned = Neuron::TurnedInCopy(copy, {0.6f, 0.5f, -0.3f});
    Assert::AreEqual(0.5f, turned.y, NEAR_ENOUGH);
    Assert::AreEqual(0.6f * 0.6f + 0.3f * 0.3f, turned.x * turned.x + turned.z * turned.z, NEAR_ENOUGH);
  }

  TEST_METHOD(TheBoxOfTheCopiesHoldsEveryCornerOfEveryCopy)
  {
    const Neuron::Bounds mesh{.least = {-2.0f, 0.0f, -1.0f}, .most = {3.0f, 9.0f, 1.5f}};
    const std::array<Neuron::MeshCopy, 3> copies{{{.placeMeters = {10.0f, 1.0f, 5.0f}, .scale = 1.0f, .turnRadians = 0.4f},
                                                  {.placeMeters = {-30.0f, 4.0f, 8.0f}, .scale = 1.2f, .turnRadians = 2.9f},
                                                  {.placeMeters = {0.0f, -2.0f, -40.0f}, .scale = 1.1f, .turnRadians = 5.1f}}};
    const Neuron::Bounds box = Neuron::BoundsOfCopies(mesh, copies);
    for (const Neuron::MeshCopy& copy : copies)
    {
      for (const float x : {mesh.least.x, mesh.most.x})
      {
        for (const float y : {mesh.least.y, mesh.most.y})
        {
          for (const float z : {mesh.least.z, mesh.most.z})
          {
            const XMFLOAT3 corner = Neuron::PlaceInCopy(copy, {x, y, z});
            Assert::IsTrue(corner.x >= box.least.x && corner.x <= box.most.x);
            Assert::IsTrue(corner.y >= box.least.y && corner.y <= box.most.y);
            Assert::IsTrue(corner.z >= box.least.z && corner.z <= box.most.z);
          }
        }
      }
    }
    // And it is no larger than a turn can need: the lowest copy's foot and the highest one's top.
    Assert::AreEqual(-2.0f, box.least.y, NEAR_ENOUGH);
    Assert::AreEqual(4.0f + 9.0f * 1.2f, box.most.y, NEAR_ENOUGH);
  }

  TEST_METHOD(NoCopiesHaveABoxThatIsAPoint)
  {
    const Neuron::Bounds box = Neuron::BoundsOfCopies({.least = {-1.0f, 0.0f, -1.0f}, .most = {1.0f, 2.0f, 1.0f}}, {});
    Assert::AreEqual(0.0f, box.least.x);
    Assert::AreEqual(0.0f, box.most.y);
  }
};

} // namespace NeuronClientTests
