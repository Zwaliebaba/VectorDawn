#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace Neuron
{

/// Every clip is 32-bit float samples at this rate (ADR-021).
inline constexpr std::uint32_t SOUND_SAMPLES_PER_SECOND = 48000;

/// A sound held whole in memory. A sample runs from -1 to 1. A sound of the fight has one channel, because
/// it is given its place when it is played; music has two, the left before the right for each moment (ADR-038).
struct SoundClip
{
  std::vector<float> samples;
  std::uint32_t channels = 1;
};

/// How one playing of a clip is to sound.
struct SoundPlay
{
  float volume = 1.0f; // 0 is silent, 1 is the clip as it was made
  float pan = 0.0f;    // -1 is the left speaker alone, 1 the right, 0 both alike
  float pitch = 1.0f;  // the speed it plays at; 2 is an octave up and half as long
};

/// The slowest and the fastest a clip is played. The device keeps a pitch inside them.
inline constexpr float LOWEST_SOUND_PITCH = 0.25f;
inline constexpr float HIGHEST_SOUND_PITCH = 2.0f;

/// What each of two speakers gets of a sound.
struct StereoGains
{
  float left = 0.0f;
  float right = 0.0f;
};

/// The share each speaker gets of a sound at `_pan`, from -1 to 1. The two shares squared add up to one,
/// so a sound is as loud at the side as in the middle.
[[nodiscard]] inline StereoGains GainsOf(float _pan) noexcept
{
  constexpr float QUARTER_TURN_RADIANS = 1.57079633f;
  const float along = (std::clamp(_pan, -1.0f, 1.0f) + 1.0f) * 0.5f;
  return {.left = std::cos(along * QUARTER_TURN_RADIANS), .right = std::sin(along * QUARTER_TURN_RADIANS)};
}

} // namespace Neuron
