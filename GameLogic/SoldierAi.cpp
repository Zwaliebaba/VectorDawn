#include "pch.h"

#include "SoldierAi.h"

#include "Motion.h"
#include "Vitals.h"
#include "Weapon.h"

#include <algorithm>
#include <cmath>
#include <optional>

namespace Game
{

namespace
{

// The middle of the body volume: the place a player aims for when the head is not worth the risk.
constexpr float AIM_HEIGHT_METERS = 1.0f;

// A soldier that wants to walk and covers less than a quarter of a running step is against something.
constexpr float BLOCKED_METERS_PER_TICK = LIGHT_RUN_METERS_PER_SECOND * TICK_SECONDS * 0.25f;
constexpr std::uint8_t BLOCKED_TICKS = 6;
constexpr std::uint8_t SIDESTEP_TICKS = 20;

constexpr DirectX::XMVECTORF32 AIM_FROM_FEET = {{{0.0f, AIM_HEIGHT_METERS, 0.0f, 0.0f}}};

// A vector without its rise or fall.
[[nodiscard]] DirectX::XMVECTOR XM_CALLCONV Level(DirectX::FXMVECTOR _a) noexcept
{
  return DirectX::XMVectorSetY(_a, 0.0f);
}

[[nodiscard]] float XM_CALLCONV LengthOf(DirectX::FXMVECTOR _a) noexcept
{
  return DirectX::XMVectorGetX(DirectX::XMVector3Length(_a));
}

} // namespace

SoldierAi::SoldierAi(const SoldierAiTuning& _tuning) noexcept
  : m_tuning(_tuning)
{
  m_tuning.reactionTicks = static_cast<std::uint8_t>(std::min<std::size_t>(m_tuning.reactionTicks, MAX_REACTION_TICKS));
}

void SoldierAi::Reset() noexcept
{
  const SoldierAiTuning tuning = m_tuning;
  *this = SoldierAi(tuning);
}

void SoldierAi::Remember(const Soldier& _target) noexcept
{
  // The speed is what the eye sees, the ground covered since the last look, and not what the target's legs
  // ask for: a target running into a wall is standing still.
  const DirectX::XMVECTOR feet = DirectX::XMLoadFloat3(&_target.motion.feet);
  const DirectX::XMVECTOR before = m_sightingCount > 0 ? DirectX::XMLoadFloat3(&m_sightings[m_newestSighting].feet) : feet;
  m_newestSighting = (m_newestSighting + 1) % m_sightings.size();
  Sighting& sighting = m_sightings[m_newestSighting];
  sighting.feet = _target.motion.feet;
  DirectX::XMStoreFloat3(&sighting.velocity,
                         DirectX::XMVectorScale(Level(DirectX::XMVectorSubtract(feet, before)), static_cast<float>(TICKS_PER_SECOND)));
  m_sightingCount = std::min(m_sightingCount + 1, m_sightings.size());
}

const SoldierAi::Sighting& SoldierAi::Recall(std::size_t _ticksAgo) const noexcept
{
  return m_sightings[(m_newestSighting + m_sightings.size() - _ticksAgo) % m_sightings.size()];
}

SoldierCommand SoldierAi::Think(const Arena& _arena, const Soldier& _self, const Soldier* _target, Random& _random) noexcept
{
  SoldierCommand command{.move = {.yawRadians = _self.command.move.yawRadians}, .weapon = m_weapon};
  if (_target == nullptr || !IsAlive(_target->vitals) || !IsAlive(_self.vitals))
  {
    // Nobody to fight: stand, and start from nothing when somebody turns up.
    Reset();
    return command;
  }
  Remember(*_target);

  const DirectX::XMVECTOR selfFeet = DirectX::XMLoadFloat3(&_self.motion.feet);
  const DirectX::XMVECTOR targetFeet = DirectX::XMLoadFloat3(&_target->motion.feet);
  const DirectX::XMVECTOR eye = ShotOriginOf(_self);
  const DirectX::XMVECTOR toChest = DirectX::XMVectorSubtract(DirectX::XMVectorAdd(targetFeet, AIM_FROM_FEET), eye);
  const float sightMeters = LengthOf(toChest);
  const bool sees =
    sightMeters < 1.0e-3f || !_arena.RayMeters(eye, DirectX::XMVectorScale(toChest, 1.0f / sightMeters), sightMeters).has_value();
  m_ticksSeen = sees ? static_cast<std::uint16_t>(std::min(m_ticksSeen + 1, 0xFFFF)) : std::uint16_t{0};

  // Fall back once for each time the shield breaks: until there is distance, or until it has taken too long.
  const bool shieldDown = _self.vitals.shieldPoints <= 0.0f;
  if (!shieldDown)
  {
    m_fellBack = false;
    m_ticksFallingBack = 0;
  }
  bool fallingBack = shieldDown && !m_fellBack;
  if (fallingBack)
  {
    ++m_ticksFallingBack;
    const float apartMeters = LengthOf(Level(DirectX::XMVectorSubtract(targetFeet, selfFeet)));
    if (apartMeters >= m_tuning.fallBackMeters - m_tuning.arriveMeters || m_ticksFallingBack > m_tuning.fallBackMaxTicks)
    {
      m_fellBack = true;
      fallingBack = false;
    }
  }
  m_mode = fallingBack ? SoldierAiMode::FallBack : (sees ? SoldierAiMode::Engage : SoldierAiMode::Advance);

  // Bolts for a shield and slugs for plating, as a player would, and slugs for anything bolts do not reach.
  const WeaponKind wanted =
    _target->vitals.shieldPoints > 0.0f && sightMeters < PULSE_RIFLE.reachMeters ? WeaponKind::PulseRifle : WeaponKind::Autorifle;
  if (wanted != m_weapon)
  {
    m_weapon = wanted;
    m_ticksUntilSwitched = m_tuning.weaponSwitchTicks;
  }
  else if (m_ticksUntilSwitched > 0)
  {
    --m_ticksUntilSwitched;
  }
  command.weapon = m_weapon;

  Aim(_self, m_weapon, _random, command.move);

  // The body moves one way while the weapon points another, so the heading is split along and across the aim.
  const DirectX::XMVECTOR heading = Heading(_arena, _self, *_target, _random);
  const DirectX::XMVECTOR facing = FacingOf(command.move.yawRadians);
  command.move.forward = DirectX::XMVectorGetX(DirectX::XMVector3Dot(heading, facing));
  command.move.right = DirectX::XMVectorGetX(DirectX::XMVector3Dot(heading, AcrossOf(facing)));

  if (m_mode != SoldierAiMode::Engage)
  {
    command.move.buttons = static_cast<std::uint8_t>(command.move.buttons | Button::SPRINT);
  }
  if (fallingBack && m_ticksFallingBack == 1)
  {
    command.move.buttons = static_cast<std::uint8_t>(command.move.buttons | Button::DASH);
  }
  const bool ready = m_ticksSeen >= m_tuning.reactionTicks && m_ticksUntilSwitched == 0;
  if (m_mode == SoldierAiMode::Engage && ready && sightMeters <= SpecOf(m_weapon).reachMeters)
  {
    command.move.buttons = static_cast<std::uint8_t>(command.move.buttons | Button::FIRE);
  }
  return command;
}

DirectX::XMVECTOR XM_CALLCONV SoldierAi::Heading(const Arena& _arena, const Soldier& _self, const Soldier& _target,
                                                 Random& _random) noexcept
{
  // Notice being stopped by cover: a soldier that asked to move last tick and did not is against a box.
  const DirectX::XMVECTOR selfFeet = DirectX::XMLoadFloat3(&_self.motion.feet);
  const DirectX::XMVECTOR targetFeet = DirectX::XMLoadFloat3(&_target.motion.feet);
  const float movedMeters = LengthOf(Level(DirectX::XMVectorSubtract(selfFeet, DirectX::XMLoadFloat3(&m_feetLastTick))));
  m_feetLastTick = _self.motion.feet;
  m_ticksBlocked =
    m_wantedToMove && movedMeters < BLOCKED_METERS_PER_TICK ? static_cast<std::uint8_t>(m_ticksBlocked + 1) : std::uint8_t{0};
  if (m_ticksBlocked >= BLOCKED_TICKS)
  {
    m_ticksBlocked = 0;
    m_ticksSidestepping = SIDESTEP_TICKS;
    m_sidestepSign = _random.Unit() < 0.5f ? -1.0f : 1.0f;
  }

  const DirectX::XMVECTOR toTarget = Level(DirectX::XMVectorSubtract(targetFeet, selfFeet));
  const float apartMeters = LengthOf(toTarget);
  // Standing on the target, any way out is as good as another.
  const DirectX::XMVECTOR toward = apartMeters > 1.0e-3f ? DirectX::XMVectorScale(toTarget, 1.0f / apartMeters) : DirectX::g_XMIdentityR2;

  DirectX::XMVECTOR heading = DirectX::XMVectorZero();
  if (m_mode == SoldierAiMode::FallBack)
  {
    heading = DirectX::XMVectorNegate(toward);
  }
  else if (m_mode == SoldierAiMode::Advance)
  {
    heading = apartMeters > m_tuning.arriveMeters ? toward : DirectX::XMVectorZero();
  }
  else
  {
    // A place on a ring around the target, picked again every so often so that the soldier is not a standing mark.
    if (m_ticksUntilReposition == 0)
    {
      const float bearingRadians = std::atan2(-DirectX::XMVectorGetX(toward), -DirectX::XMVectorGetZ(toward));
      m_ringBearingRadians = bearingRadians + _random.Signed() * m_tuning.repositionArcRadians;
      m_ticksUntilReposition = m_tuning.repositionTicks;
    }
    else
    {
      --m_ticksUntilReposition;
    }
    const float ringMeters = _self.vitals.shieldPoints > 0.0f ? m_tuning.engageMeters : m_tuning.fallBackMeters;
    const DirectX::XMVECTOR place =
      _arena.KeepClear(DirectX::XMVectorAdd(targetFeet, DirectX::XMVectorScale(FacingOf(m_ringBearingRadians), ringMeters)));
    const DirectX::XMVECTOR toPlace = Level(DirectX::XMVectorSubtract(place, selfFeet));
    heading = LengthOf(toPlace) > m_tuning.arriveMeters ? DirectX::XMVector3Normalize(toPlace) : DirectX::XMVectorZero();
  }

  m_wantedToMove = LengthOf(heading) > 0.5f;
  if (m_ticksSidestepping > 0 && m_wantedToMove)
  {
    --m_ticksSidestepping;
    heading = DirectX::XMVectorScale(AcrossOf(heading), m_sidestepSign);
  }
  return heading;
}

void SoldierAi::Aim(const Soldier& _self, WeaponKind _weapon, Random& _random, MoveInput& _outMove) noexcept
{
  // Aim from an old picture of the target, at where it would be by now had it kept going. For a bolt,
  // add the time the bolt is in the air. A target that turns in the meantime is somewhere else.
  const std::size_t ticksAgo = std::min<std::size_t>(m_tuning.reactionTicks, m_sightingCount - 1);
  const Sighting& seen = Recall(ticksAgo);
  const DirectX::XMVECTOR eye = ShotOriginOf(_self);
  const DirectX::XMVECTOR seenVelocity = DirectX::XMLoadFloat3(&seen.velocity);
  const WeaponSpec& spec = SpecOf(_weapon);
  // The command is acted on in the step after this one.
  const float staleSeconds = static_cast<float>(ticksAgo + 1) * TICK_SECONDS;
  DirectX::XMVECTOR mark = DirectX::XMVectorAdd(
    DirectX::XMVectorAdd(DirectX::XMLoadFloat3(&seen.feet), DirectX::XMVectorScale(seenVelocity, staleSeconds)), AIM_FROM_FEET);
  if (spec.boltMetersPerSecond > 0.0f)
  {
    const float flightSeconds = LengthOf(DirectX::XMVectorSubtract(mark, eye)) / spec.boltMetersPerSecond;
    mark = DirectX::XMVectorAdd(mark, DirectX::XMVectorScale(seenVelocity, flightSeconds));
  }

  if (m_ticksUntilAimError == 0)
  {
    // The sum of two draws leans toward the middle: most shots are near the mark and a few are wide.
    m_aimErrorYawRadians = (_random.Signed() + _random.Signed()) * 0.5f * m_tuning.aimErrorRadians;
    m_aimErrorPitchRadians = (_random.Signed() + _random.Signed()) * 0.5f * m_tuning.aimErrorRadians;
    m_ticksUntilAimError = m_tuning.aimErrorHoldTicks;
  }
  else
  {
    --m_ticksUntilAimError;
  }

  const DirectX::XMVECTOR line = DirectX::XMVectorSubtract(mark, eye);
  const float levelMeters = LengthOf(Level(line));
  if (levelMeters > 1.0e-3f)
  {
    _outMove.yawRadians = std::atan2(DirectX::XMVectorGetX(line), DirectX::XMVectorGetZ(line)) + m_aimErrorYawRadians;
  }
  _outMove.pitchRadians = std::atan2(DirectX::XMVectorGetY(line), levelMeters) + m_aimErrorPitchRadians;
}

} // namespace Game
