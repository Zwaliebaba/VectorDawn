#include "pch.h"

#include "CombatSound.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace Game
{

namespace
{

constexpr float FULL_TURN_RADIANS = 6.28318531f;
constexpr float SECONDS_PER_SAMPLE = 1.0f / static_cast<float>(Neuron::SOUND_SAMPLES_PER_SECOND);

// A clip comes up from silence over the first of these and goes back down to it over the second,
// so that neither end of it is heard as a click.
constexpr float FADE_IN_SECONDS = 0.001f;
constexpr float FADE_OUT_SECONDS = 0.008f;

// Hiss, the same every time: a clip is made once and has to come out the same on every run.
class Noise
{
public:
  explicit Noise(std::uint32_t _seed) noexcept
    : m_state(_seed)
  {
  }

  // From -1 up to 1.
  [[nodiscard]] float Next() noexcept
  {
    m_state ^= m_state << 13U;
    m_state ^= m_state >> 17U;
    m_state ^= m_state << 5U;
    return static_cast<float>(m_state >> 8U) * (2.0f / 16777216.0f) - 1.0f;
  }

private:
  std::uint32_t m_state;
};

// A tone whose pitch may change from one sample to the next without a jump in the wave.
class Tone
{
public:
  // The next sample of a sine at `_hertz`.
  [[nodiscard]] float Next(float _hertz) noexcept
  {
    m_turns += _hertz * SECONDS_PER_SAMPLE;
    m_turns -= std::floor(m_turns);
    return std::sin(m_turns * FULL_TURN_RADIANS);
  }

  // The same wave as the last `Next`, `_times` as high.
  [[nodiscard]] float Overtone(float _times) const noexcept
  {
    return std::sin(m_turns * _times * FULL_TURN_RADIANS);
  }

private:
  float m_turns = 0.0f;
};

// What falls away from one at the start, by `_perSecond` times itself each second.
[[nodiscard]] float Decay(float _seconds, float _perSecond) noexcept
{
  return std::exp(-_seconds * _perSecond);
}

[[nodiscard]] std::size_t SamplesIn(float _seconds) noexcept
{
  return static_cast<std::size_t>(std::lround(_seconds * static_cast<float>(Neuron::SOUND_SAMPLES_PER_SECOND)));
}

// Take out what would push a speaker one way, fade both ends, and make the loudest sample `_peak`.
void Finish(std::vector<float>& _samples, float _peak) noexcept
{
  if (_samples.empty())
  {
    return;
  }
  float sum = 0.0f;
  for (const float sample : _samples)
  {
    sum += sample;
  }
  const float offset = sum / static_cast<float>(_samples.size());

  const std::size_t fadeIn = std::min(SamplesIn(FADE_IN_SECONDS), _samples.size());
  const std::size_t fadeOut = std::min(SamplesIn(FADE_OUT_SECONDS), _samples.size());
  float loudest = 0.0f;
  for (std::size_t index = 0; index < _samples.size(); ++index)
  {
    float gain = 1.0f;
    if (index < fadeIn)
    {
      gain = static_cast<float>(index) / static_cast<float>(fadeIn);
    }
    const std::size_t fromEnd = _samples.size() - 1 - index;
    if (fromEnd < fadeOut)
    {
      gain = std::min(gain, static_cast<float>(fromEnd) / static_cast<float>(fadeOut));
    }
    _samples[index] = (_samples[index] - offset) * gain;
    loudest = std::max(loudest, std::abs(_samples[index]));
  }
  if (loudest <= 0.0f)
  {
    return;
  }
  const float scale = _peak / loudest;
  for (float& sample : _samples)
  {
    sample *= scale;
  }
}

// A bolt of energy leaving: a tone that falls three octaves in a fifth of a second, with a spit of hiss at the front.
[[nodiscard]] std::vector<float> PulseRifleShot()
{
  std::vector<float> samples(SamplesIn(0.2f));
  Noise noise(0x5EED0001U);
  Tone tone;
  for (std::size_t index = 0; index < samples.size(); ++index)
  {
    const float seconds = static_cast<float>(index) * SECONDS_PER_SAMPLE;
    const float body = tone.Next(220.0f + 1500.0f * Decay(seconds, 22.0f)) * 0.8f + tone.Overtone(2.0f) * 0.25f;
    samples[index] = body * Decay(seconds, 16.0f) + noise.Next() * 0.3f * Decay(seconds, 120.0f);
  }
  Finish(samples, 0.9f);
  return samples;
}

// A slug leaving: a crack of hiss that dulls as it dies, over a thump.
[[nodiscard]] std::vector<float> AutorifleShot()
{
  std::vector<float> samples(SamplesIn(0.16f));
  Noise noise(0x5EED0002U);
  Tone thump;
  float crack = 0.0f;
  for (std::size_t index = 0; index < samples.size(); ++index)
  {
    const float seconds = static_cast<float>(index) * SECONDS_PER_SAMPLE;
    // The share of the way the crack moves toward the hiss each sample: bright at first, dull after.
    crack += (0.05f + 0.6f * Decay(seconds, 45.0f)) * (noise.Next() - crack);
    samples[index] = crack * Decay(seconds, 38.0f) + thump.Next(60.0f + 110.0f * Decay(seconds, 30.0f)) * 0.7f * Decay(seconds, 26.0f);
  }
  Finish(samples, 0.9f);
  return samples;
}

// A shot landing: a tick, over almost before it is heard.
[[nodiscard]] std::vector<float> Hit()
{
  std::vector<float> samples(SamplesIn(0.06f));
  Noise noise(0x5EED0003U);
  Tone tone;
  for (std::size_t index = 0; index < samples.size(); ++index)
  {
    const float seconds = static_cast<float>(index) * SECONDS_PER_SAMPLE;
    const float ping = tone.Next(1400.0f) + tone.Overtone(2.0f) * 0.5f;
    samples[index] = ping * Decay(seconds, 70.0f) + noise.Next() * 0.5f * Decay(seconds, 160.0f);
  }
  Finish(samples, 0.8f);
  return samples;
}

// A shield giving way: a tone that falls from very high, shaking as it goes, under a crackle.
[[nodiscard]] std::vector<float> ShieldBreak()
{
  std::vector<float> samples(SamplesIn(0.5f));
  Noise noise(0x5EED0004U);
  Tone tone;
  Tone shake;
  float dull = 0.0f;
  for (std::size_t index = 0; index < samples.size(); ++index)
  {
    const float seconds = static_cast<float>(index) * SECONDS_PER_SAMPLE;
    const float hiss = noise.Next();
    dull += 0.2f * (hiss - dull);
    const float body = tone.Next(180.0f + 2600.0f * Decay(seconds, 9.0f)) * (0.6f + 0.4f * shake.Next(47.0f));
    // The hiss less its dull part is the bright part: the crackle.
    samples[index] = body * Decay(seconds, 7.0f) + (hiss - dull) * 0.5f * Decay(seconds, 14.0f);
  }
  Finish(samples, 0.9f);
  return samples;
}

// A soldier going down: a low tone that sinks out of hearing, under a rumble.
[[nodiscard]] std::vector<float> Death()
{
  std::vector<float> samples(SamplesIn(0.8f));
  Noise noise(0x5EED0005U);
  Tone tone;
  float rumble = 0.0f;
  for (std::size_t index = 0; index < samples.size(); ++index)
  {
    const float seconds = static_cast<float>(index) * SECONDS_PER_SAMPLE;
    rumble += 0.08f * (noise.Next() - rumble);
    const float body = tone.Next(55.0f + 200.0f * Decay(seconds, 5.0f)) + tone.Overtone(3.0f) * 0.3f;
    samples[index] = body * Decay(seconds, 4.5f) + rumble * 0.6f * Decay(seconds, 6.0f);
  }
  Finish(samples, 0.9f);
  return samples;
}

} // namespace

Neuron::SoundClip MakeCombatSound(CombatSound _sound)
{
  switch (_sound)
  {
  case CombatSound::PulseRifleShot:
    return {PulseRifleShot()};
  case CombatSound::AutorifleShot:
    return {AutorifleShot()};
  case CombatSound::Hit:
    return {Hit()};
  case CombatSound::ShieldBreak:
    return {ShieldBreak()};
  case CombatSound::Death:
    return {Death()};
  }
  return {};
}

} // namespace Game
