#pragma once

#include "Arena.h"
#include "CombatEvent.h"
#include "Order.h"
#include "SoundCue.h"
#include "SoundSpace.h"
#include "SoundTable.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace Game
{

// The sounds that say what an order has set going (ADR-109): the case locking onto the harness and coming off it,
// a fabricator starting on the pack that comes for the player, and a generator that is being shut off. Each is read
// off two boards that follow each other, so nothing is heard of what a client only finds when it comes.

// Starting values, to be tuned by ear. The distances are what holds without a `sounds.json`.

/// The case is in the player's own hands, so it is flat, and quieter than the player's own shield breaking.
inline constexpr float CASE_LATCHED_VOLUME = 0.6f;
inline constexpr float CASE_RELEASED_VOLUME = 0.5f;
/// The fabricators of the deployed land stand 69 to 262 m from the cases they answer to.
inline constexpr Neuron::SoundFalloff PRINTER_ACTIVATION_FALLOFF{.fullMeters = 120.0f, .silentMeters = 700.0f};
inline constexpr float PRINTER_ACTIVATION_VOLUME = 0.7f;
/// Heard all over the island of the generators, which is 210 m across.
inline constexpr Neuron::SoundFalloff GENERATOR_ATTACKED_FALLOFF{.fullMeters = 35.0f, .silentMeters = 260.0f};
inline constexpr float GENERATOR_ATTACKED_VOLUME = 0.32f;
/// How long after a warning the same generator warns again, while it is still being shut off. That takes three
/// seconds, so it warns twice before it is off. A soldier that steps away and back does not warn sooner.
inline constexpr float GENERATOR_ATTACKED_EVERY_SECONDS = 1.6f;

/// Where the pack of a Recover order was released from. This is the shape of what the server has to add to the board
/// (ADR-109). Until it does, nobody fills it in.
struct PackRelease
{
  bool isOut = false; // from the first lift of the case until the order ends
  float xMeters = 0.0f;
  float zMeters = 0.0f;
};

/// What the client knows in one of its steps.
struct DangerView
{
  const OrderBoard* board = nullptr;
  PackRelease pack;
  SoldierId own = 0;
  bool isAlive = false; // the player's soldier, as of the newest snapshot
  float secondsPassed = 0.0f;
};

/// Follows the board from one step to the next and says what is to be heard of it.
class DangerSounds
{
public:
  /// The sounds of this step. Replaces `_outCues`. The first board there is, one for another soldier, and one of
  /// another order than the last make no sound, and neither does anything while the player's soldier has fallen.
  void Follow(const DangerView& _view, const Arena& _arena, const Neuron::SoundListener& _listener, const SoundTable& _table,
              std::vector<SoundCue>& _outCues);

private:
  static constexpr std::size_t MOST_FEEDS = 8; // one for each bit of the board

  // Whether the order on this board is the one that was out before it.
  [[nodiscard]] bool IsSameOrder(const DangerView& _view) const noexcept;
  void FollowCase(const OrderBoard& _board, const SoundTable& _table, std::vector<SoundCue>& _outCues) const;
  void FollowGenerators(const OrderBoard& _board, const Arena& _arena, const Neuron::SoundListener& _listener, const SoundTable& _table,
                        std::vector<SoundCue>& _outCues);

  bool m_hasLast = false;
  SoldierId m_own = 0;
  OrderBoard m_last;
  bool m_packWasOut = false;
  std::uint8_t m_warnsOf = 0; // the generators whose attack was seen to begin
  std::array<float, MOST_FEEDS> m_secondsUntilWarning{};
};

} // namespace Game
