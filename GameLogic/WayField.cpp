#include "pch.h"

#include "WayField.h"

#include "Tuning.h"

#include <algorithm>
#include <array>
#include <cmath>

using namespace DirectX;

namespace Game
{

namespace
{

// The eight neighbors of a corner, and for each the one that points back.
struct Neighbor
{
  int x = 0;
  int z = 0;
};
constexpr std::array<Neighbor, 8> NEIGHBORS{{{1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}, {1, -1}}};
constexpr std::size_t OPPOSITE = 4;
constexpr float DIAGONAL = 1.41421356f; // of a square with sides of one

// A wall is this much wider than what it is the footprint of: a little less than a body, so that
// somebody who stands against a building is not inside its wall.
constexpr float WALL_MARGIN_METERS = CHARACTER_RADIUS_METERS - 0.05f;

// How far ahead along the way a soldier looks for a corner it can walk to in a straight line.
constexpr int LOOK_AHEAD_CORNERS = 4;

// A place nobody can walk to is led to from the nearest corners that can be, this many grid steps around it.
constexpr std::int64_t MOST_STEPS_FROM_PLACE = 4;

} // namespace

WayField::WayField(const Arena& _arena)
  : m_ground(_arena.Ground())
{
  const Heightfield::Desc& desc = m_ground.Description();
  m_samplesX = desc.cellsX + 1;
  m_samplesZ = desc.cellsZ + 1;
  m_firstX = desc.originXMeters;
  m_firstZ = desc.originZMeters;
  m_spacing = desc.spacingMeters;

  for (const Box& box : _arena.Cover())
  {
    // What can be stepped onto or walked under is no wall. The ground is taken where the box stands.
    const float groundMeters = m_ground.HeightMeters((box.min.x + box.max.x) * 0.5f, (box.min.z + box.max.z) * 0.5f);
    if (box.max.y > groundMeters + STEP_HEIGHT_METERS && box.min.y < groundMeters + CHARACTER_HEIGHT_METERS)
    {
      m_walls.push_back({.minX = box.min.x - WALL_MARGIN_METERS,
                         .minZ = box.min.z - WALL_MARGIN_METERS,
                         .maxX = box.max.x + WALL_MARGIN_METERS,
                         .maxZ = box.max.z + WALL_MARGIN_METERS});
    }
  }

  for (const TurnedBox& box : _arena.TurnedCover())
  {
    const float groundMeters = m_ground.HeightMeters(box.centerMeters.x, box.centerMeters.z);
    if (box.centerMeters.y + box.halfMeters.y > groundMeters + STEP_HEIGHT_METERS &&
        box.centerMeters.y - box.halfMeters.y < groundMeters + CHARACTER_HEIGHT_METERS)
    {
      const float halfRight = box.halfMeters.x + WALL_MARGIN_METERS;
      const float halfFront = box.halfMeters.z + WALL_MARGIN_METERS;
      m_turnedWalls.push_back({.seen = {.minX = -halfRight, .minZ = -halfFront, .maxX = halfRight, .maxZ = halfFront},
                               .centerX = box.centerMeters.x,
                               .centerZ = box.centerMeters.z,
                               .sine = std::sin(box.yawRadians),
                               .cosine = std::cos(box.yawRadians),
                               .reachMeters = std::hypot(halfRight, halfFront)});
    }
  }

  // A corner can be stood on when none of the faces of the ground that meet in it is steep. A step
  // between two such corners runs between gentle faces only, and so does a step a little beside it.
  const std::size_t nodeCount = static_cast<std::size_t>(m_samplesX) * m_samplesZ;
  std::vector<std::uint8_t> gentle(nodeCount, 1);
  const float inside = m_spacing * 0.25f;
  for (std::uint32_t cellZ = 0; cellZ + 1 < m_samplesZ; ++cellZ)
  {
    for (std::uint32_t cellX = 0; cellX + 1 < m_samplesX; ++cellX)
    {
      // The two faces of a cell meet along the diagonal from its near-left corner to its far-right one.
      const std::size_t nearLeft = NodeOf(cellX, cellZ);
      const std::size_t farRight = NodeOf(cellX + 1, cellZ + 1);
      const bool lowerSteep = IsSteepAt(XOf(nearLeft) + m_spacing - inside, ZOf(nearLeft) + inside);
      const bool upperSteep = IsSteepAt(XOf(nearLeft) + inside, ZOf(nearLeft) + m_spacing - inside);
      if (lowerSteep || upperSteep)
      {
        gentle[nearLeft] = 0;
        gentle[farRight] = 0;
      }
      if (lowerSteep)
      {
        gentle[NodeOf(cellX + 1, cellZ)] = 0;
      }
      if (upperSteep)
      {
        gentle[NodeOf(cellX, cellZ + 1)] = 0;
      }
    }
  }
  // Nor where the sea is too deep to wade (ADR-082): no way leads through it.
  if (const std::optional<float> seaMeters = _arena.SeaMeters(); seaMeters.has_value())
  {
    const float deepestMeters = *seaMeters - DEEPEST_WADE_METERS;
    for (std::uint32_t sampleZ = 0; sampleZ < m_samplesZ; ++sampleZ)
    {
      for (std::uint32_t sampleX = 0; sampleX < m_samplesX; ++sampleX)
      {
        if (m_ground.SampleMeters(sampleX, sampleZ) < deepestMeters)
        {
          gentle[NodeOf(sampleX, sampleZ)] = 0;
        }
      }
    }
  }
  m_open.assign(nodeCount, 0);
  m_meters.assign(nodeCount, NO_WAY);
  // The corners to search from, by how far they are from the place: a ring for every step of the grid out to the reach.
  m_rings.resize(static_cast<std::size_t>(REACH_METERS / m_spacing) + 2);
  for (std::uint32_t sampleZ = 0; sampleZ < m_samplesZ; ++sampleZ)
  {
    for (std::uint32_t sampleX = 0; sampleX < m_samplesX; ++sampleX)
    {
      const std::size_t node = NodeOf(sampleX, sampleZ);
      for (std::size_t way = 0; way < NEIGHBORS.size() && gentle[node] != 0; ++way)
      {
        const std::int64_t toX = static_cast<std::int64_t>(sampleX) + NEIGHBORS[way].x;
        const std::int64_t toZ = static_cast<std::int64_t>(sampleZ) + NEIGHBORS[way].z;
        if (toX < 0 || toZ < 0 || toX >= m_samplesX || toZ >= m_samplesZ)
        {
          continue;
        }
        if (gentle[NodeOf(static_cast<std::uint32_t>(toX), static_cast<std::uint32_t>(toZ))] != 0)
        {
          m_open[node] = static_cast<std::uint8_t>(m_open[node] | (1U << way));
        }
      }
    }
  }

  // Then every step through a wall is closed. Only the corners around a wall can have one.
  for (const Wall& wall : m_walls)
  {
    CloseStepsThrough(wall, wall.minX, wall.minZ, wall.maxX, wall.maxZ);
  }
  for (const TurnedWall& wall : m_turnedWalls)
  {
    CloseStepsThrough(wall, wall.centerX - wall.reachMeters, wall.centerZ - wall.reachMeters, wall.centerX + wall.reachMeters,
                      wall.centerZ + wall.reachMeters);
  }
}

template <typename WallType> void WayField::CloseStepsThrough(const WallType& _wall, float _minX, float _minZ, float _maxX, float _maxZ)
{
  const auto sampleOf = [this](float _meters, float _first, std::uint32_t _samples, float _shift)
  {
    return static_cast<std::uint32_t>(
      std::clamp(std::floor((_meters - _first) / m_spacing) + _shift, 0.0f, static_cast<float>(_samples - 1)));
  };
  const std::uint32_t lastX = sampleOf(_maxX, m_firstX, m_samplesX, 2.0f);
  const std::uint32_t lastZ = sampleOf(_maxZ, m_firstZ, m_samplesZ, 2.0f);
  for (std::uint32_t sampleZ = sampleOf(_minZ, m_firstZ, m_samplesZ, -1.0f); sampleZ <= lastZ; ++sampleZ)
  {
    for (std::uint32_t sampleX = sampleOf(_minX, m_firstX, m_samplesX, -1.0f); sampleX <= lastX; ++sampleX)
    {
      const std::size_t node = NodeOf(sampleX, sampleZ);
      for (std::size_t way = 0; way < NEIGHBORS.size(); ++way)
      {
        const float toX = XOf(node) + static_cast<float>(NEIGHBORS[way].x) * m_spacing;
        const float toZ = ZOf(node) + static_cast<float>(NEIGHBORS[way].z) * m_spacing;
        if (Crosses(_wall, XOf(node), ZOf(node), toX, toZ))
        {
          m_open[node] = static_cast<std::uint8_t>(m_open[node] & ~(1U << way));
        }
      }
    }
  }
}

bool WayField::Crosses(const Wall& _wall, float _fromX, float _fromZ, float _toX, float _toZ) noexcept
{
  // The part of the line that is between the wall's two pairs of sides, as fractions of its length.
  float enters = 0.0f;
  float leaves = 1.0f;
  const auto narrow = [&enters, &leaves](float _from, float _along, float _min, float _max)
  {
    if (std::abs(_along) < 1.0e-6f)
    {
      return _from > _min && _from < _max;
    }
    const float first = (_min - _from) / _along;
    const float second = (_max - _from) / _along;
    enters = std::max(enters, std::min(first, second));
    leaves = std::min(leaves, std::max(first, second));
    return true;
  };
  return narrow(_fromX, _toX - _fromX, _wall.minX, _wall.maxX) && narrow(_fromZ, _toZ - _fromZ, _wall.minZ, _wall.maxZ) && enters < leaves;
}

bool WayField::Crosses(const TurnedWall& _wall, float _fromX, float _fromZ, float _toX, float _toZ) noexcept
{
  // Both ends as the wall sees them (ADR-007: its right is (cos yaw, 0, -sin yaw) and its front (sin yaw, 0, cos yaw)).
  const float fromX = _fromX - _wall.centerX;
  const float fromZ = _fromZ - _wall.centerZ;
  const float toX = _toX - _wall.centerX;
  const float toZ = _toZ - _wall.centerZ;
  return Crosses(_wall.seen, fromX * _wall.cosine - fromZ * _wall.sine, fromX * _wall.sine + fromZ * _wall.cosine,
                 toX * _wall.cosine - toZ * _wall.sine, toX * _wall.sine + toZ * _wall.cosine);
}

bool WayField::CrossesWall(float _fromX, float _fromZ, float _toX, float _toZ) const noexcept
{
  return std::ranges::any_of(m_walls, [=](const Wall& _wall) noexcept { return Crosses(_wall, _fromX, _fromZ, _toX, _toZ); }) ||
         std::ranges::any_of(m_turnedWalls, [=](const TurnedWall& _wall) noexcept { return Crosses(_wall, _fromX, _fromZ, _toX, _toZ); });
}

bool WayField::IsSteepAt(float _x, float _z) const noexcept
{
  const XMFLOAT2 slope = m_ground.SlopeAt(_x, _z);
  return slope.x * slope.x + slope.y * slope.y > STEEPEST_CLIMB_RISE_PER_METER * STEEPEST_CLIMB_RISE_PER_METER;
}

bool WayField::Walks(float _fromX, float _fromZ, float _toX, float _toZ) const noexcept
{
  if (CrossesWall(_fromX, _fromZ, _toX, _toZ))
  {
    return false;
  }
  const float alongX = _toX - _fromX;
  const float alongZ = _toZ - _fromZ;
  const float meters = std::hypot(alongX, alongZ);
  if (meters < 1.0e-3f)
  {
    return true;
  }
  // The ground under the line, and a little to either side of it: nobody walks a line exactly. Where
  // the line starts is not asked, so that somebody who stands on a steep face can leave it.
  const float sideX = -alongZ / meters * m_spacing * 0.1f;
  const float sideZ = alongX / meters * m_spacing * 0.1f;
  const int steps = std::max(1, static_cast<int>(std::ceil(meters / (m_spacing * 0.25f))));
  for (int step = 1; step <= steps; ++step)
  {
    const float along = static_cast<float>(step) / static_cast<float>(steps);
    for (const float side : {-1.0f, 0.0f, 1.0f})
    {
      if (IsSteepAt(_fromX + alongX * along + sideX * side, _fromZ + alongZ * along + sideZ * side))
      {
        return false;
      }
    }
  }
  return true;
}

WayField::Entry WayField::EntryOf(float _x, float _z) const noexcept
{
  const float gridX = std::clamp((_x - m_firstX) / m_spacing, 0.0f, static_cast<float>(m_samplesX - 1));
  const float gridZ = std::clamp((_z - m_firstZ) / m_spacing, 0.0f, static_cast<float>(m_samplesZ - 1));
  const std::uint32_t cellX = std::min(static_cast<std::uint32_t>(gridX), m_samplesX - 2);
  const std::uint32_t cellZ = std::min(static_cast<std::uint32_t>(gridZ), m_samplesZ - 2);
  Entry best;
  for (std::uint32_t corner = 0; corner < 4; ++corner)
  {
    const std::size_t node = NodeOf(cellX + (corner & 1U), cellZ + (corner >> 1U));
    if (m_meters[node] == NO_WAY || !Walks(_x, _z, XOf(node), ZOf(node)))
    {
      continue;
    }
    const float meters = std::hypot(XOf(node) - _x, ZOf(node) - _z) + m_meters[node];
    if (meters < best.meters)
    {
      best = {.node = node, .meters = meters};
    }
  }
  return best;
}

void XM_CALLCONV WayField::LeadTo(FXMVECTOR _place)
{
  XMStoreFloat3(&m_place, _place);
  m_leads = true;
  std::ranges::fill(m_meters, NO_WAY);
  for (std::vector<std::uint32_t>& ring : m_rings)
  {
    ring.clear();
  }

  // The place is reached from the corners of its cell that have a clear line to it. When it has none,
  // because it is on ground no soldier walks or against a wall, the ways end at the nearest corners
  // around it that can be stood on, and whoever gets there is as near as walking takes it.
  const float gridX = std::clamp((m_place.x - m_firstX) / m_spacing, 0.0f, static_cast<float>(m_samplesX - 1));
  const float gridZ = std::clamp((m_place.z - m_firstZ) / m_spacing, 0.0f, static_cast<float>(m_samplesZ - 1));
  const std::int64_t cellX = std::min(static_cast<std::uint32_t>(gridX), m_samplesX - 2);
  const std::int64_t cellZ = std::min(static_cast<std::uint32_t>(gridZ), m_samplesZ - 2);
  bool started = false;
  for (std::int64_t around = 0; around <= MOST_STEPS_FROM_PLACE && !started; ++around)
  {
    for (std::int64_t sampleZ = std::max<std::int64_t>(cellZ - around, 0);
         sampleZ <= std::min<std::int64_t>(cellZ + 1 + around, m_samplesZ - 1); ++sampleZ)
    {
      for (std::int64_t sampleX = std::max<std::int64_t>(cellX - around, 0);
           sampleX <= std::min<std::int64_t>(cellX + 1 + around, m_samplesX - 1); ++sampleX)
      {
        const std::size_t node = NodeOf(static_cast<std::uint32_t>(sampleX), static_cast<std::uint32_t>(sampleZ));
        const bool stoodOn = m_open[node] != 0;
        if (stoodOn && (around > 0 || Walks(XOf(node), ZOf(node), m_place.x, m_place.z)))
        {
          m_meters[node] = std::hypot(XOf(node) - m_place.x, ZOf(node) - m_place.z);
          m_rings[RingOf(m_meters[node])].push_back(static_cast<std::uint32_t>(node));
          started = true;
        }
      }
    }
  }

  // Outward from the place, ring by ring. A ring is as wide as the shortest step, so a step from a
  // corner always ends in a later ring: when a ring's turn comes, every corner in it is as near as it
  // will get, and the order within the ring does not matter. That is the search a heap would do, and
  // it finds the same distances, without the heap.
  const float straight = m_spacing;
  const float diagonal = m_spacing * DIAGONAL;
  const auto samplesX = static_cast<std::int64_t>(m_samplesX);
  const auto samplesZ = static_cast<std::int64_t>(m_samplesZ);
  for (std::size_t ring = 0; ring < m_rings.size(); ++ring)
  {
    // A corner is in every ring it was ever put in. It counts in the one its final distance belongs to.
    for (std::size_t index = 0; index < m_rings[ring].size(); ++index)
    {
      const std::size_t node = m_rings[ring][index];
      const float reached = m_meters[node];
      if (RingOf(reached) != ring)
      {
        continue; // a shorter way to it was found since
      }
      const auto sampleX = static_cast<std::int64_t>(node % m_samplesX);
      const auto sampleZ = static_cast<std::int64_t>(node / m_samplesX);
      for (std::size_t way = 0; way < NEIGHBORS.size(); ++way)
      {
        const std::int64_t fromX = sampleX + NEIGHBORS[way].x;
        const std::int64_t fromZ = sampleZ + NEIGHBORS[way].z;
        if (fromX < 0 || fromZ < 0 || fromX >= samplesX || fromZ >= samplesZ)
        {
          continue;
        }
        const auto from = static_cast<std::size_t>(fromZ * samplesX + fromX);
        if ((m_open[from] & (1U << ((way + OPPOSITE) % NEIGHBORS.size()))) == 0)
        {
          continue;
        }
        const float meters = reached + (way % 2 == 0 ? straight : diagonal);
        if (meters < m_meters[from] && meters <= REACH_METERS)
        {
          m_meters[from] = meters;
          m_rings[RingOf(meters)].push_back(static_cast<std::uint32_t>(from));
        }
      }
    }
  }
}

float XM_CALLCONV WayField::MetersFrom(FXMVECTOR _feet) const noexcept
{
  return m_leads ? EntryOf(XMVectorGetX(_feet), XMVectorGetZ(_feet)).meters : NO_WAY;
}

XMVECTOR XM_CALLCONV WayField::Toward(FXMVECTOR _feet) const noexcept
{
  if (!m_leads)
  {
    return XMVectorZero();
  }
  const float feetX = XMVectorGetX(_feet);
  const float feetZ = XMVectorGetZ(_feet);
  const auto directionTo = [feetX, feetZ](float _x, float _z) noexcept
  {
    const XMVECTOR line = XMVectorSet(_x - feetX, 0.0f, _z - feetZ, 0.0f);
    return XMVector3Greater(XMVector3LengthSq(line), XMVectorReplicate(1.0e-6f)) ? XMVector3Normalize(line) : XMVectorZero();
  };

  // Near the place, straight to it.
  if (std::hypot(m_place.x - feetX, m_place.z - feetZ) <= m_spacing * static_cast<float>(LOOK_AHEAD_CORNERS) &&
      Walks(feetX, feetZ, m_place.x, m_place.z))
  {
    return directionTo(m_place.x, m_place.z);
  }

  const Entry entry = EntryOf(feetX, feetZ);
  if (entry.meters == NO_WAY)
  {
    // On a steep face with no way known from it, the way is down: off the face is where the ways are.
    const XMFLOAT2 slope = m_ground.SlopeAt(feetX, feetZ);
    return IsSteepAt(feetX, feetZ) ? directionTo(feetX - slope.x, feetZ - slope.y) : XMVectorZero();
  }
  // Down the way from the corner it goes by, to the farthest corner it can walk to in a straight line:
  // a way along the grid has corners in it that a person cuts.
  std::size_t goal = entry.node;
  for (int ahead = 0; ahead < LOOK_AHEAD_CORNERS; ++ahead)
  {
    std::size_t next = goal;
    float nextMeters = NO_WAY;
    for (std::size_t way = 0; way < NEIGHBORS.size(); ++way)
    {
      if ((m_open[goal] & (1U << way)) == 0)
      {
        continue;
      }
      // An open way never leaves the field.
      const std::size_t to = static_cast<std::size_t>(static_cast<std::int64_t>(goal) + NEIGHBORS[way].x +
                                                      static_cast<std::int64_t>(NEIGHBORS[way].z) * m_samplesX);
      const float meters = m_meters[to] + (way % 2 == 0 ? m_spacing : m_spacing * DIAGONAL);
      if (m_meters[to] < m_meters[goal] && meters < nextMeters)
      {
        next = to;
        nextMeters = meters;
      }
    }
    if (next == goal || !Walks(feetX, feetZ, XOf(next), ZOf(next)))
    {
      break;
    }
    goal = next;
  }
  return directionTo(XOf(goal), ZOf(goal));
}

} // namespace Game
