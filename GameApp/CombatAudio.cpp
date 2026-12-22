#include "pch.h"

#include "CombatAudio.h"

#include "SoundOcclusion.h"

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
}

void CombatAudio::Update(const Neuron::SoundListener& _listener, float _secondsPassed)
{
  m_listener = _listener;
  if (m_device->IsSilent())
  {
    return;
  }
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

void CombatAudio::StartCircle() noexcept
{
  m_circleStop = 0;
  m_secondsToNextStop = 0.0f;
}

} // namespace Game
