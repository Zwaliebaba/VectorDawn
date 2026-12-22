#include "pch.h"

#include "MeshVertex.h"
#include "OverlayVertex.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace NeuronClientTests
{

TEST_CLASS(OverlayVertexTests)
{
public:
  TEST_METHOD(AColorIsPackedRedFirstAndAlphaLast)
  {
    Assert::IsTrue(Neuron::PackColor(0x11, 0x22, 0x33, 0x44) == 0x44332211U);
  }

  TEST_METHOD(ASolidColorIsTheMeshColor)
  {
    // The two overloads agree, so a color means the same in both pipelines.
    Assert::IsTrue(Neuron::PackColor(200, 100, 50, 255) == Neuron::PackColor(200, 100, 50));
  }

  TEST_METHOD(AVertexStartsWithNoIcon)
  {
    // Everything drawn before there were icons names a place and a color, and stays as it was.
    const Neuron::OverlayVertex vertex{.xPixels = 1.0f, .yPixels = 2.0f, .colorSrgb = Neuron::PackColor(1, 2, 3, 4)};
    Assert::AreEqual(Neuron::NO_OVERLAY_LAYER, vertex.iconLayer, 0.0f);
    Assert::IsTrue(vertex.iconLayer < 0.0f);
  }

  TEST_METHOD(OnlyWholeTrianglesAreDrawn)
  {
    Assert::IsTrue(Neuron::DrawnOverlayVertices(0) == 0);
    Assert::IsTrue(Neuron::DrawnOverlayVertices(2) == 0);
    Assert::IsTrue(Neuron::DrawnOverlayVertices(3) == 3);
    Assert::IsTrue(Neuron::DrawnOverlayVertices(7) == 6);
  }

  TEST_METHOD(NoMoreIsDrawnThanTheBufferHolds)
  {
    Assert::IsTrue(Neuron::MAX_OVERLAY_VERTICES % 3 == 0);
    Assert::IsTrue(Neuron::DrawnOverlayVertices(Neuron::MAX_OVERLAY_VERTICES) == Neuron::MAX_OVERLAY_VERTICES);
    Assert::IsTrue(Neuron::DrawnOverlayVertices(Neuron::MAX_OVERLAY_VERTICES + 1) == Neuron::MAX_OVERLAY_VERTICES);
    Assert::IsTrue(Neuron::DrawnOverlayVertices(Neuron::MAX_OVERLAY_VERTICES * 5) == Neuron::MAX_OVERLAY_VERTICES);
  }
};

} // namespace NeuronClientTests
