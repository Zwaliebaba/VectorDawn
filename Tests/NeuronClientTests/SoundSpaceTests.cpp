#include "pch.h"

#include "SoundSpace.h"

#include <cmath>
#include <limits>

using namespace DirectX;
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace NeuronClientTests
{

namespace
{

constexpr Neuron::SoundFalloff FALLOFF{.fullMeters = 8.0f, .silentMeters = 250.0f};
constexpr float TOLERANCE = 0.0001f;

// Ears at the middle of the world, looking along +Z with +Y up.
constexpr Neuron::SoundListener LISTENER{};

[[nodiscard]] Neuron::SoundEmitter EmitterAt(const XMFLOAT3& _position, const XMFLOAT3& _velocity = {})
{
  return {.positionMeters = _position, .velocityMetersPerSecond = _velocity, .falloff = FALLOFF};
}

[[nodiscard]] XMFLOAT3 PlaceFor(const Neuron::SoundListener& _listener, const XMFLOAT3& _position)
{
  return Neuron::HeadSpaceOf(_listener, XMLoadFloat3(&_position));
}

} // namespace

TEST_CLASS(SoundSpaceTests)
{
public:
  TEST_METHOD(ASoundIsWholeWithinItsFullDistance)
  {
    Assert::AreEqual(1.0f, Neuron::GainAt(FALLOFF, 0.0f), TOLERANCE);
    Assert::AreEqual(1.0f, Neuron::GainAt(FALLOFF, 8.0f), TOLERANCE);
  }

  TEST_METHOD(ASoundIsGoneAtItsSilentDistanceAndPastIt)
  {
    Assert::AreEqual(0.0f, Neuron::GainAt(FALLOFF, 250.0f), 0.0f);
    Assert::AreEqual(0.0f, Neuron::GainAt(FALLOFF, 1000.0f), 0.0f);
    Assert::IsTrue(Neuron::GainAt(FALLOFF, 249.0f) > 0.0f);
  }

  TEST_METHOD(ASoundOnlyEverFadesWithDistance)
  {
    float last = 1.0f;
    for (int meters = 1; meters <= 260; ++meters)
    {
      const float gain = Neuron::GainAt(FALLOFF, static_cast<float>(meters));
      Assert::IsTrue(gain <= last);
      Assert::IsTrue(gain >= 0.0f);
      last = gain;
    }
  }

  TEST_METHOD(TwiceAsFarIsAboutHalfAsLoudWhileTheSilentDistanceIsFarOff)
  {
    const float close = Neuron::GainAt(FALLOFF, 16.0f);
    const float distant = Neuron::GainAt(FALLOFF, 32.0f);
    Assert::AreEqual(0.5f, close, 0.01f);
    Assert::AreEqual(0.5f, distant / close, 0.02f);
  }

  TEST_METHOD(ADistanceThatIsNotANumberIsSilence)
  {
    Assert::AreEqual(0.0f, Neuron::GainAt(FALLOFF, std::numeric_limits<float>::quiet_NaN()), 0.0f);
  }

  TEST_METHOD(AFarSoundIsDullerThanACloseOne)
  {
    Assert::AreEqual(Neuron::OPEN_CUTOFF_HERTZ, Neuron::CutoffHertzAt(FALLOFF, 2.0f), 0.5f);
    Assert::AreEqual(Neuron::FAR_CUTOFF_HERTZ, Neuron::CutoffHertzAt(FALLOFF, 250.0f), 0.5f);
    Assert::IsTrue(Neuron::CutoffHertzAt(FALLOFF, 120.0f) < Neuron::CutoffHertzAt(FALLOFF, 60.0f));
  }

  TEST_METHOD(TheFilterIsWideOpenAtASixthOfTheSampleRateAndNeverMore)
  {
    Assert::AreEqual(1.0f, Neuron::FilterFrequencyOf(8000.0f), TOLERANCE);
    Assert::AreEqual(1.0f, Neuron::FilterFrequencyOf(20000.0f), TOLERANCE);
    Assert::AreEqual(0.0f, Neuron::FilterFrequencyOf(0.0f), TOLERANCE);
    // 2 sin(pi 2000 / 48000)
    Assert::AreEqual(0.261052f, Neuron::FilterFrequencyOf(2000.0f), TOLERANCE);
  }

  TEST_METHOD(SoundTakesAThirdOfASecondForAHundredMeters)
  {
    Assert::AreEqual(0.0f, Neuron::DelaySecondsAt(0.0f), 0.0f);
    Assert::AreEqual(1.0f, Neuron::DelaySecondsAt(343.0f), TOLERANCE);
    Assert::AreEqual(0.4373f, Neuron::DelaySecondsAt(150.0f), 0.001f);
  }

  TEST_METHOD(NothingMovingIsNoShiftInPitch)
  {
    Assert::AreEqual(1.0f, Neuron::DopplerOf(LISTENER, EmitterAt({0.0f, 0.0f, 50.0f})), TOLERANCE);
  }

  TEST_METHOD(ASoundComingCloserIsHigherAndOneLeavingIsLower)
  {
    // A bolt at 120 m/s, 50 m ahead: toward the ears, then away from them.
    const float coming = Neuron::DopplerOf(LISTENER, EmitterAt({0.0f, 0.0f, 50.0f}, {0.0f, 0.0f, -120.0f}));
    const float leaving = Neuron::DopplerOf(LISTENER, EmitterAt({0.0f, 0.0f, 50.0f}, {0.0f, 0.0f, 120.0f}));
    Assert::AreEqual(343.0f / (343.0f - 120.0f), coming, 0.001f);
    Assert::AreEqual(343.0f / (343.0f + 120.0f), leaving, 0.001f);
  }

  TEST_METHOD(MovingAcrossTheLineToTheEarsIsNoShift)
  {
    Assert::AreEqual(1.0f, Neuron::DopplerOf(LISTENER, EmitterAt({0.0f, 0.0f, 50.0f}, {120.0f, 0.0f, 0.0f})), TOLERANCE);
  }

  TEST_METHOD(EarsMovingTowardASoundHearItHigher)
  {
    Neuron::SoundListener runner;
    runner.velocityMetersPerSecond = {0.0f, 0.0f, 7.5f};
    Assert::AreEqual((343.0f + 7.5f) / 343.0f, Neuron::DopplerOf(runner, EmitterAt({0.0f, 0.0f, 50.0f})), 0.0005f);
  }

  TEST_METHOD(TheShiftInPitchStaysInsideItsLimits)
  {
    const float coming = Neuron::DopplerOf(LISTENER, EmitterAt({0.0f, 0.0f, 50.0f}, {0.0f, 0.0f, -5000.0f}));
    const float leaving = Neuron::DopplerOf(LISTENER, EmitterAt({0.0f, 0.0f, 50.0f}, {0.0f, 0.0f, 5000.0f}));
    Assert::AreEqual(Neuron::DOPPLER_HIGHEST, coming, 0.0f);
    Assert::IsTrue(leaving >= Neuron::DOPPLER_LOWEST);
    Assert::AreEqual(1.0f, Neuron::DopplerOf(LISTENER, EmitterAt({}, {0.0f, 0.0f, 120.0f})), 0.0f);
  }

  TEST_METHOD(TheHeadFrameHasRightOnPlusXUpOnPlusYAndAheadOnMinusZ)
  {
    const XMFLOAT3 ahead = PlaceFor(LISTENER, {0.0f, 0.0f, 3.0f});
    Assert::AreEqual(0.0f, ahead.x, TOLERANCE);
    Assert::AreEqual(0.0f, ahead.y, TOLERANCE);
    Assert::AreEqual(-3.0f, ahead.z, TOLERANCE);

    const XMFLOAT3 right = PlaceFor(LISTENER, {3.0f, 0.0f, 0.0f});
    Assert::AreEqual(3.0f, right.x, TOLERANCE);
    Assert::AreEqual(0.0f, right.z, TOLERANCE);

    const XMFLOAT3 above = PlaceFor(LISTENER, {0.0f, 3.0f, 0.0f});
    Assert::AreEqual(3.0f, above.y, TOLERANCE);

    const XMFLOAT3 behind = PlaceFor(LISTENER, {0.0f, 0.0f, -3.0f});
    Assert::AreEqual(3.0f, behind.z, TOLERANCE);
  }

  TEST_METHOD(TheHeadFrameTurnsWithTheEars)
  {
    // Looking along +X: what is at +Z is now on the left, and what is at +X is ahead.
    Neuron::SoundListener turned;
    turned.positionMeters = {10.0f, 2.0f, 10.0f};
    turned.front = {1.0f, 0.0f, 0.0f};
    const XMFLOAT3 left = PlaceFor(turned, {10.0f, 2.0f, 14.0f});
    Assert::AreEqual(-4.0f, left.x, TOLERANCE);
    Assert::AreEqual(0.0f, left.z, TOLERANCE);
    const XMFLOAT3 ahead = PlaceFor(turned, {15.0f, 2.0f, 10.0f});
    Assert::AreEqual(0.0f, ahead.x, TOLERANCE);
    Assert::AreEqual(-5.0f, ahead.z, TOLERANCE);
  }

  TEST_METHOD(WithoutTheEffectASoundGoesToTheSideItIsOn)
  {
    const XMFLOAT3 rightPlace{20.0f, 0.0f, 0.0f};
    const XMFLOAT3 leftPlace{-20.0f, 0.0f, 0.0f};
    const XMFLOAT3 aheadPlace{0.0f, 0.0f, 20.0f};
    const XMFLOAT3 besidePlace{0.2f, 0.0f, 0.0f};
    Assert::AreEqual(Neuron::WIDEST_SOUND_PAN, Neuron::PanOf(LISTENER, XMLoadFloat3(&rightPlace)), TOLERANCE);
    Assert::AreEqual(-Neuron::WIDEST_SOUND_PAN, Neuron::PanOf(LISTENER, XMLoadFloat3(&leftPlace)), TOLERANCE);
    Assert::AreEqual(0.0f, Neuron::PanOf(LISTENER, XMLoadFloat3(&aheadPlace)), TOLERANCE);
    Assert::AreEqual(0.0f, Neuron::PanOf(LISTENER, XMLoadFloat3(&besidePlace)), 0.0f);
  }

  TEST_METHOD(SomethingInTheWayHalvesASoundAndDullsItAndAClearPathDoesNeither)
  {
    Assert::AreEqual(1.0f, Neuron::OcclusionGainOf(0.0f), 0.0f);
    Assert::AreEqual(0.75f, Neuron::OcclusionGainOf(0.5f), TOLERANCE);
    Assert::AreEqual(Neuron::OCCLUDED_GAIN, Neuron::OcclusionGainOf(1.0f), TOLERANCE);
    Assert::AreEqual(Neuron::OCCLUDED_GAIN, Neuron::OcclusionGainOf(7.0f), TOLERANCE);
    Assert::AreEqual(8000.0f, Neuron::OccludedCutoffHertzOf(8000.0f, 0.0f), 0.0f);
    Assert::AreEqual(2000.0f, Neuron::OccludedCutoffHertzOf(8000.0f, 1.0f), 0.5f);
  }

  TEST_METHOD(OcclusionMovesToWhatWasMeasuredInSixtyMillisecondsAndNoFurther)
  {
    Assert::AreEqual(0.5f, Neuron::EaseToward(0.0f, 1.0f, 0.03f), TOLERANCE);
    Assert::AreEqual(1.0f, Neuron::EaseToward(0.0f, 1.0f, 0.06f), TOLERANCE);
    Assert::AreEqual(1.0f, Neuron::EaseToward(0.0f, 1.0f, 5.0f), 0.0f);
    Assert::AreEqual(0.5f, Neuron::EaseToward(1.0f, 0.0f, 0.03f), TOLERANCE);
    Assert::AreEqual(0.0f, Neuron::EaseToward(1.0f, 0.0f, 5.0f), 0.0f);
    Assert::AreEqual(0.4f, Neuron::EaseToward(0.4f, 0.4f, 0.016f), 0.0f);
    Assert::AreEqual(0.4f, Neuron::EaseToward(0.4f, 1.0f, -1.0f), 0.0f);
  }

  TEST_METHOD(AFarSoundIsMoreOfTheSpaceAroundIt)
  {
    Assert::AreEqual(Neuron::NEAR_REVERB_SEND, Neuron::ReverbSendAt(FALLOFF, 2.0f), TOLERANCE);
    Assert::AreEqual(Neuron::FAR_REVERB_SEND, Neuron::ReverbSendAt(FALLOFF, 250.0f), TOLERANCE);
    Assert::IsTrue(Neuron::ReverbSendAt(FALLOFF, 120.0f) > Neuron::ReverbSendAt(FALLOFF, 60.0f));
  }

  TEST_METHOD(LoudnessIsTheVolumeAfterDistance)
  {
    Neuron::SoundEmitter emitter = EmitterAt({0.0f, 0.0f, 16.0f});
    emitter.volume = 0.8f;
    Assert::AreEqual(0.8f * Neuron::GainAt(FALLOFF, 16.0f), Neuron::LoudnessOf(LISTENER, emitter), TOLERANCE);
  }
};

} // namespace NeuronClientTests
