#include "pch.h"

#include "SoundCue.h"

#include "Motion.h"

#include <algorithm>
#include <cmath>

using namespace DirectX;

namespace Game
{

namespace
{

// What one step's cues are made with.
struct Maker
{
  const SoundTable* table;
  std::vector<SoundCue>* cues;

  void Flat(SoundUse _use, float _volume, float _pitch = 1.0f) const
  {
    const SoundSetting& setting = table->Of(_use);
    cues->push_back(
      {.sound = _use, .placed = false, .flat = {.volume = _volume * setting.volume, .pitch = _pitch * setting.pitch}, .emitter = {}});
  }

  void Placed(SoundUse _use, const XMFLOAT3& _position, float _volume, std::uint8_t _priority) const
  {
    const SoundSetting& setting = table->Of(_use);
    cues->push_back({.sound = _use,
                     .placed = true,
                     .flat = {},
                     .emitter = {.positionMeters = _position,
                                 .volume = _volume * setting.volume,
                                 .pitch = setting.pitch,
                                 .falloff = setting.falloff,
                                 .priority = _priority}});
  }
};

// What one event sounds like to this player. Most events are one sound; a few are two.
void AddCuesOf(const CombatEvent& _event, SoldierId _own, const Maker& _make)
{
  const bool byOwn = _event.source == _own;
  const bool onOwn = _event.target == _own;
  switch (_event.kind)
  {
  case CombatEventKind::Fired:
  {
    if (_event.weapon == WeaponKind::Strike)
    {
      // A blow is heard from where it is struck, also by the one it is meant for: it comes from outside.
      _make.Placed(SoundUse::RunnerStrike, _event.position, RUNNER_STRIKE_VOLUME, SHOT_PRIORITY);
      return;
    }
    const SoundUse shot = _event.weapon == WeaponKind::PulseRifle ? SoundUse::PulseRifleShot : SoundUse::AutorifleShot;
    if (byOwn)
    {
      _make.Flat(shot, OWN_SHOT_VOLUME);
    }
    else
    {
      _make.Placed(shot, _event.position, OTHER_SHOT_VOLUME, SHOT_PRIORITY);
    }
    return;
  }
  case CombatEventKind::Hit:
  {
    // Which layer the shot met is heard: a shield rings, plating clanks.
    const SoundUse hit = _event.onShield ? SoundUse::HitShield : SoundUse::HitPlating;
    if (onOwn)
    {
      _make.Flat(hit, HIT_TAKEN_VOLUME, HIT_TAKEN_PITCH);
    }
    else if (byOwn)
    {
      _make.Flat(hit, HIT_CONFIRMED_VOLUME, _event.toHead ? HEAD_HIT_PITCH : 1.0f);
    }
    else
    {
      _make.Placed(hit, _event.position, OTHER_HIT_VOLUME, HIT_PRIORITY);
    }
    return;
  }
  case CombatEventKind::ShieldBroke:
  case CombatEventKind::Killed:
  {
    const SoundUse fall = _event.kind == CombatEventKind::ShieldBroke ? SoundUse::ShieldBreak : SoundUse::Death;
    if (onOwn)
    {
      _make.Flat(fall, FALL_VOLUME);
      return;
    }
    _make.Placed(fall, _event.position, FALL_VOLUME, FALL_PRIORITY);
    if (byOwn)
    {
      _make.Flat(fall, OWN_DOING_VOLUME);
    }
    return;
  }
  }
}

// How much a cue matters when a step has too many: the player's own before all others, then by how loud.
[[nodiscard]] float WeightOf(const SoundCue& _cue, const Neuron::SoundListener& _listener) noexcept
{
  constexpr float OWN_WEIGHT = 2.0f; // above anything a placed sound can reach
  return _cue.placed ? Neuron::LoudnessOf(_listener, _cue.emitter) : OWN_WEIGHT + _cue.flat.volume;
}

} // namespace

Neuron::SoundListener XM_CALLCONV ListenerAt(FXMVECTOR _feet, FXMVECTOR _velocity, float _yawRadians, float _pitchRadians) noexcept
{
  const XMVECTOR front = AimOf(_yawRadians, _pitchRadians);
  const XMVECTOR right = AcrossOf(FacingOf(_yawRadians));
  Neuron::SoundListener listener;
  XMStoreFloat3(&listener.positionMeters, XMVectorAdd(_feet, XMVectorSet(0.0f, EAR_HEIGHT_METERS, 0.0f, 0.0f)));
  XMStoreFloat3(&listener.velocityMetersPerSecond, _velocity);
  XMStoreFloat3(&listener.front, front);
  // In a left-handed world up is front crossed with right.
  XMStoreFloat3(&listener.up, XMVector3Cross(front, right));
  return listener;
}

XMFLOAT3 CircleStopAt(const Neuron::SoundListener& _listener, std::size_t _stop) noexcept
{
  const XMVECTOR front = XMLoadFloat3(&_listener.front);
  const XMVECTOR up = XMLoadFloat3(&_listener.up);
  // In a left-handed world the right hand side is up crossed with front.
  const XMVECTOR right = XMVector3Cross(up, front);
  XMVECTOR toward = front;
  if (_stop < CIRCLE_LEVEL_STOPS)
  {
    const float turnRadians = XM_2PI * static_cast<float>(_stop) / static_cast<float>(CIRCLE_LEVEL_STOPS);
    toward = XMVectorAdd(XMVectorScale(front, std::cos(turnRadians)), XMVectorScale(right, std::sin(turnRadians)));
  }
  else if (_stop < CIRCLE_STOPS)
  {
    const float riseRadians = XM_PI * static_cast<float>(_stop - CIRCLE_LEVEL_STOPS) / static_cast<float>(CIRCLE_OVERHEAD_STOPS - 1);
    toward = XMVectorAdd(XMVectorScale(front, std::cos(riseRadians)), XMVectorScale(up, std::sin(riseRadians)));
  }
  XMFLOAT3 place{};
  XMStoreFloat3(&place, XMVectorAdd(XMLoadFloat3(&_listener.positionMeters), XMVectorScale(toward, CIRCLE_METERS)));
  return place;
}

void CuesOf(std::span<const CombatEvent> _events, SoldierId _own, const Neuron::SoundListener& _listener, const SoundTable& _table,
            std::vector<SoundCue>& _outCues)
{
  _outCues.clear();
  const Maker make{.table = &_table, .cues = &_outCues};
  for (const CombatEvent& event : _events)
  {
    AddCuesOf(event, _own, make);
  }
  // A placed sound too far off to be heard is not worth a place in the step.
  std::erase_if(_outCues,
                [&_listener](const SoundCue& _cue) { return _cue.placed && !(Neuron::LoudnessOf(_listener, _cue.emitter) > 0.0f); });
  if (_outCues.size() > MAX_CUES_PER_STEP)
  {
    // Stable, so that what is kept of equal sounds does not depend on the sort.
    std::stable_sort(_outCues.begin(), _outCues.end(),
                     [&_listener](const SoundCue& _a, const SoundCue& _b) { return WeightOf(_a, _listener) > WeightOf(_b, _listener); });
    _outCues.resize(MAX_CUES_PER_STEP);
  }
}

} // namespace Game
