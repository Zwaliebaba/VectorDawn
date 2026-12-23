#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace Game
{

/// Where every body is, sorted into square cells of 32 m by its place on the map (ADR-061), so that
/// "who is near this point" is answered from the cells around the point and not by asking everybody.
/// It holds no bodies, only the number each was added under and where it stood then: whoever owns it
/// clears it, adds everybody and closes it once a tick, and asks as often as it likes after that.
/// Height plays no part: the world is far wider than it is tall.
class EntityGrid
{
public:
  static constexpr float CELL_METERS = 32.0f;

  /// Forget everybody. The memory is kept for the next tick.
  void Clear() noexcept
  {
    m_entries.clear();
    m_closed = false;
  }

  /// Put one body in, under a number of the caller's choosing. A place that is not a number is not put in.
  void Add(std::uint32_t _entity, float _xMeters, float _zMeters)
  {
    if (std::isfinite(_xMeters) && std::isfinite(_zMeters))
    {
      m_entries.push_back({.cell = KeyOf(CellOf(_xMeters), CellOf(_zMeters)), .xMeters = _xMeters, .zMeters = _zMeters, .entity = _entity});
      m_closed = false;
    }
  }

  /// Everybody is in: sort them into their cells. Nothing is found until this has been called.
  void Close()
  {
    // Within a cell they stay in the order they were added, so that the same bodies give the same answer.
    std::ranges::stable_sort(m_entries, {}, &Entry::cell);
    m_closed = true;
  }

  [[nodiscard]] std::size_t Size() const noexcept
  {
    return m_entries.size();
  }

  /// Call `_found(entity, metersSquared)` for every body within `_radiusMeters` of a point, measured on
  /// the map. They come cell by cell and not nearest first.
  template <typename Fn> void ForEachWithin(float _xMeters, float _zMeters, float _radiusMeters, Fn&& _found) const
  {
    if (!m_closed || !std::isfinite(_xMeters) || !std::isfinite(_zMeters) || !(_radiusMeters >= 0.0f))
    {
      return;
    }
    const float radiusSquared = _radiusMeters * _radiusMeters;
    const std::uint32_t firstX = CellOf(_xMeters - _radiusMeters);
    const std::uint32_t lastX = CellOf(_xMeters + _radiusMeters);
    const std::uint32_t firstZ = CellOf(_zMeters - _radiusMeters);
    const std::uint32_t lastZ = CellOf(_zMeters + _radiusMeters);
    for (std::uint32_t cellZ = firstZ;; ++cellZ)
    {
      // A row of cells is one run of the sorted list.
      const std::uint64_t lastKey = KeyOf(lastX, cellZ);
      for (auto entry = std::ranges::lower_bound(m_entries, KeyOf(firstX, cellZ), {}, &Entry::cell);
           entry != m_entries.end() && entry->cell <= lastKey; ++entry)
      {
        const float apartX = entry->xMeters - _xMeters;
        const float apartZ = entry->zMeters - _zMeters;
        const float apartSquared = apartX * apartX + apartZ * apartZ;
        if (apartSquared <= radiusSquared)
        {
          _found(entry->entity, apartSquared);
        }
      }
      if (cellZ == lastZ)
      {
        break;
      }
    }
  }

private:
  struct Entry
  {
    std::uint64_t cell = 0;
    float xMeters = 0.0f;
    float zMeters = 0.0f;
    std::uint32_t entity = 0;
  };

  // Which cell a coordinate falls in, counted from far below any map so that it is never negative.
  // Coordinates beyond a million kilometers fall in the outermost cell.
  [[nodiscard]] static std::uint32_t CellOf(float _meters) noexcept
  {
    constexpr double MIDDLE = 2147483648.0;
    const double cell = std::floor(static_cast<double>(_meters) / static_cast<double>(CELL_METERS)) + MIDDLE;
    return static_cast<std::uint32_t>(std::clamp(cell, 0.0, 4294967295.0));
  }

  // Row by row: all the cells of one z lie together, in the order of their x.
  [[nodiscard]] static std::uint64_t KeyOf(std::uint32_t _cellX, std::uint32_t _cellZ) noexcept
  {
    return (static_cast<std::uint64_t>(_cellZ) << 32U) | _cellX;
  }

  std::vector<Entry> m_entries;
  bool m_closed = false;
};

} // namespace Game
