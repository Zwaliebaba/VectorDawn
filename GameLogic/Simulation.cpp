#include "pch.h"

#include "Simulation.h"

#include "Box.h"
#include "SoldierShape.h"
#include "Tuning.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <utility>

namespace Game
{

DirectX::XMVECTOR XM_CALLCONV ShotOriginOf(const Soldier& _soldier) noexcept
{
  return ShotOriginAt(DirectX::XMLoadFloat3(&_soldier.motion.feet));
}

Simulation::Simulation(Arena _arena)
  : m_arena(std::move(_arena))
{
}

SoldierId Simulation::Spawn(float _xMeters, float _zMeters, float _yawRadians)
{
  Soldier soldier;
  soldier.id = m_nextId++;
  soldier.command.move.yawRadians = _yawRadians;
  m_soldiers.push_back(soldier);
  m_trails.emplace_back();
  StandAt(m_soldiers.size() - 1, _xMeters, _zMeters);
  return soldier.id;
}

void Simulation::Place(SoldierId _id, float _xMeters, float _zMeters)
{
  for (std::size_t index = 0; index < m_soldiers.size(); ++index)
  {
    if (m_soldiers[index].id == _id)
    {
      StandAt(index, _xMeters, _zMeters);
    }
  }
}

void Simulation::StandAt(std::size_t _index, float _xMeters, float _zMeters)
{
  MotionState& motion = m_soldiers[_index].motion;
  // Start above everything at that point, so that the floor found is the top of a box and not the ground inside it.
  const DirectX::XMVECTOR above = DirectX::XMVectorSetY(m_arena.KeepClear(DirectX::XMVectorSet(_xMeters, 0.0f, _zMeters, 0.0f)), 1.0e4f);
  DirectX::XMStoreFloat3(&motion.feet, DirectX::XMVectorSetY(above, m_arena.FloorMeters(above)));
  motion.velocity = {};
  motion.dashTicksLeft = 0;
  motion.grounded = true;
  // It was nowhere else before: a shot at the past must not find it on the way here.
  m_trails[_index].fill(motion.feet);
}

DirectX::XMVECTOR XM_CALLCONV Simulation::FeetAgo(std::size_t _index, float _ticksAgo) const noexcept
{
  const Trail& trail = m_trails[_index];
  const float limitTicks = static_cast<float>(std::min(m_tick, MAX_REWIND_TICKS));
  const float ticksAgo = std::clamp(_ticksAgo, 0.0f, limitTicks);
  const auto wholeTicks = static_cast<std::uint32_t>(ticksAgo);
  const float fraction = ticksAgo - static_cast<float>(wholeTicks);
  const DirectX::XMVECTOR later = DirectX::XMLoadFloat3(&trail[(m_tick - wholeTicks) % trail.size()]);
  if (fraction <= 0.0f)
  {
    return later;
  }
  const DirectX::XMVECTOR earlier = DirectX::XMLoadFloat3(&trail[(m_tick - wholeTicks - 1) % trail.size()]);
  return DirectX::XMVectorLerp(later, earlier, fraction);
}

void Simulation::Restore(SoldierId _id)
{
  if (Soldier* soldier = FindMutable(_id))
  {
    soldier->vitals = Vitals{};
    soldier->motion.energyPoints = LIGHT_ENERGY_POINTS;
    soldier->motion.velocity = {};
    soldier->motion.dashTicksLeft = 0;
    soldier->ticksUntilShot = 0;
  }
}

void Simulation::Command(SoldierId _id, const SoldierCommand& _command)
{
  if (Soldier* soldier = FindMutable(_id))
  {
    soldier->command = _command;
  }
}

const Soldier* Simulation::Find(SoldierId _id) const noexcept
{
  const auto found = std::ranges::find(m_soldiers, _id, &Soldier::id);
  return found != m_soldiers.end() ? &*found : nullptr;
}

Soldier* Simulation::FindMutable(SoldierId _id) noexcept
{
  const auto found = std::ranges::find(m_soldiers, _id, &Soldier::id);
  return found != m_soldiers.end() ? &*found : nullptr;
}

void Simulation::Step()
{
  ++m_tick;
  m_events.clear();

  for (Soldier& soldier : m_soldiers)
  {
    if (!IsAlive(soldier.vitals))
    {
      continue;
    }
    StepMotion(soldier.motion, soldier.command.move, m_arena);
    StepVitals(soldier.vitals);
  }
  for (std::size_t index = 0; index < m_soldiers.size(); ++index)
  {
    m_trails[index][m_tick % m_trails[index].size()] = m_soldiers[index].motion.feet;
  }

  // Bolts already in flight move before anyone fires, so a bolt covers its first stretch in the tick after it leaves.
  StepBolts();

  for (Soldier& soldier : m_soldiers)
  {
    if (!IsAlive(soldier.vitals))
    {
      continue;
    }
    if (soldier.ticksUntilShot > 0)
    {
      --soldier.ticksUntilShot;
    }
    if ((soldier.command.move.buttons & Button::FIRE) != 0 && soldier.ticksUntilShot == 0)
    {
      Fire(soldier);
    }
  }
}

bool XM_CALLCONV Simulation::Trace(DirectX::FXMVECTOR _origin, DirectX::FXMVECTOR _direction, float _maxMeters, SoldierId _owner,
                                   float _ticksAgo, Impact& _outImpact) noexcept
{
  const std::optional<float> world = m_arena.RayMeters(_origin, _direction, _maxMeters);
  Impact impact{.meters = world.value_or(_maxMeters)};
  bool hitSomething = world.has_value();

  for (std::size_t index = 0; index < m_soldiers.size(); ++index)
  {
    Soldier& soldier = m_soldiers[index];
    if (soldier.id == _owner || !IsAlive(soldier.vitals))
    {
      continue;
    }
    const DirectX::XMVECTOR feet = FeetAgo(index, _ticksAgo);
    const std::optional<float> head = RayBoxMeters(_origin, _direction, impact.meters, HeadAt(feet));
    if (head.has_value())
    {
      impact = {.meters = head.value_or(0.0f), .soldier = &soldier, .toHead = true};
      hitSomething = true;
    }
    const std::optional<float> body = RayBoxMeters(_origin, _direction, impact.meters, BodyAt(feet));
    // The head was tested first, so on the same soldier the body only wins when the ray reaches it sooner.
    if (body.has_value() && (impact.soldier != &soldier || body.value_or(0.0f) < impact.meters))
    {
      impact = {.meters = body.value_or(0.0f), .soldier = &soldier, .toHead = false};
      hitSomething = true;
    }
  }

  _outImpact = impact;
  return hitSomething;
}

void XM_CALLCONV Simulation::Damage(SoldierId _source, Soldier& _target, WeaponKind _weapon, float _points, bool _toHead,
                                    DirectX::FXMVECTOR _position, DirectX::FXMVECTOR _direction)
{
  const DamageResult result = ApplyDamage(_target.vitals, SpecOf(_weapon).type, _points, _toHead);
  CombatEvent event{.kind = CombatEventKind::Hit, .source = _source, .target = _target.id, .weapon = _weapon, .toHead = _toHead};
  DirectX::XMStoreFloat3(&event.position, _position);
  DirectX::XMStoreFloat3(&event.direction, _direction);
  m_events.push_back(event);
  if (result.shieldBroke)
  {
    event.kind = CombatEventKind::ShieldBroke;
    m_events.push_back(event);
  }
  if (result.killed)
  {
    event.kind = CombatEventKind::Killed;
    m_events.push_back(event);
  }
}

void Simulation::StepBolts()
{
  const WeaponSpec& spec = PULSE_RIFLE;
  const float stepMeters = spec.boltMetersPerSecond * TICK_SECONDS;

  std::size_t kept = 0;
  for (std::size_t index = 0; index < m_bolts.size(); ++index)
  {
    Bolt bolt = m_bolts[index];
    const DirectX::XMVECTOR position = DirectX::XMLoadFloat3(&bolt.position);
    const DirectX::XMVECTOR direction = DirectX::XMLoadFloat3(&bolt.direction);
    const float reachMeters = std::min(stepMeters, spec.reachMeters - bolt.traveledMeters);
    Impact impact;
    // A bolt is a thing in the world and meets soldiers where they are now. Only an instant shot looks back.
    if (Trace(position, direction, reachMeters, bolt.owner, 0.0f, impact))
    {
      if (impact.soldier != nullptr)
      {
        Damage(bolt.owner, *impact.soldier, WeaponKind::PulseRifle, spec.damagePoints, impact.toHead,
               DirectX::XMVectorAdd(position, DirectX::XMVectorScale(direction, impact.meters)), direction);
      }
      continue;
    }
    DirectX::XMStoreFloat3(&bolt.position, DirectX::XMVectorAdd(position, DirectX::XMVectorScale(direction, reachMeters)));
    bolt.traveledMeters += reachMeters;
    if (bolt.traveledMeters < spec.reachMeters)
    {
      m_bolts[kept++] = bolt;
    }
  }
  m_bolts.resize(kept);
}

void Simulation::Fire(Soldier& _soldier)
{
  const WeaponKind weapon = _soldier.command.weapon;
  const WeaponSpec& spec = SpecOf(weapon);
  const DirectX::XMVECTOR origin = ShotOriginOf(_soldier);
  const SoldierCommand& command = _soldier.command;
  const DirectX::XMVECTOR direction =
    AimOf(command.move.yawRadians + command.aimYawOffsetRadians, command.move.pitchRadians + command.aimPitchOffsetRadians);

  _soldier.ticksUntilShot = spec.ticksBetweenShots;
  CombatEvent& fired =
    m_events.emplace_back(CombatEvent{.kind = CombatEventKind::Fired, .source = _soldier.id, .target = _soldier.id, .weapon = weapon});
  DirectX::XMStoreFloat3(&fired.position, origin);
  DirectX::XMStoreFloat3(&fired.direction, direction);

  if (spec.boltMetersPerSecond > 0.0f)
  {
    m_bolts.push_back({.position = fired.position, .direction = fired.direction, .traveledMeters = 0.0f, .owner = _soldier.id});
    return;
  }

  Impact impact;
  if (Trace(origin, direction, spec.reachMeters, _soldier.id, _soldier.command.seenTicksAgo, impact) && impact.soldier != nullptr)
  {
    Damage(_soldier.id, *impact.soldier, weapon, DamageAt(spec, impact.meters), impact.toHead,
           DirectX::XMVectorAdd(origin, DirectX::XMVectorScale(direction, impact.meters)), direction);
  }
}

} // namespace Game
