#include "pch.h"

#include "Simulation.h"

#include "Box.h"
#include "Tuning.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <utility>

namespace Game
{

namespace
{

constexpr float SHOT_ORIGIN_HEIGHT_METERS = 1.4f;
constexpr float HEAD_BASE_METERS = 1.5f;
constexpr float HEAD_HALF_WIDTH_METERS = 0.16f;

// The MVP starts with two hit volumes that do not turn with the soldier: a body and a head. The combat
// document proposes six that match the model; they arrive with the skinned soldier.
[[nodiscard]] Box BodyOf(const Soldier& _soldier) noexcept
{
  const Neuron::Vec3& feet = _soldier.motion.feet;
  return {.min = {feet.x - CHARACTER_RADIUS_METERS, feet.y, feet.z - CHARACTER_RADIUS_METERS},
          .max = {feet.x + CHARACTER_RADIUS_METERS, feet.y + HEAD_BASE_METERS, feet.z + CHARACTER_RADIUS_METERS}};
}

[[nodiscard]] Box HeadOf(const Soldier& _soldier) noexcept
{
  const Neuron::Vec3& feet = _soldier.motion.feet;
  return {.min = {feet.x - HEAD_HALF_WIDTH_METERS, feet.y + HEAD_BASE_METERS, feet.z - HEAD_HALF_WIDTH_METERS},
          .max = {feet.x + HEAD_HALF_WIDTH_METERS, feet.y + CHARACTER_HEIGHT_METERS, feet.z + HEAD_HALF_WIDTH_METERS}};
}

} // namespace

Neuron::Vec3 ShotOriginOf(const Soldier& _soldier) noexcept
{
  return _soldier.motion.feet + Neuron::Vec3{0.0f, SHOT_ORIGIN_HEIGHT_METERS, 0.0f};
}

Simulation::Simulation(Arena _arena)
  : m_arena(std::move(_arena))
{
}

SoldierId Simulation::Spawn(float _xMeters, float _zMeters, float _yawRadians)
{
  Soldier soldier;
  soldier.id = m_nextId++;
  soldier.motion.feet = m_arena.KeepClear({_xMeters, 0.0f, _zMeters});
  // Start above everything at that point, so that the floor found is the top of a box and not the ground inside it.
  soldier.motion.feet.y = 1.0e4f;
  soldier.motion.feet.y = m_arena.FloorMeters(soldier.motion.feet);
  soldier.motion.grounded = true;
  soldier.command.move.yawRadians = _yawRadians;
  m_soldiers.push_back(soldier);
  return soldier.id;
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

bool Simulation::Trace(const Neuron::Vec3& _origin, const Neuron::Vec3& _direction, float _maxMeters, SoldierId _owner,
                       Impact& _outImpact) noexcept
{
  const std::optional<float> world = m_arena.RayMeters(_origin, _direction, _maxMeters);
  Impact impact{.meters = world.value_or(_maxMeters)};
  bool hitSomething = world.has_value();

  for (Soldier& soldier : m_soldiers)
  {
    if (soldier.id == _owner || !IsAlive(soldier.vitals))
    {
      continue;
    }
    const std::optional<float> head = RayBoxMeters(_origin, _direction, impact.meters, HeadOf(soldier));
    if (head.has_value())
    {
      impact = {.meters = head.value_or(0.0f), .soldier = &soldier, .toHead = true};
      hitSomething = true;
    }
    const std::optional<float> body = RayBoxMeters(_origin, _direction, impact.meters, BodyOf(soldier));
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

void Simulation::Damage(SoldierId _source, Soldier& _target, WeaponKind _weapon, float _points, bool _toHead, const Neuron::Vec3& _position,
                        const Neuron::Vec3& _direction)
{
  const DamageResult result = ApplyDamage(_target.vitals, SpecOf(_weapon).type, _points, _toHead);
  CombatEvent event{.kind = CombatEventKind::Hit,
                    .source = _source,
                    .target = _target.id,
                    .weapon = _weapon,
                    .position = _position,
                    .direction = _direction,
                    .toHead = _toHead};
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
    const float reachMeters = std::min(stepMeters, spec.reachMeters - bolt.traveledMeters);
    Impact impact;
    if (Trace(bolt.position, bolt.direction, reachMeters, bolt.owner, impact))
    {
      if (impact.soldier != nullptr)
      {
        Damage(bolt.owner, *impact.soldier, WeaponKind::PulseRifle, spec.damagePoints, impact.toHead,
               bolt.position + bolt.direction * impact.meters, bolt.direction);
      }
      continue;
    }
    bolt.position = bolt.position + bolt.direction * reachMeters;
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
  const Neuron::Vec3 origin = ShotOriginOf(_soldier);
  const Neuron::Vec3 direction = AimOf(_soldier.command.move.yawRadians, _soldier.command.move.pitchRadians);

  _soldier.ticksUntilShot = spec.ticksBetweenShots;
  m_events.push_back({.kind = CombatEventKind::Fired,
                      .source = _soldier.id,
                      .target = _soldier.id,
                      .weapon = weapon,
                      .position = origin,
                      .direction = direction});

  if (spec.boltMetersPerSecond > 0.0f)
  {
    m_bolts.push_back({.position = origin, .direction = direction, .traveledMeters = 0.0f, .owner = _soldier.id});
    return;
  }

  Impact impact;
  if (Trace(origin, direction, spec.reachMeters, _soldier.id, impact) && impact.soldier != nullptr)
  {
    Damage(_soldier.id, *impact.soldier, weapon, DamageAt(spec, impact.meters), impact.toHead, origin + direction * impact.meters,
           direction);
  }
}

} // namespace Game
