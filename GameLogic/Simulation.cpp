#include "pch.h"

#include "Simulation.h"

#include "Box.h"
#include "RunnerMotion.h"
#include "SoldierShape.h"
#include "Tuning.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <utility>

using namespace DirectX;

namespace Game
{

namespace
{

// Nearer than this two bodies are on one spot, and the line between them says nothing.
constexpr float SAME_SPOT_METERS = 1.0e-4f;

} // namespace

XMVECTOR XM_CALLCONV ShotOriginOf(const Soldier& _soldier) noexcept
{
  return ShotOriginOf(_soldier.kind, XMLoadFloat3(&_soldier.motion.feet));
}

Simulation::Simulation(Arena _arena)
  : m_arena(std::move(_arena))
{
}

SoldierId Simulation::Spawn(float _xMeters, float _zMeters, float _yawRadians, BodyKind _kind)
{
  // A number is used again once the server has run long enough to come round to it, and never while
  // its body stands. Zero is nobody.
  constexpr std::size_t MOST_BODIES = 0xFFFF;
  if (m_soldiers.size() >= MOST_BODIES)
  {
    return 0;
  }
  Soldier soldier;
  do
  {
    soldier.id = m_nextId;
    m_nextId = m_nextId == MOST_BODIES ? SoldierId{1} : static_cast<SoldierId>(m_nextId + 1);
  } while (Find(soldier.id) != nullptr);
  soldier.kind = _kind;
  soldier.vitals = VitalsOf(_kind, 1.0f);
  soldier.command.move.yawRadians = _yawRadians;
  m_soldiers.push_back(soldier);
  m_trails.emplace_back();
  StandAt(m_soldiers.size() - 1, _xMeters, _zMeters);
  return soldier.id;
}

void Simulation::Remove(SoldierId _id)
{
  const auto found = std::ranges::find(m_soldiers, _id, &Soldier::id);
  if (found != m_soldiers.end())
  {
    m_trails.erase(m_trails.begin() + (found - m_soldiers.begin()));
    m_soldiers.erase(found);
  }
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
  const XMVECTOR above = XMVectorSetY(m_arena.KeepClear(XMVectorSet(_xMeters, 0.0f, _zMeters, 0.0f)), 1.0e4f);
  XMStoreFloat3(&motion.feet, XMVectorSetY(above, m_arena.FloorMeters(above)));
  motion.velocity = {};
  motion.dashTicksLeft = 0;
  motion.grounded = true;
  // It was nowhere else before: a shot at the past must not find it on the way here.
  m_trails[_index].fill(motion.feet);
}

XMVECTOR XM_CALLCONV Simulation::FeetAgo(std::size_t _index, float _ticksAgo) const noexcept
{
  const Trail& trail = m_trails[_index];
  const float limitTicks = static_cast<float>(std::min(m_tick, MAX_REWIND_TICKS));
  const float ticksAgo = std::clamp(_ticksAgo, 0.0f, limitTicks);
  const auto wholeTicks = static_cast<std::uint32_t>(ticksAgo);
  const float fraction = ticksAgo - static_cast<float>(wholeTicks);
  const XMVECTOR later = XMLoadFloat3(&trail[(m_tick - wholeTicks) % trail.size()]);
  if (fraction <= 0.0f)
  {
    return later;
  }
  const XMVECTOR earlier = XMLoadFloat3(&trail[(m_tick - wholeTicks - 1) % trail.size()]);
  return XMVectorLerp(later, earlier, fraction);
}

void Simulation::Restore(SoldierId _id, float _strength)
{
  if (Soldier* soldier = FindMutable(_id))
  {
    soldier->vitals = VitalsOf(soldier->kind, _strength);
    soldier->motion.energyPoints = LIGHT_ENERGY_POINTS;
    soldier->motion.velocity = {};
    soldier->motion.dashTicksLeft = 0;
    soldier->ticksUntilShot = 0;
  }
}

void Simulation::Mend(SoldierId _id)
{
  if (Soldier* soldier = FindMutable(_id))
  {
    soldier->vitals = VitalsOf(soldier->kind, 1.0f);
    soldier->motion.energyPoints = LIGHT_ENERGY_POINTS;
  }
}

void Simulation::SetModules(SoldierId _id, ModuleSet _modules)
{
  if (Soldier* soldier = FindMutable(_id))
  {
    soldier->motion.modules = static_cast<ModuleSet>(_modules & EVERY_MODULE);
  }
}

void Simulation::SetCarries(SoldierId _id, bool _carries)
{
  if (Soldier* soldier = FindMutable(_id))
  {
    soldier->motion.carries = _carries;
  }
}

void Simulation::SetGivesWay(SoldierId _id, bool _givesWay)
{
  if (Soldier* soldier = FindMutable(_id))
  {
    soldier->givesWay = _givesWay;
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

void Simulation::KeepApart()
{
  // Twice over every pair: first those that both give way, which share the shove, and then those of
  // which one stands its ground, so that nobody is left inside a body that will not move for it.
  for (const bool bothGiveWay : {true, false})
  {
    for (std::size_t first = 0; first < m_soldiers.size(); ++first)
    {
      for (std::size_t second = first + 1; second < m_soldiers.size(); ++second)
      {
        Soldier& one = m_soldiers[first];
        Soldier& other = m_soldiers[second];
        if ((one.givesWay && other.givesWay) != bothGiveWay || (!one.givesWay && !other.givesWay) || !IsAlive(one.vitals) ||
            !IsAlive(other.vitals))
        {
          continue;
        }
        // One that is above the other, on a box or in a leap, is not in its way.
        if (one.motion.feet.y >= other.motion.feet.y + BodyHeightMeters(other.kind) ||
            other.motion.feet.y >= one.motion.feet.y + BodyHeightMeters(one.kind))
        {
          continue;
        }
        const XMVECTOR between = XMVectorSetY(XMVectorSubtract(XMLoadFloat3(&other.motion.feet), XMLoadFloat3(&one.motion.feet)), 0.0f);
        const float apartMeters = XMVectorGetX(XMVector3Length(between));
        const float roomMeters = BodyRadiusMeters(one.kind) + BodyRadiusMeters(other.kind);
        if (apartMeters >= roomMeters)
        {
          continue;
        }
        // Two on one spot have no way apart of their own: they are given one, the same every time.
        const XMVECTOR away =
          apartMeters > SAME_SPOT_METERS ? XMVectorScale(between, 1.0f / apartMeters) : FacingOf(static_cast<float>(first));
        const float shoveMeters = std::min(roomMeters - apartMeters, MOST_SHOVE_METERS_PER_TICK);
        const float share = bothGiveWay ? 0.5f : 1.0f;
        if (one.givesWay)
        {
          Shove(one, XMVectorScale(away, -shoveMeters * share));
        }
        if (other.givesWay)
        {
          Shove(other, XMVectorScale(away, shoveMeters * share));
        }
      }
    }
  }
}

void XM_CALLCONV Simulation::Shove(Soldier& _soldier, FXMVECTOR _byMeters) const noexcept
{
  const XMVECTOR feet = XMLoadFloat3(&_soldier.motion.feet);
  XMVECTOR shoved = XMVectorAdd(feet, _byMeters);
  if (_soldier.kind == BodyKind::Runner)
  {
    // A runner's own motion would stand it on top of whatever it is shoved into. Cover stops the shove instead.
    shoved = m_arena.KeepInside(shoved);
    if (RunnerFloorMeters(m_arena, XMVectorGetX(shoved), XMVectorGetZ(shoved)) - XMVectorGetY(feet) > STEP_HEIGHT_METERS)
    {
      return;
    }
  }
  else
  {
    shoved = m_arena.KeepClear(shoved);
  }
  // The height is its own motion's to settle in the next tick: on the ground it follows the floor, and in the air it falls.
  XMStoreFloat3(&_soldier.motion.feet, shoved);
}

void Simulation::Step()
{
  ++m_tick;
  m_events.clear();

  for (Soldier& soldier : m_soldiers)
  {
    if (!IsAlive(soldier.vitals))
    {
      StepFallen(soldier.motion,
                 soldier.kind == BodyKind::Runner ? RUNNER_LEAP_GRAVITY_METERS_PER_SECOND_SQUARED : GRAVITY_METERS_PER_SECOND_SQUARED,
                 m_arena);
      continue;
    }
    if (soldier.kind == BodyKind::Runner)
    {
      StepRunnerMotion(soldier.motion, soldier.command.move, m_arena);
    }
    else
    {
      // The overcharge fires on the press, as a dash does: a key that is held does not fire it again
      // the moment it is ready. The press is read before the motion step takes the buttons as last tick's.
      const auto pressed = static_cast<std::uint8_t>(soldier.command.move.buttons & ~soldier.motion.buttonsLastTick);
      if ((pressed & Button::OVERCHARGE) != 0 && Owns(soldier.motion.modules, ModuleKind::Overcharge))
      {
        (void)Overcharge(soldier.vitals);
      }
      StepMotion(soldier.motion, soldier.command.move, m_arena);
    }
    StepVitals(soldier.vitals);
  }
  KeepApart();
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

bool XM_CALLCONV Simulation::Trace(FXMVECTOR _origin, FXMVECTOR _direction, float _maxMeters, SoldierId _owner, float _ticksAgo,
                                   bool _sparesRunners, Impact& _outImpact) noexcept
{
  const std::optional<float> world = m_arena.RayMeters(_origin, _direction, _maxMeters);
  Impact impact{.meters = world.value_or(_maxMeters)};
  bool hitSomething = world.has_value();

  for (std::size_t index = 0; index < m_soldiers.size(); ++index)
  {
    Soldier& soldier = m_soldiers[index];
    if (soldier.id == _owner || !IsAlive(soldier.vitals) || (_sparesRunners && soldier.kind == BodyKind::Runner))
    {
      continue;
    }
    const XMVECTOR feet = FeetAgo(index, _ticksAgo);
    if (const std::optional<Box> headBox = HeadOf(soldier.kind, feet); headBox.has_value())
    {
      const std::optional<float> head = RayBoxMeters(_origin, _direction, impact.meters, *headBox);
      if (head.has_value())
      {
        impact = {.meters = head.value_or(0.0f), .soldier = &soldier, .toHead = true};
        hitSomething = true;
      }
    }
    const std::optional<float> body = RayBoxMeters(_origin, _direction, impact.meters, BodyOf(soldier.kind, feet));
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
                                    FXMVECTOR _position, FXMVECTOR _direction)
{
  const DamageResult result = ApplyDamage(_target.vitals, SpecOf(_weapon).type, _points, _toHead);
  CombatEvent event{.kind = CombatEventKind::Hit,
                    .source = _source,
                    .target = _target.id,
                    .weapon = _weapon,
                    .toHead = _toHead,
                    .onShield = result.shieldPoints > 0.0f};
  XMStoreFloat3(&event.position, _position);
  XMStoreFloat3(&event.direction, _direction);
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
    const XMVECTOR position = XMLoadFloat3(&bolt.position);
    const XMVECTOR direction = XMLoadFloat3(&bolt.direction);
    const float reachMeters = std::min(stepMeters, spec.reachMeters - bolt.traveledMeters);
    Impact impact;
    // A bolt flies through the fight as its shooter saw it: it meets a soldier where that soldier was drawn
    // on the shooter's screen. So the lead a player gives is the bolt's flight and nothing hidden on top.
    if (Trace(position, direction, reachMeters, bolt.owner, bolt.seenTicksAgo, false, impact))
    {
      if (impact.soldier != nullptr)
      {
        Damage(bolt.owner, *impact.soldier, WeaponKind::PulseRifle, spec.damagePoints, impact.toHead,
               XMVectorAdd(position, XMVectorScale(direction, impact.meters)), direction);
      }
      continue;
    }
    XMStoreFloat3(&bolt.position, XMVectorAdd(position, XMVectorScale(direction, reachMeters)));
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
  const XMVECTOR origin = ShotOriginOf(_soldier);
  const SoldierCommand& command = _soldier.command;
  const XMVECTOR direction =
    AimOf(command.move.yawRadians + command.aimYawOffsetRadians, command.move.pitchRadians + command.aimPitchOffsetRadians);

  _soldier.ticksUntilShot = spec.ticksBetweenShots;
  CombatEvent& fired =
    m_events.emplace_back(CombatEvent{.kind = CombatEventKind::Fired, .source = _soldier.id, .target = _soldier.id, .weapon = weapon});
  XMStoreFloat3(&fired.position, origin);
  XMStoreFloat3(&fired.direction, direction);

  if (spec.boltMetersPerSecond > 0.0f)
  {
    m_bolts.push_back({.position = fired.position,
                       .direction = fired.direction,
                       .traveledMeters = 0.0f,
                       .seenTicksAgo = command.seenTicksAgo,
                       .owner = _soldier.id});
    return;
  }

  Impact impact;
  const bool sparesRunners = weapon == WeaponKind::Strike && _soldier.kind == BodyKind::Runner;
  if (Trace(origin, direction, spec.reachMeters, _soldier.id, _soldier.command.seenTicksAgo, sparesRunners, impact) &&
      impact.soldier != nullptr)
  {
    Damage(_soldier.id, *impact.soldier, weapon, DamageAt(spec, impact.meters), impact.toHead,
           XMVectorAdd(origin, XMVectorScale(direction, impact.meters)), direction);
  }
}

} // namespace Game
