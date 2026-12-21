#include "pch.h"

#include "CombatAudio.h"

namespace Game
{

CombatAudio::CombatAudio(Neuron::SoundDevice& _device)
  : m_device(&_device)
{
  for (std::size_t index = 0; index < COMBAT_SOUND_COUNT; ++index)
  {
    m_clips[index] = m_device->AddClip(MakeCombatSound(static_cast<CombatSound>(index)));
  }
}

void CombatAudio::Play(std::span<const CombatEvent> _events, const SoundListener& _listener)
{
  if (m_device->IsSilent())
  {
    return;
  }
  CuesOf(_events, _listener, m_cues);
  for (const SoundCue& cue : m_cues)
  {
    m_device->Play(m_clips[static_cast<std::size_t>(cue.sound)], cue.play);
  }
}

} // namespace Game
