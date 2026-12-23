#pragma once

#include "Protocol.h"
#include "SnapshotRecord.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace Game
{

/// The client's end of a snapshot (ADR-059). It reads what a `SnapshotEncoder` wrote for this client and
/// puts the world of that tick together from it and from an earlier snapshot it has kept. A client tells
/// the server which snapshot it holds by the tick of the newest one this has read.
class SnapshotDecoder
{
public:
  /// Read one snapshot. False, and `_outSnapshot` in no particular state, unless the buffer is exactly
  /// one valid snapshot that is built on nothing or on a snapshot still kept here. Its `others` come in
  /// the order of their numbers, each with the tick its values are of.
  [[nodiscard]] bool Decode(std::span<const std::byte> _bytes, SnapshotMessage& _outSnapshot);

private:
  SnapshotStates m_states;
  // Kept between snapshots so that reading one allocates nothing once they have grown.
  std::vector<SnapshotRecord> m_next;
  std::vector<std::uint8_t> m_fate; // for each body of the snapshot built on: what this one says of it
};

} // namespace Game
