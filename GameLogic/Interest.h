#pragma once

#include <DirectXMath.h>

#include "CombatEvent.h"
#include "EntityGrid.h"
#include "Simulation.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace Game
{

/// A client is told of the bodies within this far of its own, measured on the map (ADR-057). It is
/// 2.5 times the longest reach of a weapon: nobody is shot by a body they were not told of.
inline constexpr float INTEREST_METERS = 300.0f;
/// A body the client is being told of stays told of until it is this far off, so that one walking
/// along the edge does not come and go with every step.
inline constexpr float INTEREST_LEAVE_METERS = 320.0f;

/// What one client is told of in one tick (ADR-057): the bodies near its own, the nearest first, and
/// whether something that happened was near enough to matter to it. One for each session; it remembers
/// whom it held the tick before.
class Interest
{
public:
  struct Held
  {
    std::size_t index = 0; // into the simulation's soldiers, this tick
    SoldierId id = 0;
    float metersSquared = 0.0f; // from the viewer, on the map
  };

  /// Decide for this tick. `_grid` holds every one of `_bodies` under its index, as they stand now.
  /// `_viewer` is the client's own body, which is never among those held; a client without a body holds nobody.
  void Update(const EntityGrid& _grid, std::span<const Soldier> _bodies, const Soldier* _viewer);

  /// The bodies the client is told of, the nearest first.
  [[nodiscard]] std::span<const Held> Bodies() const noexcept
  {
    return m_held;
  }

  /// Whether the client is told of an event: one that its own body fired, was hit by or dealt, and any
  /// that happened where it is told of bodies.
  [[nodiscard]] bool Hears(const CombatEvent& _event) const noexcept;

private:
  // One bit for every number a body can have, set for those held.
  using Marks = std::vector<std::uint64_t>;
  [[nodiscard]] static bool IsMarked(const Marks& _marks, SoldierId _id) noexcept
  {
    const std::size_t word = _id / 64U;
    return word < _marks.size() && ((_marks[word] >> (_id % 64U)) & 1U) != 0;
  }

  std::vector<Held> m_held;
  Marks m_marks;       // whom it holds this tick, for the next tick to ask
  Marks m_marksBefore; // whom it held the tick before
  DirectX::XMFLOAT3 m_viewerFeet{};
  SoldierId m_viewer = 0;
};

} // namespace Game
