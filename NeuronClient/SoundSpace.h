#pragma once

#include <DirectXMath.h>

#include "SoundClip.h"

#include <cstdint>

namespace Neuron
{

// Where a sound is and who hears it (ADR-026). Everything here is arithmetic: it needs no sound output,
// and it is what the device does to a voice once a frame.

/// The speed of sound in air.
inline constexpr float SOUND_METERS_PER_SECOND = 343.0f;

/// The ears. `front` and `up` are of length one and at right angles; the world is left-handed with +Y up (ADR-007).
struct SoundListener
{
  DirectX::XMFLOAT3 positionMeters{};
  DirectX::XMFLOAT3 velocityMetersPerSecond{};
  DirectX::XMFLOAT3 front{0.0f, 0.0f, 1.0f};
  DirectX::XMFLOAT3 up{0.0f, 1.0f, 0.0f};
};

/// How a sound fades with distance: as loud as it was made within `fullMeters`, gone at `silentMeters`.
struct SoundFalloff
{
  float fullMeters = 6.0f;
  float silentMeters = 150.0f;
};

/// A sound with a place in the world.
struct SoundEmitter
{
  DirectX::XMFLOAT3 positionMeters{};
  DirectX::XMFLOAT3 velocityMetersPerSecond{};
  float volume = 1.0f; // before distance
  float pitch = 1.0f;  // before doppler
  SoundFalloff falloff;
  std::uint8_t priority = 0; // a higher one is kept when the voices run out
};

/// How much of a sound is left `_meters` away: one within the full distance, then the inverse of the
/// distance, eased down so that it reaches nothing at the silent distance and not before.
[[nodiscard]] float GainAt(const SoundFalloff& _falloff, float _meters) noexcept;

/// A far sound is duller as well as quieter. The highest frequency that passes, in hertz, `_meters` away.
inline constexpr float OPEN_CUTOFF_HERTZ = 8000.0f; // what the voice filter passes when it is wide open
inline constexpr float FAR_CUTOFF_HERTZ = 1800.0f;  // at the silent distance
[[nodiscard]] float CutoffHertzAt(const SoundFalloff& _falloff, float _meters) noexcept;

/// The `Frequency` of an XAudio2 voice filter that cuts at `_hertz`, from 0 to 1.
[[nodiscard]] float FilterFrequencyOf(float _hertz) noexcept;

/// How long a sound takes to travel `_meters`.
[[nodiscard]] constexpr float DelaySecondsAt(float _meters) noexcept
{
  return _meters > 0.0f ? _meters / SOUND_METERS_PER_SECOND : 0.0f;
}

/// The distance from the ears to a place.
[[nodiscard]] float XM_CALLCONV MetersFrom(const SoundListener& _listener, DirectX::FXMVECTOR _position) noexcept;

/// What movement does to pitch: above one when the two close in on each other, below when they part.
/// Kept between DOPPLER_LOWEST and DOPPLER_HIGHEST.
inline constexpr float DOPPLER_LOWEST = 0.5f;
inline constexpr float DOPPLER_HIGHEST = 2.0f;
[[nodiscard]] float DopplerOf(const SoundListener& _listener, const SoundEmitter& _emitter) noexcept;

/// A place as the head-related effect wants it: from the ears, in meters, in a right-handed frame with
/// +X to the right, +Y up and -Z ahead.
[[nodiscard]] DirectX::XMFLOAT3 XM_CALLCONV HeadSpaceOf(const SoundListener& _listener, DirectX::FXMVECTOR _position) noexcept;

/// Where between two speakers a place belongs when there is no head-related effect: from -WIDEST_SOUND_PAN
/// on the left to WIDEST_SOUND_PAN on the right. A place closer than half a meter has no side.
inline constexpr float WIDEST_SOUND_PAN = 0.8f;
[[nodiscard]] float XM_CALLCONV PanOf(const SoundListener& _listener, DirectX::FXMVECTOR _position) noexcept;

/// What something solid between a sound and the ears does to it. `_occlusion` runs from 0, a clear path,
/// to 1, fully behind something: the sound that comes straight is then half as loud and passes a quarter
/// of the frequencies it did.
inline constexpr float OCCLUDED_GAIN = 0.5f;
inline constexpr float OCCLUDED_CUTOFF_SHARE = 0.25f;
[[nodiscard]] float OcclusionGainOf(float _occlusion) noexcept;
[[nodiscard]] float OccludedCutoffHertzOf(float _hertz, float _occlusion) noexcept;

/// Occlusion does not jump: it moves toward what was measured, all the way in OCCLUSION_EASE_SECONDS.
inline constexpr float OCCLUSION_EASE_SECONDS = 0.06f;
[[nodiscard]] float EaseToward(float _now, float _target, float _secondsPassed) noexcept;

/// How much of a sound is sent to the reverb. A far sound is more of the space around it and less of itself.
inline constexpr float NEAR_REVERB_SEND = 0.15f;
inline constexpr float FAR_REVERB_SEND = 0.6f;
[[nodiscard]] float ReverbSendAt(const SoundFalloff& _falloff, float _meters) noexcept;

/// How loud an emitter is at the ears, which is what decides who keeps a voice.
[[nodiscard]] float LoudnessOf(const SoundListener& _listener, const SoundEmitter& _emitter) noexcept;

} // namespace Neuron
