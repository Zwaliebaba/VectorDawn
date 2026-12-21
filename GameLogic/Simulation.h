#pragma once

#include "Arena.h"
#include "Motion.h"
#include "Vec3.h"
#include "Vitals.h"
#include "Weapon.h"

#include <cstdint>
#include <vector>

namespace Game
{

using SoldierId = std::uint16_t;

/// What one soldier, the player's or an AI's, asks for in one tick. Shots go where the yaw and pitch of `move` aim.
struct SoldierCommand
{
  MoveInput move;
  WeaponKind weapon = WeaponKind::PulseRifle;
};

/// One combatant. The player and the AI soldiers are the same thing to the simulation.
struct Soldier
{
  SoldierId id = 0;
  MotionState motion;
  Vitals vitals;
  SoldierCommand command;
  std::uint8_t ticksUntilShot = 0;
};

/// A bolt in flight. Bolts exist on the server only; a client is told that a weapon fired.
struct Bolt
{
  Neuron::Vec3 position;
  Neuron::Vec3 direction;
  float traveledMeters = 0.0f;
  SoldierId owner = 0;
};

enum class CombatEventKind : std::uint8_t
{
  Fired,
  Hit,
  ShieldBroke,
  Killed
};

/// Something that happened in the last step and that a client has to see or hear.
struct CombatEvent
{
  CombatEventKind kind = CombatEventKind::Fired;
  SoldierId source = 0; // who fired
  SoldierId target = 0; // who was hit; the source again for `Fired`
  WeaponKind weapon = WeaponKind::PulseRifle;
  Neuron::Vec3 position; // the muzzle for `Fired`, the point of impact otherwise
  bool toHead = false;
};

/// The authoritative fight: soldiers, their shots, and what the shots do. One `Step` is one tick of
/// thirty a second. It knows nothing of the network; whoever owns it feeds commands in and reads state out.
class Simulation
{
public:
  explicit Simulation(Arena _arena);

  /// Add a soldier standing on the floor at a point, at full strength.
  SoldierId Spawn(float _xMeters, float _zMeters, float _yawRadians);

  /// Put a soldier back at full strength where it stands. This is how the MVP's player reappears.
  void Restore(SoldierId _id);

  /// What a soldier does from the next step on, until it is told otherwise.
  void Command(SoldierId _id, const SoldierCommand& _command);

  void Step();

  [[nodiscard]] const Arena& World() const noexcept
  {
    return m_arena;
  }
  [[nodiscard]] const std::vector<Soldier>& Soldiers() const noexcept
  {
    return m_soldiers;
  }
  [[nodiscard]] const std::vector<Bolt>& Bolts() const noexcept
  {
    return m_bolts;
  }
  [[nodiscard]] const std::vector<CombatEvent>& Events() const noexcept
  {
    return m_events;
  }
  [[nodiscard]] std::uint32_t Tick() const noexcept
  {
    return m_tick;
  }
  [[nodiscard]] const Soldier* Find(SoldierId _id) const noexcept;

private:
  struct Impact
  {
    float meters = 0.0f;
    Soldier* soldier = nullptr; // null when the shot ends on the ground or on cover
    bool toHead = false;
  };

  [[nodiscard]] Soldier* FindMutable(SoldierId _id) noexcept;
  [[nodiscard]] bool Trace(const Neuron::Vec3& _origin, const Neuron::Vec3& _direction, float _maxMeters, SoldierId _owner,
                           Impact& _outImpact) noexcept;
  void Damage(SoldierId _source, Soldier& _target, WeaponKind _weapon, float _points, bool _toHead, const Neuron::Vec3& _position);
  void StepBolts();
  void Fire(Soldier& _soldier);

  Arena m_arena;
  std::vector<Soldier> m_soldiers;
  std::vector<Bolt> m_bolts;
  std::vector<CombatEvent> m_events;
  std::uint32_t m_tick = 0;
  SoldierId m_nextId = 1;
};

/// Where a soldier's shots start: a point at chest height. The MVP's camera replaces this with the muzzle
/// and the point under the crosshair when it is built.
[[nodiscard]] Neuron::Vec3 ShotOriginOf(const Soldier& _soldier) noexcept;

} // namespace Game
