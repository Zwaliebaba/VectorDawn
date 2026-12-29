#pragma once

#include "SoundSpace.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace Game
{

/// What a sound is used for. The code decides when each is heard and whether it runs round; which files
/// are played for it, how loud, how high and how far it carries is in `sounds.json` (ADR-038).
enum class SoundUse : std::uint8_t
{
  PulseRifleShot,
  AutorifleShot,
  HitShield,  // a shot landing on a shield
  HitPlating, // a shot landing on plating
  ShieldBreak,
  Death,
  BoltStrike, // a bolt ending on the ground or on cover
  BoltHum,    // a bolt in flight; it runs round
  Music,      // when nobody is being fought; it runs round, and has no place
  Footstep,   // a soldier's boot landing
  Dash,
  RunnerStep,        // a runner's foot landing
  RunnerWindUp,      // a runner drawing back for a blow: the warning
  RunnerStrike,      // the blow itself
  CaseLatched,       // the player's case locking onto the harness (ADR-109)
  CaseReleased,      // the player putting it down
  PrinterActivation, // a fabricator that has started on the pack that comes for the player
  GeneratorAttacked  // a soldier shutting off a generator that the player started
};

inline constexpr std::size_t SOUND_USE_COUNT = 18;

/// The name a use goes by in `sounds.json`.
[[nodiscard]] std::string_view NameOf(SoundUse _use) noexcept;

/// What `sounds.json` says of one use.
struct SoundSetting
{
  /// The files to play, each a name in the folder of the table. With more than one, one is picked each
  /// time and never the same twice running. With none, the sound is the one the code makes.
  std::vector<std::string> files;
  float volume = 1.0f;          // times what the moment calls for: a far shot is quieter than a near one either way
  float pitch = 1.0f;           // the speed it plays at
  float pitchSpread = 0.0f;     // each playing is this share higher or lower at most, at random
  Neuron::SoundFalloff falloff; // how far it carries when it has a place
};

/// The widest a setting may go. A number outside is put right and reported.
inline constexpr float MOST_SOUND_VOLUME = 2.0f;
inline constexpr float LOWEST_SET_PITCH = 0.5f;
inline constexpr float HIGHEST_SET_PITCH = 2.0f;
inline constexpr float MOST_PITCH_SPREAD = 0.25f;
inline constexpr float FARTHEST_SOUND_METERS = 2000.0f;
inline constexpr std::size_t MOST_SOUND_FILES = 8;

/// The version of the table this code reads.
inline constexpr int SOUND_TABLE_VERSION = 1;

/// The settings of every use. As it is made it holds what the code would do with no table at all:
/// no files, so every sound is the one made in code, at the distances the code has always used.
class SoundTable
{
public:
  SoundTable();

  [[nodiscard]] const SoundSetting& Of(SoundUse _use) const noexcept
  {
    return m_settings[static_cast<std::size_t>(_use)];
  }
  [[nodiscard]] SoundSetting& Of(SoundUse _use) noexcept
  {
    return m_settings[static_cast<std::size_t>(_use)];
  }

private:
  std::array<SoundSetting, SOUND_USE_COUNT> m_settings;
};

/// The table in the text of a `sounds.json`. A person writes that file, so everything wrong with it is
/// said, in `_outProblems`, and nothing wrong with it stops the game: what cannot be read stays as the
/// code has it. A text that is not JSON, or of another version, leaves the whole table as the code has it.
[[nodiscard]] SoundTable ReadSoundTable(std::string_view _json, std::vector<std::string>& _outProblems);

/// The file the table is read from, in the folder of the sounds.
inline constexpr const char* SOUND_TABLE_FILE = "sounds.json";

/// The deployed folder that holds the sounds, looked for under `_start` and every folder above it.
/// Empty when no Assets/Sounds with a table in it is found.
[[nodiscard]] std::filesystem::path FindSoundDirectory(const std::filesystem::path& _start);

/// The table of the folder `_directory`. Without the file it is the table the code has, and that is a problem said.
[[nodiscard]] SoundTable LoadSoundTable(const std::filesystem::path& _directory, std::vector<std::string>& _outProblems);

/// Which of `_count` files to play next, when `_last` was played before and `_roll` is any number:
/// never `_last` again while there is another. `_last` may be past the end, for the first time.
[[nodiscard]] constexpr std::size_t NextVariant(std::size_t _count, std::size_t _last, std::uint32_t _roll) noexcept
{
  if (_count < 2)
  {
    return 0;
  }
  if (_last >= _count)
  {
    return _roll % _count;
  }
  return (_last + 1 + _roll % (_count - 1)) % _count;
}

/// The music is for when nobody is being fought. A client is not told that there is a fight; what it does
/// know is when something of one last happened: a shot, a hit, a shield or a soldier going. This long
/// after the last of those it is calm again. A starting value.
inline constexpr float MUSIC_CALM_AFTER_SECONDS = 8.0f;

[[nodiscard]] constexpr bool IsCalmAfter(float _secondsSinceFight) noexcept
{
  return _secondsSinceFight >= MUSIC_CALM_AFTER_SECONDS;
}

/// How long the music takes to go when a fight starts, and to come back when it is over. Starting values.
inline constexpr float MUSIC_OUT_SECONDS = 1.5f;
inline constexpr float MUSIC_IN_SECONDS = 5.0f;

/// How loud the music is a moment later: on its way to all there when it is `_calm`, to nothing when not.
[[nodiscard]] constexpr float MusicLevelAfter(float _level, bool _calm, float _secondsPassed) noexcept
{
  const float next = _calm ? _level + _secondsPassed / MUSIC_IN_SECONDS : _level - _secondsPassed / MUSIC_OUT_SECONDS;
  return next < 0.0f ? 0.0f : next > 1.0f ? 1.0f : next;
}

} // namespace Game
