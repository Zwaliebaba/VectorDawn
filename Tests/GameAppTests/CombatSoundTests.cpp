#include "pch.h"

#include "CombatSound.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

namespace
{

[[nodiscard]] std::vector<float> SamplesOf(Game::CombatSound _sound)
{
  return Game::MakeCombatSound(_sound).samples;
}

[[nodiscard]] float SecondsOf(const std::vector<float>& _samples)
{
  return static_cast<float>(_samples.size()) / static_cast<float>(Neuron::SOUND_SAMPLES_PER_SECOND);
}

[[nodiscard]] float LoudestOf(const std::vector<float>& _samples)
{
  float loudest = 0.0f;
  for (const float sample : _samples)
  {
    loudest = std::max(loudest, std::abs(sample));
  }
  return loudest;
}

// How often the wave crosses zero between two shares of a clip, from 0 to 1: a measure of how high it sounds there.
[[nodiscard]] std::size_t CrossingsIn(const std::vector<float>& _samples, float _fromShare, float _toShare)
{
  const auto first = static_cast<std::size_t>(static_cast<float>(_samples.size()) * _fromShare);
  const auto last = static_cast<std::size_t>(static_cast<float>(_samples.size()) * _toShare);
  std::size_t crossings = 0;
  for (std::size_t index = first + 1; index < last; ++index)
  {
    if ((_samples[index - 1] < 0.0f) != (_samples[index] < 0.0f))
    {
      ++crossings;
    }
  }
  return crossings;
}

// The energy in a share of a clip.
[[nodiscard]] float EnergyIn(const std::vector<float>& _samples, float _fromShare, float _toShare)
{
  const auto first = static_cast<std::size_t>(static_cast<float>(_samples.size()) * _fromShare);
  const auto last = static_cast<std::size_t>(static_cast<float>(_samples.size()) * _toShare);
  float energy = 0.0f;
  for (std::size_t index = first; index < last; ++index)
  {
    energy += _samples[index] * _samples[index];
  }
  return energy;
}

} // namespace

TEST_CLASS(CombatSoundTests)
{
public:
  TEST_METHOD(EverySoundCanBePlayed)
  {
    for (std::size_t index = 0; index < Game::COMBAT_SOUND_COUNT; ++index)
    {
      const std::vector<float> samples = SamplesOf(static_cast<Game::CombatSound>(index));
      Assert::IsFalse(samples.empty());
      for (const float sample : samples)
      {
        Assert::IsTrue(std::isfinite(sample));
        Assert::IsTrue(sample >= -1.0f && sample <= 1.0f);
      }
      // Loud enough to be heard, and with room left before it would be cut off.
      Assert::IsTrue(LoudestOf(samples) >= 0.75f);
      Assert::IsTrue(LoudestOf(samples) <= 0.95f);
    }
  }

  TEST_METHOD(EverySoundStartsAndEndsInSilence)
  {
    // A clip that starts or stops away from zero is heard as a click.
    for (std::size_t index = 0; index < Game::COMBAT_SOUND_COUNT; ++index)
    {
      const std::vector<float> samples = SamplesOf(static_cast<Game::CombatSound>(index));
      Assert::AreEqual(0.0f, samples.front(), 1.0e-6f);
      Assert::AreEqual(0.0f, samples.back(), 1.0e-6f);
    }
  }

  TEST_METHOD(NoSoundPushesTheSpeakerOneWay)
  {
    for (std::size_t index = 0; index < Game::COMBAT_SOUND_COUNT; ++index)
    {
      const std::vector<float> samples = SamplesOf(static_cast<Game::CombatSound>(index));
      float sum = 0.0f;
      for (const float sample : samples)
      {
        sum += sample;
      }
      Assert::AreEqual(0.0f, sum / static_cast<float>(samples.size()), 0.01f);
    }
  }

  TEST_METHOD(ASoundIsTheSameEveryTimeItIsMade)
  {
    for (std::size_t index = 0; index < Game::COMBAT_SOUND_COUNT; ++index)
    {
      Assert::IsTrue(SamplesOf(static_cast<Game::CombatSound>(index)) == SamplesOf(static_cast<Game::CombatSound>(index)));
    }
  }

  TEST_METHOD(NoTwoSoundsAreTheSame)
  {
    for (std::size_t first = 0; first < Game::COMBAT_SOUND_COUNT; ++first)
    {
      for (std::size_t second = first + 1; second < Game::COMBAT_SOUND_COUNT; ++second)
      {
        Assert::IsFalse(SamplesOf(static_cast<Game::CombatSound>(first)) == SamplesOf(static_cast<Game::CombatSound>(second)));
      }
    }
  }

  TEST_METHOD(AShotIsOverBeforeTheNextOneOfTheSameRifleMatters)
  {
    // Shots of one rifle overlap, since each plays on a voice of its own, but a shot that rang for
    // seconds would use every voice there is. A quarter of a second is three autorifle shots.
    Assert::IsTrue(SecondsOf(SamplesOf(Game::CombatSound::PulseRifleShot)) <= 0.25f);
    Assert::IsTrue(SecondsOf(SamplesOf(Game::CombatSound::AutorifleShot)) <= 0.25f);
    Assert::IsTrue(SecondsOf(SamplesOf(Game::CombatSound::Hit)) <= 0.1f);
    Assert::IsTrue(SecondsOf(SamplesOf(Game::CombatSound::ShieldBreak)) <= 1.0f);
    Assert::IsTrue(SecondsOf(SamplesOf(Game::CombatSound::Death)) <= 1.0f);
  }

  TEST_METHOD(TheHitIsTheShortestSoundAndTheDeathTheLongest)
  {
    const float hit = SecondsOf(SamplesOf(Game::CombatSound::Hit));
    const float death = SecondsOf(SamplesOf(Game::CombatSound::Death));
    for (std::size_t index = 0; index < Game::COMBAT_SOUND_COUNT; ++index)
    {
      const float seconds = SecondsOf(SamplesOf(static_cast<Game::CombatSound>(index)));
      Assert::IsTrue(hit <= seconds);
      Assert::IsTrue(seconds <= death);
    }
  }

  TEST_METHOD(EverySoundIsLoudestAtItsFrontAndDiesAway)
  {
    for (std::size_t index = 0; index < Game::COMBAT_SOUND_COUNT; ++index)
    {
      const std::vector<float> samples = SamplesOf(static_cast<Game::CombatSound>(index));
      Assert::IsTrue(EnergyIn(samples, 0.0f, 0.5f) > 4.0f * EnergyIn(samples, 0.5f, 1.0f));
    }
  }

  TEST_METHOD(ABoltStrikeIsShortAndNotTheHit)
  {
    const std::vector<float> strike = SamplesOf(Game::CombatSound::BoltStrike);
    Assert::IsTrue(SecondsOf(strike) <= 0.15f);
    Assert::IsFalse(strike == SamplesOf(Game::CombatSound::Hit));
  }

  TEST_METHOD(TheHumOfABoltRunsRoundWithoutAStep)
  {
    const std::vector<float> hum = Game::MakeBoltHum().samples;
    Assert::IsTrue(SecondsOf(hum) >= 0.2f);
    Assert::AreEqual(0.8f, LoudestOf(hum), 0.001f);
    // From the last sample back to the first is no larger a step than between any two neighbors.
    float largestStep = 0.0f;
    for (std::size_t index = 1; index < hum.size(); ++index)
    {
      largestStep = std::max(largestStep, std::abs(hum[index] - hum[index - 1]));
    }
    Assert::IsTrue(std::abs(hum.front() - hum.back()) <= largestStep);
    Assert::IsTrue(largestStep < 0.15f);
  }

  TEST_METHOD(TheHumOfABoltPushesTheSpeakerNeitherWayAndIsTheSameEveryTime)
  {
    const std::vector<float> hum = Game::MakeBoltHum().samples;
    float sum = 0.0f;
    for (const float sample : hum)
    {
      Assert::IsTrue(std::isfinite(sample));
      sum += sample;
    }
    Assert::AreEqual(0.0f, sum / static_cast<float>(hum.size()), 0.001f);
    Assert::IsTrue(hum == Game::MakeBoltHum().samples);
  }

  TEST_METHOD(ThePulseRifleFallsInPitch)
  {
    // The bolt's sound is a falling tone: it crosses zero far more often at its front than at its back.
    const std::vector<float> samples = SamplesOf(Game::CombatSound::PulseRifleShot);
    Assert::IsTrue(CrossingsIn(samples, 0.0f, 0.25f) > 2 * CrossingsIn(samples, 0.75f, 1.0f));
  }

  TEST_METHOD(TheTwoRiflesSoundDifferent)
  {
    // The autorifle is a crack of hiss over a thump: at its back it is far lower than the pulse rifle's tone,
    // which is what tells the two apart by ear with no picture.
    const std::vector<float> pulse = SamplesOf(Game::CombatSound::PulseRifleShot);
    const std::vector<float> slug = SamplesOf(Game::CombatSound::AutorifleShot);
    const float pulsePerSecond = static_cast<float>(CrossingsIn(pulse, 0.5f, 1.0f)) / (SecondsOf(pulse) * 0.5f);
    const float slugPerSecond = static_cast<float>(CrossingsIn(slug, 0.5f, 1.0f)) / (SecondsOf(slug) * 0.5f);
    Assert::IsTrue(pulsePerSecond > 1.5f * slugPerSecond);
  }
};

} // namespace GameAppTests
