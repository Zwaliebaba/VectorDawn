#pragma once

#include <DirectXMath.h>

#include "Arena.h"
#include "BodyKind.h"
#include "CombatEvent.h"
#include "Motion.h"
#include "Vitals.h"
#include "Weapon.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace Game
{

/// What one soldier, the player's or an AI's, asks for in one tick. Shots go where the yaw and pitch of `move` aim.
struct SoldierCommand
{
  MoveInput move;
  WeaponKind weapon = WeaponKind::PulseRifle;
  // How old the picture of the other soldiers is that this one aims by, in ticks. A shot is tested against
  // where they stood that long ago, as far back as MAX_REWIND_TICKS, and a bolt for the whole of its
  // flight. Zero for whoever sees the fight as it is.
  float seenTicksAgo = 0.0f;
  // How far the shot leaves to the side of, and above, where `move` faces. A camera that is not where the
  // weapon is looks at the target along another line than the shot must take (ADR-017).
  float aimYawOffsetRadians = 0.0f;
  float aimPitchOffsetRadians = 0.0f;
  // How far into the wind-up of a blow this is, from 0, not striking, to 1 as it lands. The simulation
  // does nothing with it; it is what a client is told, so that the blow can be seen coming.
  float windUp = 0.0f;
};

/// One combatant. The player and the AI soldiers are the same thing to the simulation, and a runner
/// differs from them in its kind alone: its shape, its strength and the rule it moves by (ADR-031).
struct Soldier
{
  SoldierId id = 0;
  BodyKind kind = BodyKind::Soldier;
  MotionState motion;
  Vitals vitals;
  SoldierCommand command;
  std::uint8_t ticksUntilShot = 0;
  // Whether this body is moved out of the way of another it runs into (ADR-035). One that does not is
  // never moved by anyone, and those that do go around it.
  bool givesWay = false;
};

/// The furthest a body is moved out of another's way in one tick. Two that meet are shoved apart at
/// this pace and do not jump, so for a few ticks they may still overlap.
inline constexpr float MOST_SHOVE_METERS_PER_TICK = 0.2f;

/// A bolt in flight. Bolts exist on the server only; a client is told that a weapon fired.
struct Bolt
{
  DirectX::XMFLOAT3 position{};
  DirectX::XMFLOAT3 direction{};
  float traveledMeters = 0.0f;
  // How old the shooter's picture of the fight was when it fired. The bolt flies through that picture:
  // it meets each soldier where the shooter saw it, this many ticks behind where it is (ADR-015).
  float seenTicksAgo = 0.0f;
  SoldierId owner = 0;
};

/// The authoritative fight: soldiers, their shots, and what the shots do. One `Step` is one tick of
/// thirty a second. It knows nothing of the network; whoever owns it feeds commands in and reads state out.
class Simulation
{
public:
  explicit Simulation(Arena _arena);

  /// Add a body standing on the floor at a point, at the full strength of its kind. Zero when every
  /// number a body can have is taken.
  SoldierId Spawn(float _xMeters, float _zMeters, float _yawRadians, BodyKind _kind = BodyKind::Soldier);

  /// Take a body out of the fight for good: its player has left, or it was there for one who has. A
  /// bolt it fired flies on.
  void Remove(SoldierId _id);

  /// Put a soldier back at full strength where it stands. This is how the MVP's player reappears.
  /// `_strength` is the part of what its kind is built with, the light frame's shield and plating for a
  /// soldier, that is full for this one.
  void Restore(SoldierId _id, float _strength = 1.0f);

  /// Make a body whole as it goes: full shield, plating and energy, and nothing else of it touched.
  /// `Restore` also stops it, which a body that is walking shows as a jolt: its client predicted the
  /// next step at the speed it had, and is put right by the snapshot that follows.
  void Mend(SoldierId _id);

  /// Stand a soldier on the floor at another point, at rest. It keeps its strength, and nobody can hit where it was.
  void Place(SoldierId _id, float _xMeters, float _zMeters);

  /// Say which modules a body is fitted with (ADR-045). It keeps them when it is restored or placed.
  void SetModules(SoldierId _id, ModuleSet _modules);

  /// Say whether a body carries a case (ADR-097): one that does cannot sprint. It carries it until it is told otherwise.
  void SetCarries(SoldierId _id, bool _carries);

  /// Say whether a body gives way to the bodies it runs into. A body starts out as one that does not,
  /// which is what a player's has to be: its owner predicts where it goes from the ground alone (ADR-016),
  /// and cannot know who shoved it.
  void SetGivesWay(SoldierId _id, bool _givesWay);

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

  // Where a soldier's feet were at the end of each of the last ticks, at `tick % size`.
  using Trail = std::array<DirectX::XMFLOAT3, MAX_REWIND_TICKS + 1>;

  [[nodiscard]] Soldier* FindMutable(SoldierId _id) noexcept;
  void StandAt(std::size_t _index, float _xMeters, float _zMeters);
  [[nodiscard]] DirectX::XMVECTOR XM_CALLCONV FeetAgo(std::size_t _index, float _ticksAgo) const noexcept;
  // `_sparesRunners` is for a runner's blow: it goes through the rest of its pack, which crowds the same target.
  [[nodiscard]] bool XM_CALLCONV Trace(DirectX::FXMVECTOR _origin, DirectX::FXMVECTOR _direction, float _maxMeters, SoldierId _owner,
                                       float _ticksAgo, bool _sparesRunners, Impact& _outImpact) noexcept;
  void XM_CALLCONV Damage(SoldierId _source, Soldier& _target, WeaponKind _weapon, float _points, bool _toHead,
                          DirectX::FXMVECTOR _position, DirectX::FXMVECTOR _direction);
  void KeepApart();
  void XM_CALLCONV Shove(Soldier& _soldier, DirectX::FXMVECTOR _byMeters) const noexcept;
  void StepBolts();
  void Fire(Soldier& _soldier);

  Arena m_arena;
  std::vector<Soldier> m_soldiers;
  std::vector<Trail> m_trails; // one for each of `m_soldiers`
  std::vector<Bolt> m_bolts;
  std::vector<CombatEvent> m_events;
  std::uint32_t m_tick = 0;
  SoldierId m_nextId = 1;
};

/// Where a soldier's shots start: a point at chest height. A runner's blows start in the middle of it.
[[nodiscard]] DirectX::XMVECTOR XM_CALLCONV ShotOriginOf(const Soldier& _soldier) noexcept;

} // namespace Game
