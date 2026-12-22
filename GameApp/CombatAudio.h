#pragma once

#include "Arena.h"
#include "CombatEvent.h"
#include "CombatSound.h"
#include "SoundCue.h"
#include "SoundDevice.h"
#include "SoundSpace.h"

#include <array>
#include <cstddef>
#include <span>
#include <vector>

namespace Game
{

/// The fight made audible (ADR-021, ADR-026): it makes the clips once, and then plays each step's events,
/// the player's own flat and everything else from where it happened.
class CombatAudio
{
public:
  /// Makes every combat sound and hands it to `_device`. The ground and the cover of `_arena` muffle what
  /// they stand in front of. The caller keeps both alive for as long as the device is used.
  CombatAudio(Neuron::SoundDevice& _device, const Arena& _arena);

  /// Once a frame, before anything is played in it: where the ears are now, and how long the frame took.
  void Update(const Neuron::SoundListener& _listener, float _secondsPassed);

  /// Play what happened in one step. Call it once for each step of the client, with `GameClient::Events()`:
  /// an event played twice is heard twice. `_own` is the player's soldier.
  void Play(std::span<const CombatEvent> _events, SoldierId _own);

  /// Start the check for the ears from its first stop.
  void StartCircle() noexcept;

private:
  Neuron::SoundDevice* m_device;
  std::array<std::size_t, COMBAT_SOUND_COUNT> m_clips{};
  std::vector<SoundCue> m_cues;
  Neuron::SoundListener m_listener;
  std::size_t m_circleStop = CIRCLE_STOPS; // past the last one: not running
  float m_secondsToNextStop = 0.0f;
};

} // namespace Game
