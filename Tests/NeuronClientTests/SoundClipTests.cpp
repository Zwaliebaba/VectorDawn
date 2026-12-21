#include "pch.h"

#include "SoundClip.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace NeuronClientTests
{

TEST_CLASS(SoundClipTests)
{
public:
  TEST_METHOD(ASoundInTheMiddleIsInBothSpeakersAlike)
  {
    const Neuron::StereoGains gains = Neuron::GainsOf(0.0f);
    Assert::AreEqual(gains.left, gains.right, 1.0e-6f);
    Assert::AreEqual(0.70710678f, gains.left, 1.0e-5f);
  }

  TEST_METHOD(ASoundAtOneSideIsInThatSpeakerAlone)
  {
    Assert::AreEqual(1.0f, Neuron::GainsOf(-1.0f).left, 1.0e-6f);
    Assert::AreEqual(0.0f, Neuron::GainsOf(-1.0f).right, 1.0e-6f);
    Assert::AreEqual(0.0f, Neuron::GainsOf(1.0f).left, 1.0e-6f);
    Assert::AreEqual(1.0f, Neuron::GainsOf(1.0f).right, 1.0e-6f);
  }

  TEST_METHOD(ASoundIsAsLoudAtTheSideAsInTheMiddle)
  {
    for (int eighth = -8; eighth <= 8; ++eighth)
    {
      const Neuron::StereoGains gains = Neuron::GainsOf(static_cast<float>(eighth) * 0.125f);
      Assert::AreEqual(1.0f, gains.left * gains.left + gains.right * gains.right, 1.0e-5f);
    }
  }

  TEST_METHOD(MovingRightMovesTheSoundRight)
  {
    float lastRight = -1.0f;
    for (int quarter = -4; quarter <= 4; ++quarter)
    {
      const Neuron::StereoGains gains = Neuron::GainsOf(static_cast<float>(quarter) * 0.25f);
      Assert::IsTrue(gains.right > lastRight);
      lastRight = gains.right;
    }
  }

  TEST_METHOD(APanPastTheSideIsTheSide)
  {
    Assert::AreEqual(Neuron::GainsOf(1.0f).right, Neuron::GainsOf(7.0f).right, 1.0e-6f);
    Assert::AreEqual(Neuron::GainsOf(-1.0f).left, Neuron::GainsOf(-7.0f).left, 1.0e-6f);
  }

  TEST_METHOD(APlayThatSaysNothingIsTheClipAsItWasMade)
  {
    const Neuron::SoundPlay play;
    Assert::AreEqual(1.0f, play.volume, 0.0f);
    Assert::AreEqual(0.0f, play.pan, 0.0f);
    Assert::AreEqual(1.0f, play.pitch, 0.0f);
    Assert::IsTrue(Neuron::LOWEST_SOUND_PITCH < play.pitch && play.pitch < Neuron::HIGHEST_SOUND_PITCH);
  }
};

} // namespace NeuronClientTests
