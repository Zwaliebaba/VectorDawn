#pragma once

#include "CombatEvent.h"
#include "CombatSound.h"
#include "SoundCue.h"
#include "SoundDevice.h"

#include <array>
#include <cstddef>
#include <span>
#include <vector>

namespace Game
{

/// The fight made audible (ADR-021): it makes the clips once, and then plays each step's events.
class CombatAudio
{
public:
  /// Makes every combat sound and hands it to `_device`, which the caller keeps alive for as long as this is used.
  explicit CombatAudio(Neuron::SoundDevice& _device);

  /// Play what happened in one step. Call it once for each step of the client, with `GameClient::Events()`:
  /// an event played twice is heard twice.
  void Play(std::span<const CombatEvent> _events, const SoundListener& _listener);

private:
  Neuron::SoundDevice* m_device;
  std::array<std::size_t, COMBAT_SOUND_COUNT> m_clips{};
  std::vector<SoundCue> m_cues;
};

} // namespace Game
