#include "pch.h"

#include "SnapshotDecoder.h"

#include "ByteReader.h"

#include <algorithm>

namespace Game
{

namespace
{

// What a snapshot says of a body of the one it is built on. Nothing said means it has not changed.
enum class Fate : std::uint8_t
{
  Unchanged,
  Removed,
  Skipped,
  Changed
};

// Read a list of places among `_count` bodies, each as how many were passed over since the last. False
// when a place lies outside them.
template <typename Fn> [[nodiscard]] bool ReadGaps(Neuron::ByteReader& _reader, std::size_t _listed, std::size_t _count, Fn&& _each)
{
  std::size_t next = 0;
  for (std::size_t entry = 0; entry < _listed; ++entry)
  {
    bool ok = true;
    const std::uint32_t gap = ReadCount(_reader, ok);
    if (!ok || gap >= _count || next + gap >= _count)
    {
      return false;
    }
    const std::size_t index = next + gap;
    if (!_each(index))
    {
      return false;
    }
    next = index + 1;
  }
  return true;
}

} // namespace

bool SnapshotDecoder::Decode(std::span<const std::byte> _bytes, SnapshotMessage& _outSnapshot)
{
  Neuron::ByteReader reader(_bytes);
  if (reader.ReadU8() != static_cast<std::uint8_t>(MessageKind::Snapshot))
  {
    return false;
  }
  const std::uint32_t tick = reader.ReadU32();
  const std::uint32_t age = reader.ReadU8();
  _outSnapshot.serverTick = tick;
  _outSnapshot.lastClientTickApplied = reader.ReadU32();
  if (!ReadOwn(reader, _outSnapshot) || tick == 0 || age > tick || age > MAX_BASELINE_AGE_TICKS)
  {
    return false;
  }

  static const std::vector<SnapshotRecord> NOBODY;
  const std::vector<SnapshotRecord>* before = &NOBODY;
  if (age != 0)
  {
    before = m_states.Find(tick - age);
    if (before == nullptr)
    {
      return false; // built on a snapshot that never came, or that was let go
    }
  }
  const std::vector<SnapshotRecord>& held = *before;
  m_fate.assign(held.size(), static_cast<std::uint8_t>(Fate::Unchanged));
  m_next.clear();

  // A body is in one list at most.
  const auto mark = [this](std::size_t _index, Fate _fate)
  {
    if (m_fate[_index] != static_cast<std::uint8_t>(Fate::Unchanged))
    {
      return false;
    }
    m_fate[_index] = static_cast<std::uint8_t>(_fate);
    return true;
  };
  const std::size_t removed = reader.ReadU8();
  if (!ReadGaps(reader, removed, held.size(), [&mark](std::size_t _index) { return mark(_index, Fate::Removed); }))
  {
    return false;
  }
  const std::size_t skipped = reader.ReadU8();
  if (!ReadGaps(reader, skipped, held.size(), [&mark](std::size_t _index) { return mark(_index, Fate::Skipped); }))
  {
    return false;
  }
  const std::size_t changed = reader.ReadU8();
  if (!ReadGaps(reader, changed, held.size(),
                [this, &mark, &reader, &held, tick](std::size_t _index)
                {
                  const std::uint8_t fields = reader.ReadU8();
                  SnapshotRecord record = held[_index];
                  if (!mark(_index, Fate::Changed) || fields == 0 || (fields & ~SnapshotField::EVERY) != 0 ||
                      !ReadChange(reader, fields, record))
                  {
                    return false;
                  }
                  record.sampleTick = tick;
                  m_next.push_back(record);
                  return true;
                }))
  {
    return false;
  }
  for (std::size_t index = 0; index < held.size(); ++index)
  {
    if (m_fate[index] == static_cast<std::uint8_t>(Fate::Skipped))
    {
      m_next.push_back(held[index]); // as it was, and of the tick it was of
    }
    else if (m_fate[index] == static_cast<std::uint8_t>(Fate::Unchanged))
    {
      m_next.push_back(held[index]);
      m_next.back().sampleTick = tick;
    }
  }
  const std::size_t added = reader.ReadU8();
  for (std::size_t entry = 0; entry < added; ++entry)
  {
    SnapshotRecord record;
    if (!ReadWhole(reader, record))
    {
      return false;
    }
    record.sampleTick = tick;
    m_next.push_back(record);
  }
  if (!reader.OkAndDone() || m_next.size() > MAX_SNAPSHOT_BODIES)
  {
    return false;
  }
  // Nobody twice, and never the client's own body among the others.
  std::ranges::sort(m_next, {}, &SnapshotRecord::id);
  if (std::ranges::adjacent_find(m_next, {}, &SnapshotRecord::id) != m_next.end() ||
      std::ranges::binary_search(m_next, _outSnapshot.ownId, {}, &SnapshotRecord::id))
  {
    return false;
  }

  _outSnapshot.others.clear();
  for (const SnapshotRecord& record : m_next)
  {
    _outSnapshot.others.push_back(ViewOf(record));
  }
  m_states.Keep(tick, m_next);
  return true;
}

} // namespace Game
