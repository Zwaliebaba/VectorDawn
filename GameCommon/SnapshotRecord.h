#pragma once

#include "ByteReader.h"
#include "ByteWriter.h"
#include "Protocol.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace Game
{

// What the two ends of a snapshot share (ADR-059): the values a body is rounded to on the wire, how a
// record of them is written, and the numbers both ends must agree on. `SnapshotEncoder` and
// `SnapshotDecoder` are built on this, and nothing else is.

/// The most bodies one client is told of at a time, besides its own.
inline constexpr std::size_t MAX_SNAPSHOT_BODIES = 255;
/// How many snapshots each end remembers, to write the next one as what changed since one of them.
inline constexpr std::size_t KEPT_SNAPSHOT_STATES = 32;
/// A snapshot older than this is not built on: by then the client may have let go of it.
inline constexpr std::uint32_t MAX_BASELINE_AGE_TICKS = 30;
/// A place is rounded to this many steps a meter, on each axis: a step is under 16 mm.
inline constexpr float PLACE_STEPS_PER_METER = 64.0f;
/// A turn is rounded to this many steps: a step is under a tenth of a degree.
inline constexpr std::uint32_t YAW_STEPS = 4096;

/// Another body as it is on the wire: every value a whole number.
struct SnapshotRecord
{
  SoldierId id = 0;
  std::int32_t x = 0; // in steps of 1/64 m, and within 24 bits
  std::int32_t y = 0;
  std::int32_t z = 0;
  std::uint16_t yaw = 0;        // of YAW_STEPS
  std::int8_t pitch = 0;        // -127 straight down to 127 straight up
  std::uint8_t shield = 0;      // whole points, rounded up
  std::uint8_t plating = 0;     // likewise, so zero means dead
  std::uint8_t marks = 0;       // its weapon, its kind and whether it is dashing
  std::uint8_t windUp = 0;      // of 256
  std::uint32_t sampleTick = 0; // the server tick these values are of
};

// The parts of a record that can change by themselves, one bit each in the byte that says which did.
namespace SnapshotField
{
inline constexpr std::uint8_t PLACE = 0x01U; // x and z
inline constexpr std::uint8_t HEIGHT = 0x02U;
inline constexpr std::uint8_t YAW = 0x04U;
inline constexpr std::uint8_t PITCH = 0x08U;
inline constexpr std::uint8_t VITALS = 0x10U; // shield and plating
inline constexpr std::uint8_t MARKS = 0x20U;
inline constexpr std::uint8_t WIND_UP = 0x40U;
inline constexpr std::uint8_t EVERY = 0x7FU;
} // namespace SnapshotField

/// The bytes `WriteOwn` writes.
inline constexpr std::size_t OWN_BYTES = 65;
/// The bytes a record takes when it is written whole.
inline constexpr std::size_t WHOLE_RECORD_BYTES = 18;
/// The most bytes one place in a list of indices takes.
inline constexpr std::size_t MOST_GAP_BYTES = 2;

/// Round a body as a client is to see it to what the wire carries.
[[nodiscard]] SnapshotRecord RecordOf(const SoldierView& _view, std::uint32_t _serverTick) noexcept;
/// And back: the body a client draws from a record.
[[nodiscard]] SoldierView ViewOf(const SnapshotRecord& _record) noexcept;

/// Which parts of `_now` differ from `_before`.
[[nodiscard]] std::uint8_t ChangedFields(const SnapshotRecord& _before, const SnapshotRecord& _now) noexcept;
/// How many bytes `WriteChange` writes for those parts.
[[nodiscard]] std::size_t ChangeBytes(const SnapshotRecord& _before, const SnapshotRecord& _now, std::uint8_t _fields) noexcept;
/// Write the parts of `_now` that `_fields` names, as what they are since `_before`.
void WriteChange(Neuron::ByteWriter& _writer, const SnapshotRecord& _before, const SnapshotRecord& _now, std::uint8_t _fields);
/// Read them into `_record`, which holds the values of before. False for values no server writes.
[[nodiscard]] bool ReadChange(Neuron::ByteReader& _reader, std::uint8_t _fields, SnapshotRecord& _record) noexcept;

void WriteWhole(Neuron::ByteWriter& _writer, const SnapshotRecord& _record);
[[nodiscard]] bool ReadWhole(Neuron::ByteReader& _reader, SnapshotRecord& _outRecord) noexcept;

/// A whole number in as few bytes as it needs: seven bits a byte, the smallest first.
void WriteCount(Neuron::ByteWriter& _writer, std::uint32_t _value);
[[nodiscard]] std::uint32_t ReadCount(Neuron::ByteReader& _reader, bool& _outOk) noexcept;

/// The part of a snapshot that is the client's own body and how the fight stands: exact, as prediction
/// is corrected against it.
void WriteOwn(Neuron::ByteWriter& _writer, const SnapshotMessage& _snapshot);
[[nodiscard]] bool ReadOwn(Neuron::ByteReader& _reader, SnapshotMessage& _outSnapshot) noexcept;

/// The snapshots one end remembers, each with the bodies it held in the order of their numbers.
class SnapshotStates
{
public:
  /// The bodies of the snapshot of a tick, or null when it is not remembered.
  [[nodiscard]] const std::vector<SnapshotRecord>* Find(std::uint32_t _serverTick) const noexcept;
  /// Remember a snapshot, in place of the oldest when there is no room. `_bodies` is taken, and what it
  /// holds afterwards is the storage of the snapshot that was let go.
  void Keep(std::uint32_t _serverTick, std::vector<SnapshotRecord>& _bodies);

private:
  struct State
  {
    std::uint32_t serverTick = 0;
    bool held = false;
    std::vector<SnapshotRecord> bodies;
  };
  std::vector<State> m_states;
};

} // namespace Game
