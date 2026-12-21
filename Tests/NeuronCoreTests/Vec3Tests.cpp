#include "pch.h"

#include "Vec3.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace NeuronCoreTests
{

TEST_CLASS(Vec3Tests)
{
public:
  TEST_METHOD(CrossOfRightAndUpIsForward)
  {
    const Neuron::Vec3 forward = Neuron::Cross({1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f});
    Assert::AreEqual(0.0f, forward.x, 1.0e-6f);
    Assert::AreEqual(0.0f, forward.y, 1.0e-6f);
    Assert::AreEqual(1.0f, forward.z, 1.0e-6f);
  }

  TEST_METHOD(NormalizeGivesLengthOne)
  {
    const Neuron::Vec3 direction = Neuron::Normalize({3.0f, 0.0f, 4.0f});
    Assert::AreEqual(1.0f, Neuron::Length(direction), 1.0e-6f);
    Assert::AreEqual(0.6f, direction.x, 1.0e-6f);
    Assert::AreEqual(0.8f, direction.z, 1.0e-6f);
  }

  TEST_METHOD(NormalizeOfNothingIsNothing)
  {
    const Neuron::Vec3 direction = Neuron::Normalize({});
    Assert::AreEqual(0.0f, Neuron::Length(direction), 1.0e-6f);
  }
};

} // namespace NeuronCoreTests
