#include "pch.h"

#include "SnapshotEncoder.h"

#include "ByteWriter.h"
#include "Transport.h"

#include <algorithm>
#include <cmath>

namespace Game
{

namespace
{

// Before the lists: the kind, the tick, how far back the snapshot built on lies, the client's tick, the
// client's own body and how the fight stands, and the four counts.
constexpr std::size_t FIXED_BYTES = 1 + 4 + 1 + 4 + OWN_BYTES + 4;
// A change is written as its place in the list, a byte that says which parts, and the parts.
constexpr std::size_t CHANGE_HEAD_BYTES = MOST_GAP_BYTES + 1;

// How much a tick of waiting counts for a body this far off: in full up to 30 m, and from there less and
// less, down to a quarter at 130 m and beyond. The longest reach of a weapon lies inside that.
[[nodiscard]] float WeightAt(float _metersAway) noexcept
{
  constexpr float FULL_METERS = 30.0f;
  constexpr float LEAST_METERS = 130.0f;
  constexpr float LEAST_WEIGHT = 0.25f;
  const float along = std::clamp((_metersAway - FULL_METERS) / (LEAST_METERS - FULL_METERS), 0.0f, 1.0f);
  return 1.0f + (LEAST_WEIGHT - 1.0f) * along;
}

// A list of places among the bodies of the snapshot built on, each as how many were passed over since the last.
class GapWriter
{
public:
  explicit GapWriter(Neuron::ByteWriter& _writer) noexcept
    : m_writer(_writer)
  {
  }
  void Write(std::size_t _index)
  {
    WriteCount(m_writer, static_cast<std::uint32_t>(_index - m_next));
    m_next = _index + 1;
  }

private:
  Neuron::ByteWriter& m_writer;
  std::size_t m_next = 0;
};

} // namespace

void SnapshotEncoder::Encode(const SnapshotMessage& _snapshot, std::uint32_t _ackedTick, std::vector<std::byte>& _outBytes)
{
  const std::uint32_t tick = _snapshot.serverTick;
  // The snapshot to build on: one the client holds, that is still remembered here, and is not too old.
  const std::vector<SnapshotRecord>* before = nullptr;
  if (_ackedTick != 0 && _ackedTick < tick && tick - _ackedTick <= MAX_BASELINE_AGE_TICKS)
  {
    before = m_states.Find(_ackedTick);
  }
  static const std::vector<SnapshotRecord> NOBODY;
  const std::vector<SnapshotRecord>& held = before != nullptr ? *before : NOBODY;

  // Everybody the client is told of now, rounded, and where each was in the snapshot built on.
  const std::size_t count = std::min(_snapshot.others.size(), MAX_SNAPSHOT_BODIES);
  // Nobody is told of twice. The server does not name a body twice, so the slow look for it is only taken when it has.
  m_order.clear();
  for (std::size_t index = 0; index < count; ++index)
  {
    m_order.push_back(_snapshot.others[index].id);
  }
  std::ranges::sort(m_order);
  const bool namesOneTwice = std::ranges::adjacent_find(m_order) != m_order.end();
  m_told.clear();
  m_waitingNext.clear();
  m_toldOf.assign(held.size(), NOWHERE);
  for (std::size_t index = 0; index < count; ++index)
  {
    const SoldierView& view = _snapshot.others[index];
    Told told;
    told.now = RecordOf(view, tick);
    // A body without a number and the client's own are not told of, and the same body twice is told of once.
    if (told.now.id == 0 || told.now.id == _snapshot.ownId ||
        (namesOneTwice && std::ranges::any_of(m_told, [&told](const Told& _other) { return _other.now.id == told.now.id; })))
    {
      continue;
    }
    told.metersAway = std::hypot(view.feet.x - _snapshot.ownMotion.feet.x, view.feet.z - _snapshot.ownMotion.feet.z);
    std::uint32_t waitedTicks = 0;
    const auto found = std::ranges::lower_bound(held, told.now.id, {}, &SnapshotRecord::id);
    if (found != held.end() && found->id == told.now.id)
    {
      told.before = static_cast<std::size_t>(found - held.begin());
      told.fields = ChangedFields(*found, told.now);
      told.bytes = CHANGE_HEAD_BYTES + ChangeBytes(*found, told.now, told.fields);
      waitedTicks = tick - found->sampleTick;
      m_toldOf[told.before] = m_told.size();
    }
    else
    {
      // Not held yet: it has waited since the tick it was first to be told of.
      told.before = NOWHERE;
      told.bytes = WHOLE_RECORD_BYTES;
      const auto waiting = std::ranges::lower_bound(m_waiting, told.now.id, {}, &Waiting::id);
      const std::uint32_t sinceTick = waiting != m_waiting.end() && waiting->id == told.now.id ? waiting->sinceTick : tick;
      waitedTicks = tick - std::min(sinceTick, tick);
      m_waitingNext.push_back({.id = told.now.id, .sinceTick = sinceTick});
    }
    told.urgency = static_cast<float>(1 + waitedTicks) * WeightAt(told.metersAway);
    m_told.push_back(told);
  }

  // What must be said whatever else is: who has gone, and, for now, that everybody who changed waits.
  std::size_t removed = 0;
  std::size_t spoken = FIXED_BYTES;
  for (const std::size_t toldOf : m_toldOf)
  {
    if (toldOf == NOWHERE)
    {
      ++removed;
      spoken += MOST_GAP_BYTES;
    }
    else if (m_told[toldOf].fields != 0)
    {
      spoken += MOST_GAP_BYTES;
    }
  }

  // Then the most urgent first, for as long as there is room: a change in place of its wait, and a new body whole.
  m_order.clear();
  for (std::size_t index = 0; index < m_told.size(); ++index)
  {
    if (m_told[index].before == NOWHERE || m_told[index].fields != 0)
    {
      m_order.push_back(index);
    }
  }
  std::ranges::sort(m_order,
                    [this](std::size_t _a, std::size_t _b)
                    {
                      const Told& a = m_told[_a];
                      const Told& b = m_told[_b];
                      if (a.urgency != b.urgency)
                      {
                        return a.urgency > b.urgency;
                      }
                      return a.metersAway != b.metersAway ? a.metersAway < b.metersAway : a.now.id < b.now.id;
                    });
  std::size_t skipped = 0;
  std::size_t changed = 0;
  std::size_t added = 0;
  for (const std::size_t index : m_order)
  {
    Told& told = m_told[index];
    const std::size_t alreadySpoken = told.before == NOWHERE ? 0 : MOST_GAP_BYTES;
    if (spoken - alreadySpoken + told.bytes <= Neuron::MAX_DATAGRAM_BYTES)
    {
      spoken += told.bytes - alreadySpoken;
      told.written = true;
      ++(told.before == NOWHERE ? added : changed);
    }
  }
  for (const Told& told : m_told)
  {
    if (told.before != NOWHERE && told.fields != 0 && !told.written)
    {
      ++skipped;
    }
  }

  _outBytes.clear();
  Neuron::ByteWriter writer(_outBytes);
  writer.WriteU8(static_cast<std::uint8_t>(MessageKind::Snapshot));
  writer.WriteU32(tick);
  writer.WriteU8(before != nullptr ? static_cast<std::uint8_t>(tick - _ackedTick) : std::uint8_t{0});
  writer.WriteU32(_snapshot.lastClientTickApplied);
  WriteOwn(writer, _snapshot);

  // What the client holds once it has read this: the start of the next snapshot built on this one.
  m_next.clear();
  writer.WriteU8(static_cast<std::uint8_t>(removed));
  {
    GapWriter gaps(writer);
    for (std::size_t index = 0; index < held.size(); ++index)
    {
      if (m_toldOf[index] == NOWHERE)
      {
        gaps.Write(index);
      }
    }
  }
  writer.WriteU8(static_cast<std::uint8_t>(skipped));
  {
    GapWriter gaps(writer);
    for (std::size_t index = 0; index < held.size(); ++index)
    {
      const std::size_t toldOf = m_toldOf[index];
      if (toldOf != NOWHERE && m_told[toldOf].fields != 0 && !m_told[toldOf].written)
      {
        gaps.Write(index);
        m_next.push_back(held[index]); // as it was, and of the tick it was of
      }
    }
  }
  writer.WriteU8(static_cast<std::uint8_t>(changed));
  {
    GapWriter gaps(writer);
    for (std::size_t index = 0; index < held.size(); ++index)
    {
      const std::size_t toldOf = m_toldOf[index];
      if (toldOf == NOWHERE)
      {
        continue;
      }
      const Told& told = m_told[toldOf];
      if (told.written)
      {
        gaps.Write(index);
        writer.WriteU8(told.fields);
        WriteChange(writer, held[index], told.now, told.fields);
        m_next.push_back(told.now);
      }
      else if (told.fields == 0)
      {
        // Nothing is written for one that has not changed, and the client takes it to be as it was, as of this tick.
        m_next.push_back(told.now);
      }
    }
  }
  writer.WriteU8(static_cast<std::uint8_t>(added));
  for (const Told& told : m_told)
  {
    if (told.before == NOWHERE && told.written)
    {
      WriteWhole(writer, told.now);
      m_next.push_back(told.now);
    }
  }
  std::ranges::sort(m_next, {}, &SnapshotRecord::id);
  m_states.Keep(tick, m_next);
  // Who is not held in the snapshot built on is waiting, whether it was written whole just now or not:
  // it is written whole again until the client says it holds a snapshot with it.
  std::ranges::sort(m_waitingNext, {}, &Waiting::id);
  m_waiting.swap(m_waitingNext);
}

} // namespace Game
