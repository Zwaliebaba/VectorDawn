#pragma once

#include "Arena.h"
#include "BoltSound.h"
#include "CombatEffects.h"
#include "CombatEvent.h"
#include "CombatSound.h"
#include "SoundCue.h"
#include "SoundDevice.h"
#include "SoundSpace.h"

#include <array>
#include <cstddef>
#include <cstdint>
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

  /// Once a frame, after the effects have been advanced: the bolts as they are drawn, so that each one of
  /// another soldier's hums where it flies and one that ends on something solid is heard to strike.
  /// In a frame without this call the hums stop.
  void FollowBolts(std::span<const CombatEffects::Bolt> _bolts, SoldierId _own);

  /// Start the check for the ears from its first stop.
  void StartCircle() noexcept;

private:
  // A bolt that hums, and the sound that is its hum.
  struct Hum
  {
    std::uint32_t serial = 0;
    Neuron::SoundHandle sound;
    bool named = false; // by this frame's bolts
  };

  void StopHums() noexcept;

  Neuron::SoundDevice* m_device;
  std::array<std::size_t, COMBAT_SOUND_COUNT> m_clips{};
  std::size_t m_humClip = 0;
  std::vector<SoundCue> m_cues;
  BoltSounds m_boltSounds;
  std::vector<BoltSoundChange> m_boltChanges;
  std::vector<Hum> m_hums;
  bool m_followedBolts = false; // since the last `Update`
  Neuron::SoundListener m_listener;
  std::size_t m_circleStop = CIRCLE_STOPS; // past the last one: not running
  float m_secondsToNextStop = 0.0f;
};

} // namespace Game
