#include "pch.h"

#include "CombatAudio.h"

#include "SoundOcclusion.h"

#include <algorithm>

namespace Game
{

CombatAudio::CombatAudio(Neuron::SoundDevice& _device, const Arena& _arena)
  : m_device(&_device)
{
  m_device->SetOcclusionProbe(
    [arena = &_arena](const DirectX::XMFLOAT3& _earsMeters, const DirectX::XMFLOAT3& _placeMeters)
    { return OcclusionBetween(*arena, DirectX::XMLoadFloat3(&_earsMeters), DirectX::XMLoadFloat3(&_placeMeters)); });
  for (std::size_t index = 0; index < COMBAT_SOUND_COUNT; ++index)
  {
    m_clips[index] = m_device->AddClip(MakeCombatSound(static_cast<CombatSound>(index)));
  }
  m_humClip = m_device->AddClip(MakeBoltHum());
}

void CombatAudio::Update(const Neuron::SoundListener& _listener, float _secondsPassed)
{
  m_listener = _listener;
  if (m_device->IsSilent())
  {
    return;
  }
  // A frame in which nobody said where the bolts are is a frame in which nothing is drawn: no hum is left hanging.
  if (!m_followedBolts)
  {
    StopHums();
  }
  m_followedBolts = false;
  m_device->SetListener(_listener);
  if (m_circleStop < CIRCLE_STOPS)
  {
    m_secondsToNextStop -= _secondsPassed;
    if (m_secondsToNextStop <= 0.0f)
    {
      m_device->PlayAt(m_clips[static_cast<std::size_t>(CombatSound::Hit)],
                       {.positionMeters = CircleStopAt(_listener, m_circleStop), .falloff = FALL_FALLOFF, .priority = FALL_PRIORITY});
      ++m_circleStop;
      m_secondsToNextStop = CIRCLE_STOP_SECONDS;
    }
  }
  m_device->Update(_secondsPassed);
}

void CombatAudio::Play(std::span<const CombatEvent> _events, SoldierId _own)
{
  if (m_device->IsSilent())
  {
    return;
  }
  CuesOf(_events, _own, m_listener, m_cues);
  for (const SoundCue& cue : m_cues)
  {
    const std::size_t clip = m_clips[static_cast<std::size_t>(cue.sound)];
    if (cue.placed)
    {
      m_device->PlayAt(clip, cue.emitter);
    }
    else
    {
      m_device->Play(clip, cue.flat);
    }
  }
}

void CombatAudio::FollowBolts(std::span<const CombatEffects::Bolt> _bolts, SoldierId _own)
{
  m_followedBolts = true;
  if (m_device->IsSilent())
  {
    return;
  }
  m_boltSounds.Follow(_bolts, _own, m_listener, m_boltChanges);
  for (Hum& hum : m_hums)
  {
    hum.named = false;
  }
  for (const BoltSoundChange& change : m_boltChanges)
  {
    if (change.kind == BoltSoundKind::Strike)
    {
      m_device->PlayAt(m_clips[static_cast<std::size_t>(CombatSound::BoltStrike)], change.emitter);
      continue;
    }
    const auto known = std::find_if(m_hums.begin(), m_hums.end(), [&change](const Hum& _hum) { return _hum.serial == change.serial; });
    if (known != m_hums.end() && m_device->IsSounding(known->sound))
    {
      m_device->Move(known->sound, change.emitter);
      known->named = true;
      continue;
    }
    // New, or it lost its voice to something louder: ask for one. Without one it is asked for again next frame.
    const Neuron::SoundHandle sound = m_device->PlayLoopAt(m_humClip, change.emitter);
    if (known != m_hums.end())
    {
      known->sound = sound;
      known->named = true;
    }
    else
    {
      m_hums.push_back({.serial = change.serial, .sound = sound, .named = true});
    }
  }
  // A hum that no bolt named has ended: the bolt hit, struck, died or flew out of hearing.
  for (const Hum& hum : m_hums)
  {
    if (!hum.named)
    {
      m_device->Stop(hum.sound);
    }
  }
  std::erase_if(m_hums, [](const Hum& _hum) { return !_hum.named; });
}

void CombatAudio::StopHums() noexcept
{
  for (const Hum& hum : m_hums)
  {
    m_device->Stop(hum.sound);
  }
  m_hums.clear();
}

void CombatAudio::StartCircle() noexcept
{
  m_circleStop = 0;
  m_secondsToNextStop = 0.0f;
}

} // namespace Game
