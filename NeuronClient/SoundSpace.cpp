#include "pch.h"

#include "SoundSpace.h"

#include <algorithm>
#include <cmath>

using namespace DirectX;

namespace Neuron
{

namespace
{

// Closer than this a sound has no side, and no direction to move along.
constexpr float BESIDE_METERS = 0.5f;
// Nothing here moves faster than this share of the speed of sound, as far as pitch is concerned.
constexpr float FASTEST_SHARE = 0.9f;

// How far along the fade from the full distance to the silent one, from 0 to 1.
[[nodiscard]] float FadeAt(const SoundFalloff& _falloff, float _meters) noexcept
{
  const float span = _falloff.silentMeters - _falloff.fullMeters;
  if (!(span > 0.0f))
  {
    return _meters < _falloff.silentMeters ? 0.0f : 1.0f;
  }
  return std::clamp((_meters - _falloff.fullMeters) / span, 0.0f, 1.0f);
}

} // namespace

float GainAt(const SoundFalloff& _falloff, float _meters) noexcept
{
  // A distance that is not a number is a sound that is not heard.
  if (!(_meters < _falloff.silentMeters))
  {
    return 0.0f;
  }
  const float full = std::max(_falloff.fullMeters, 0.01f);
  const float fade = FadeAt(_falloff, _meters);
  return full / std::max(_meters, full) * (1.0f - fade * fade);
}

float CutoffHertzAt(const SoundFalloff& _falloff, float _meters) noexcept
{
  // Even steps of pitch, not of hertz: the ear hears an octave as the same step anywhere.
  return OPEN_CUTOFF_HERTZ * std::pow(FAR_CUTOFF_HERTZ / OPEN_CUTOFF_HERTZ, FadeAt(_falloff, _meters));
}

float FilterFrequencyOf(float _hertz) noexcept
{
  // The filter's own formula. It reaches one at a sixth of the sample rate, and that is as far as it goes.
  const float hertz = std::clamp(_hertz, 0.0f, static_cast<float>(SOUND_SAMPLES_PER_SECOND) / 6.0f);
  return std::clamp(2.0f * std::sin(XM_PI * hertz / static_cast<float>(SOUND_SAMPLES_PER_SECOND)), 0.0f, 1.0f);
}

float XM_CALLCONV MetersFrom(const SoundListener& _listener, FXMVECTOR _position) noexcept
{
  return XMVectorGetX(XMVector3Length(XMVectorSubtract(_position, XMLoadFloat3(&_listener.positionMeters))));
}

float DopplerOf(const SoundListener& _listener, const SoundEmitter& _emitter) noexcept
{
  const XMVECTOR apart = XMVectorSubtract(XMLoadFloat3(&_listener.positionMeters), XMLoadFloat3(&_emitter.positionMeters));
  const float meters = XMVectorGetX(XMVector3Length(apart));
  if (!(meters > BESIDE_METERS))
  {
    return 1.0f;
  }
  // From the sound toward the ears. Each speed is how fast that one closes in on the other.
  const XMVECTOR toListener = XMVectorScale(apart, 1.0f / meters);
  const float limit = SOUND_METERS_PER_SECOND * FASTEST_SHARE;
  const float emitterCloses =
    std::clamp(XMVectorGetX(XMVector3Dot(XMLoadFloat3(&_emitter.velocityMetersPerSecond), toListener)), -limit, limit);
  const float listenerCloses =
    std::clamp(-XMVectorGetX(XMVector3Dot(XMLoadFloat3(&_listener.velocityMetersPerSecond), toListener)), -limit, limit);
  const float ratio = (SOUND_METERS_PER_SECOND + listenerCloses) / (SOUND_METERS_PER_SECOND - emitterCloses);
  if (!(ratio == ratio))
  {
    return 1.0f;
  }
  return std::clamp(ratio, DOPPLER_LOWEST, DOPPLER_HIGHEST);
}

XMFLOAT3 XM_CALLCONV HeadSpaceOf(const SoundListener& _listener, FXMVECTOR _position) noexcept
{
  const XMVECTOR front = XMLoadFloat3(&_listener.front);
  const XMVECTOR up = XMLoadFloat3(&_listener.up);
  // In a left-handed world the right hand side is up crossed with front.
  const XMVECTOR right = XMVector3Cross(up, front);
  const XMVECTOR apart = XMVectorSubtract(_position, XMLoadFloat3(&_listener.positionMeters));
  return {XMVectorGetX(XMVector3Dot(apart, right)), XMVectorGetX(XMVector3Dot(apart, up)), -XMVectorGetX(XMVector3Dot(apart, front))};
}

float XM_CALLCONV PanOf(const SoundListener& _listener, FXMVECTOR _position) noexcept
{
  const XMFLOAT3 place = HeadSpaceOf(_listener, _position);
  const float meters = std::sqrt(place.x * place.x + place.y * place.y + place.z * place.z);
  if (!(meters > BESIDE_METERS))
  {
    return 0.0f;
  }
  return WIDEST_SOUND_PAN * place.x / meters;
}

float OcclusionGainOf(float _occlusion) noexcept
{
  return 1.0f - (1.0f - OCCLUDED_GAIN) * std::clamp(_occlusion, 0.0f, 1.0f);
}

float OccludedCutoffHertzOf(float _hertz, float _occlusion) noexcept
{
  return _hertz * (1.0f - (1.0f - OCCLUDED_CUTOFF_SHARE) * std::clamp(_occlusion, 0.0f, 1.0f));
}

float EaseToward(float _now, float _target, float _secondsPassed) noexcept
{
  const float step = std::max(_secondsPassed, 0.0f) / OCCLUSION_EASE_SECONDS;
  return _now < _target ? std::min(_now + step, _target) : std::max(_now - step, _target);
}

float ReverbSendAt(const SoundFalloff& _falloff, float _meters) noexcept
{
  return NEAR_REVERB_SEND + (FAR_REVERB_SEND - NEAR_REVERB_SEND) * FadeAt(_falloff, _meters);
}

float LoudnessOf(const SoundListener& _listener, const SoundEmitter& _emitter) noexcept
{
  return _emitter.volume * GainAt(_emitter.falloff, MetersFrom(_listener, XMLoadFloat3(&_emitter.positionMeters)));
}

} // namespace Neuron
