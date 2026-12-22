#pragma once

#include <DirectXMath.h>

#include "CombatEffects.h"
#include "CombatEvent.h"
#include "SoundSpace.h"
#include "SoundTable.h"

#include <cstdint>
#include <span>
#include <vector>

namespace Game
{

// What bolts in flight sound like (ADR-029). A bolt is not on the wire; `CombatEffects` flies each one
// from the event that says it was fired, and the sound follows the bolt as it is drawn.

// Starting values, to be tuned by ear. The distances are what holds without a `sounds.json` (ADR-038).

/// A bolt hums as it flies, and is heard only when it comes close: the sound is the bolt passing, not the bolt.
inline constexpr Neuron::SoundFalloff BOLT_HUM_FALLOFF{.fullMeters = 3.0f, .silentMeters = 45.0f};
inline constexpr float BOLT_HUM_VOLUME = 0.7f;
/// A bolt ending on the ground or on cover.
inline constexpr Neuron::SoundFalloff BOLT_STRIKE_FALLOFF{.fullMeters = 4.0f, .silentMeters = 80.0f};
inline constexpr float BOLT_STRIKE_VOLUME = 0.7f;

/// What the sounds of the bolts have to do this frame.
enum class BoltSoundKind : std::uint8_t
{
  Hum,   // this bolt hums from here: start its sound, or move it
  Strike // a bolt ended on something solid here
};

struct BoltSoundChange
{
  BoltSoundKind kind = BoltSoundKind::Hum;
  std::uint32_t serial = 0; // which bolt, for a hum
  Neuron::SoundEmitter emitter;
};

/// Follows the bolts from one frame to the next and says what is to be heard of them.
class BoltSounds
{
public:
  /// What this frame's bolts call for, for the player whose soldier is `_own`. Replaces `_outChanges`.
  /// Every bolt of another soldier that is in flight and within hearing hums; the player's own do not,
  /// since they only ever fly away. A bolt that was in flight a frame ago and has since ended on the
  /// ground or on cover strikes, whoever fired it. A hum that is not named again has ended. How loud,
  /// how high and how far a hum and a strike carry is `_table`'s to say.
  void Follow(std::span<const CombatEffects::Bolt> _bolts, SoldierId _own, const Neuron::SoundListener& _listener, const SoundTable& _table,
              std::vector<BoltSoundChange>& _outChanges);

private:
  std::vector<std::uint32_t> m_flying; // the bolts in flight a frame ago
  std::vector<std::uint32_t> m_flyingNow;
};

} // namespace Game
