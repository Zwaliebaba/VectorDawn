#include "pch.h"

#include "SoundCue.h"

#include <algorithm>
#include <cmath>

namespace Game
{

namespace
{

// Closer than this a sound has no side.
constexpr float BESIDE_METERS = 0.5f;

// A sound out in the world: quieter with distance, and to the side it comes from.
[[nodiscard]] Neuron::SoundPlay PlayAt(const SoundListener& _listener, const Neuron::Vec3& _position, float _volume) noexcept
{
  return {.volume = _volume * VolumeAt(Neuron::Length(_position - _listener.positionMeters)), .pan = PanOf(_listener, _position)};
}

// What one event sounds like to this listener.
[[nodiscard]] SoundCue CueOf(const CombatEvent& _event, const SoundListener& _listener) noexcept
{
  const bool byOwn = _event.source == _listener.own;
  const bool onOwn = _event.target == _listener.own;
  switch (_event.kind)
  {
  case CombatEventKind::Fired:
  {
    const CombatSound shot = _event.weapon == WeaponKind::PulseRifle ? CombatSound::PulseRifleShot : CombatSound::AutorifleShot;
    if (byOwn)
    {
      return {.sound = shot, .play = {.volume = OWN_SHOT_VOLUME}};
    }
    return {.sound = shot, .play = PlayAt(_listener, _event.position, OTHER_SHOT_VOLUME)};
  }
  case CombatEventKind::Hit:
    if (onOwn)
    {
      return {.sound = CombatSound::Hit, .play = {.volume = HIT_TAKEN_VOLUME, .pitch = HIT_TAKEN_PITCH}};
    }
    if (byOwn)
    {
      return {.sound = CombatSound::Hit, .play = {.volume = HIT_CONFIRMED_VOLUME, .pitch = _event.toHead ? HEAD_HIT_PITCH : 1.0f}};
    }
    return {.sound = CombatSound::Hit, .play = PlayAt(_listener, _event.position, OTHER_HIT_VOLUME)};
  case CombatEventKind::ShieldBroke:
  case CombatEventKind::Killed:
  {
    const CombatSound fall = _event.kind == CombatEventKind::ShieldBroke ? CombatSound::ShieldBreak : CombatSound::Death;
    if (onOwn)
    {
      return {.sound = fall, .play = {.volume = FALL_VOLUME}};
    }
    SoundCue cue{.sound = fall, .play = PlayAt(_listener, _event.position, FALL_VOLUME)};
    if (byOwn)
    {
      // The player has to hear that a shield went, however far off: it is the moment to change weapons.
      cue.play.volume = std::max(cue.play.volume, OWN_DOING_LEAST_VOLUME);
    }
    return cue;
  }
  }
  return {.sound = CombatSound::Hit, .play = {.volume = 0.0f}};
}

} // namespace

float VolumeAt(float _meters) noexcept
{
  if (!(_meters < HEARING_METERS))
  {
    return 0.0f;
  }
  return HALF_VOLUME_METERS / (HALF_VOLUME_METERS + std::max(_meters, 0.0f));
}

float PanOf(const SoundListener& _listener, const Neuron::Vec3& _position) noexcept
{
  const float acrossX = _position.x - _listener.positionMeters.x;
  const float acrossZ = _position.z - _listener.positionMeters.z;
  const float meters = std::sqrt(acrossX * acrossX + acrossZ * acrossZ);
  if (meters < BESIDE_METERS)
  {
    return 0.0f;
  }
  // The listener's right, level with the ground (ADR-007).
  const float rightX = std::cos(_listener.yawRadians);
  const float rightZ = -std::sin(_listener.yawRadians);
  return WIDEST_PAN * (acrossX * rightX + acrossZ * rightZ) / meters;
}

void CuesOf(std::span<const CombatEvent> _events, const SoundListener& _listener, std::vector<SoundCue>& _outCues)
{
  _outCues.clear();
  for (const CombatEvent& event : _events)
  {
    const SoundCue cue = CueOf(event, _listener);
    if (cue.play.volume > 0.0f)
    {
      _outCues.push_back(cue);
    }
  }
  if (_outCues.size() > MAX_CUES_PER_STEP)
  {
    // Stable, so that what is kept of equally loud sounds does not depend on the sort.
    std::stable_sort(_outCues.begin(), _outCues.end(),
                     [](const SoundCue& _a, const SoundCue& _b) { return _a.play.volume > _b.play.volume; });
    _outCues.resize(MAX_CUES_PER_STEP);
  }
}

} // namespace Game
