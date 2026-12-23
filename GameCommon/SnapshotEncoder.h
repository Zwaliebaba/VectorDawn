#pragma once

#include "Protocol.h"
#include "SnapshotRecord.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace Game
{

/// The server's end of a snapshot (ADR-059), one for each client. It writes the world for one tick as
/// what has changed since a snapshot the client says it has, in whole numbers, and into one datagram.
/// What does not fit waits for a later tick: whoever has waited longest goes first, and a body near the
/// client counts as having waited up to four times as long as one far off.
class SnapshotEncoder
{
public:
  /// Write `_snapshot` as the message for its tick. Its `others` are everybody the client is told of,
  /// the nearest first; those past `MAX_SNAPSHOT_BODIES` are left out. `_ackedTick` is the newest server
  /// tick the client has said it holds, or zero for none. Replaces `_outBytes`, which never comes to
  /// more than `Neuron::MAX_DATAGRAM_BYTES`.
  void Encode(const SnapshotMessage& _snapshot, std::uint32_t _ackedTick, std::vector<std::byte>& _outBytes);

private:
  // One body the client is told of in this tick, and what is to be done about it.
  struct Told
  {
    SnapshotRecord now;
    float urgency = 0.0f; // the greater, the sooner it is written
    float metersAway = 0.0f;
    std::size_t before = 0;  // where it is among the bodies of the snapshot built on, or NOWHERE
    std::uint8_t fields = 0; // which of its parts differ from there
    std::size_t bytes = 0;   // what writing it takes
    bool written = false;
  };
  // A body the client is to be told of and has not been yet, and since which tick.
  struct Waiting
  {
    SoldierId id = 0;
    std::uint32_t sinceTick = 0;
  };
  static constexpr std::size_t NOWHERE = static_cast<std::size_t>(-1);

  SnapshotStates m_states;
  // Kept between ticks so that a tick allocates nothing once they have grown.
  std::vector<Told> m_told;
  std::vector<std::size_t> m_order;
  std::vector<std::size_t> m_toldOf; // for each body of the snapshot built on, where it is in `m_told`, or NOWHERE
  std::vector<SnapshotRecord> m_next;
  std::vector<Waiting> m_waiting; // in the order of their numbers
  std::vector<Waiting> m_waitingNext;
};

} // namespace Game
