#include "pch.h"

#include "Interest.h"

#include <algorithm>
#include <cmath>

namespace Game
{

void Interest::Update(const EntityGrid& _grid, std::span<const Soldier> _bodies, const Soldier* _viewer)
{
  constexpr std::size_t MARK_WORDS = (std::size_t{1} << (8 * sizeof(SoldierId))) / 64;
  m_held.clear();
  m_marksBefore.swap(m_marks);
  m_marks.assign(MARK_WORDS, 0);
  if (_viewer == nullptr)
  {
    m_viewer = 0;
    return;
  }
  m_viewer = _viewer->id;
  m_viewerFeet = _viewer->motion.feet;

  constexpr float ENTER_SQUARED = INTEREST_METERS * INTEREST_METERS;
  _grid.ForEachWithin(m_viewerFeet.x, m_viewerFeet.z, INTEREST_LEAVE_METERS,
                      [this, _bodies](std::uint32_t _index, float _metersSquared)
                      {
                        if (_index >= _bodies.size() || _bodies[_index].id == m_viewer)
                        {
                          return;
                        }
                        // Between the two distances a body is held only if it already was.
                        if (_metersSquared <= ENTER_SQUARED || IsMarked(m_marksBefore, _bodies[_index].id))
                        {
                          m_held.push_back({.index = _index, .id = _bodies[_index].id, .metersSquared = _metersSquared});
                        }
                      });
  // Two at the same distance come in the order of their numbers, so that the same fight is told the same way.
  std::ranges::sort(m_held, [](const Held& _a, const Held& _b)
                    { return _a.metersSquared != _b.metersSquared ? _a.metersSquared < _b.metersSquared : _a.id < _b.id; });
  for (const Held& held : m_held)
  {
    m_marks[held.id / 64U] |= std::uint64_t{1} << (held.id % 64U);
  }
}

bool Interest::Hears(const CombatEvent& _event) const noexcept
{
  if (m_viewer == 0)
  {
    return false;
  }
  if (_event.source == m_viewer || _event.target == m_viewer)
  {
    return true;
  }
  return std::hypot(_event.position.x - m_viewerFeet.x, _event.position.z - m_viewerFeet.z) <= INTEREST_LEAVE_METERS;
}

} // namespace Game
