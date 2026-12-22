#include "pch.h"

#include "BodySound.h"

#include "BodyKind.h"

#include <algorithm>
#include <cmath>

using namespace DirectX;

namespace Game
{

namespace
{

// A sound of a body: flat for the player's own, placed at the body for anyone else's.
void Add(SoundUse _use, const SoldierView& _body, bool _own, float _ownVolume, float _otherVolume, std::uint8_t _priority,
         const Neuron::SoundListener& _listener, const SoundTable& _table, std::vector<SoundCue>& _outCues)
{
  const SoundSetting& setting = _table.Of(_use);
  if (_own)
  {
    _outCues.push_back(
      {.sound = _use, .placed = false, .flat = {.volume = _ownVolume * setting.volume, .pitch = setting.pitch}, .emitter = {}});
    return;
  }
  const SoundCue cue{.sound = _use,
                     .placed = true,
                     .flat = {},
                     .emitter = {.positionMeters = _body.feet,
                                 .volume = _otherVolume * setting.volume,
                                 .pitch = setting.pitch,
                                 .falloff = setting.falloff,
                                 .priority = _priority}};
  if (Neuron::LoudnessOf(_listener, cue.emitter) > 0.0f)
  {
    _outCues.push_back(cue);
  }
}

} // namespace

void BodySounds::Follow(std::span<const SoldierView> _bodies, SoldierId _own, const Neuron::SoundListener& _listener,
                        const SoundTable& _table, std::vector<SoundCue>& _outCues)
{
  _outCues.clear();
  for (Body& body : m_bodies)
  {
    body.seen = false;
  }
  for (const SoldierView& view : _bodies)
  {
    auto known = std::find_if(m_bodies.begin(), m_bodies.end(), [&view](const Body& _body) { return _body.id == view.id; });
    const bool standing = view.platingPoints > 0.0f;
    const bool windingUp = view.windUp > 0.0f;
    if (known == m_bodies.end())
    {
      m_bodies.push_back({.id = view.id, .feet = view.feet, .dashing = view.dashing, .windingUp = windingUp, .seen = true});
      continue;
    }
    Body& body = *known;
    body.seen = true;
    const bool own = view.id == _own;
    const bool runner = view.kind == BodyKind::Runner;
    const XMVECTOR moved = XMVectorSubtract(XMLoadFloat3(&view.feet), XMLoadFloat3(&body.feet));
    const float along = XMVectorGetX(XMVector3Length(XMVectorSetY(moved, 0.0f)));
    const float rise = std::abs(XMVectorGetY(moved));
    body.feet = view.feet;
    if (!standing)
    {
      body.metersSinceStep = 0.0f;
      body.dashing = view.dashing;
      body.windingUp = windingUp;
      continue;
    }
    if (view.dashing && !body.dashing)
    {
      Add(SoundUse::Dash, view, own, OWN_DASH_VOLUME, OTHER_DASH_VOLUME, SHOT_PRIORITY, _listener, _table, _outCues);
    }
    if (windingUp && !body.windingUp)
    {
      Add(SoundUse::RunnerWindUp, view, false, 0.0f, RUNNER_WIND_UP_VOLUME, FALL_PRIORITY, _listener, _table, _outCues);
    }
    body.dashing = view.dashing;
    body.windingUp = windingUp;
    // Feet land while a body walks or runs on the ground: not in a dash, not in the air, and not when it was put somewhere.
    if (view.dashing || along > FARTHEST_STEP_IN_A_FRAME_METERS || rise > along * STEEPEST_WALK)
    {
      body.metersSinceStep = 0.0f;
      continue;
    }
    body.metersSinceStep += along;
    const float stride = runner ? RUNNER_STRIDE_METERS : SOLDIER_STRIDE_METERS;
    if (body.metersSinceStep >= stride)
    {
      body.metersSinceStep = std::fmod(body.metersSinceStep, stride);
      Add(runner ? SoundUse::RunnerStep : SoundUse::Footstep, view, own, OWN_FOOTSTEP_VOLUME, OTHER_FOOTSTEP_VOLUME, HIT_PRIORITY,
          _listener, _table, _outCues);
    }
  }
  std::erase_if(m_bodies, [](const Body& _body) { return !_body.seen; });
}

} // namespace Game
