#include "pch.h"

#include "EffectVertex.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace NeuronClientTests
{

TEST_CLASS(EffectVertexTests)
{
public:
  TEST_METHOD(OnlyWholeTrianglesAreDrawn)
  {
    Assert::IsTrue(Neuron::DrawnEffectVertices(0) == 0);
    Assert::IsTrue(Neuron::DrawnEffectVertices(2) == 0);
    Assert::IsTrue(Neuron::DrawnEffectVertices(3) == 3);
    Assert::IsTrue(Neuron::DrawnEffectVertices(7) == 6);
  }

  TEST_METHOD(NoMoreIsDrawnThanTheBufferHolds)
  {
    Assert::IsTrue(Neuron::MAX_EFFECT_VERTICES % 3 == 0);
    Assert::IsTrue(Neuron::DrawnEffectVertices(Neuron::MAX_EFFECT_VERTICES) == Neuron::MAX_EFFECT_VERTICES);
    Assert::IsTrue(Neuron::DrawnEffectVertices(Neuron::MAX_EFFECT_VERTICES + 1) == Neuron::MAX_EFFECT_VERTICES);
    Assert::IsTrue(Neuron::DrawnEffectVertices(Neuron::MAX_EFFECT_VERTICES * 5) == Neuron::MAX_EFFECT_VERTICES);
  }

  TEST_METHOD(AVertexStartsAsNoLightAtAll)
  {
    const Neuron::EffectVertex vertex;
    Assert::AreEqual(0.0f, vertex.light.x + vertex.light.y + vertex.light.z + vertex.light.w, 0.0f);
  }

  TEST_METHOD(AVertexStartsWithNoTexture)
  {
    const Neuron::EffectVertex vertex;
    Assert::IsTrue(vertex.texture.z < 0.0f);
    Assert::AreEqual(Neuron::NO_EFFECT_LAYER, vertex.texture.z, 0.0f);
  }
};

} // namespace NeuronClientTests
