#pragma once

#include "Arena.h"
#include "BodySound.h"
#include "BoltSound.h"
#include "CombatEffects.h"
#include "CombatEvent.h"
#include "CombatSound.h"
#include "SoundCue.h"
#include "SoundDevice.h"
#include "SoundSpace.h"
#include "SoundTable.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <random>
#include <span>
#include <string>
#include <vector>

namespace Game
{

/// The fight made audible (ADR-021, ADR-026, ADR-038): it gets the clips once, from files where the table
/// names them and made in code where it does not, and then plays each step's events, the player's own flat
/// and everything else from where it happened.
class CombatAudio
{
public:
  /// Reads the files `_table` names from `_directory` and hands them to `_device`; a use left without a
  /// clip gets the sound made in code. The ground and the cover of `_arena` muffle what they stand in
  /// front of. The caller keeps the device and the arena alive for as long as the device is used.
  CombatAudio(Neuron::SoundDevice& _device, const Arena& _arena, SoundTable _table = {}, const std::filesystem::path& _directory = {});

  /// What was wrong with the files, one line each: a file not found, not a WAV that is read, or with two
  /// channels where one is needed. None of it stops a sound from being heard.
  [[nodiscard]] const std::vector<std::string>& Problems() const noexcept
  {
    return m_problems;
  }

  /// Once a frame, before anything is played in it: where the ears are now, and how long the frame took.
  void Update(const Neuron::SoundListener& _listener, float _secondsPassed);

  /// Play what happened in one step. Call it once for each step of the client, with `GameClient::Events()`:
  /// an event played twice is heard twice. `_own` is the player's soldier.
  void Play(std::span<const CombatEvent> _events, SoldierId _own);

  /// Once a frame, after the effects have been advanced: the bolts as they are drawn, so that each one of
  /// another soldier's hums where it flies and one that ends on something solid is heard to strike.
  /// In a frame without this call the hums stop.
  void FollowBolts(std::span<const CombatEffects::Bolt> _bolts, SoldierId _own);

  /// Once a frame: everyone that is drawn, the player's own soldier among them, so that feet are heard to
  /// land, a dash to start and a runner to draw back for its blow (ADR-039).
  void FollowBodies(std::span<const SoldierView> _bodies, SoldierId _own);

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

  // The clips of one use, and which of them was played last.
  struct Clips
  {
    std::vector<std::size_t> clips;
    std::size_t last = static_cast<std::size_t>(-1);
  };

  void StopHums() noexcept;
  void PlayCues();
  void AddClipsOf(SoundUse _use, const std::filesystem::path& _directory);
  [[nodiscard]] std::size_t NextClipOf(SoundUse _use) noexcept;
  [[nodiscard]] float SpreadPitchOf(SoundUse _use, float _pitch) noexcept;

  Neuron::SoundDevice* m_device;
  SoundTable m_table;
  std::array<Clips, SOUND_USE_COUNT> m_clips;
  std::vector<std::string> m_problems;
  std::minstd_rand m_dice;                              // which file, and how much higher or lower: nothing that has to be the same twice
  float m_secondsSinceFight = MUSIC_CALM_AFTER_SECONDS; // since anything of a fight was last heard
  float m_musicLevel = 0.0f;
  std::vector<SoundCue> m_cues;
  BoltSounds m_boltSounds;
  BodySounds m_bodySounds;
  std::vector<BoltSoundChange> m_boltChanges;
  std::vector<Hum> m_hums;
  bool m_followedBolts = false; // since the last `Update`
  Neuron::SoundListener m_listener;
  std::size_t m_circleStop = CIRCLE_STOPS; // past the last one: not running
  float m_secondsToNextStop = 0.0f;
};

} // namespace Game
