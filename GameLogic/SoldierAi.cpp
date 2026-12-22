#include "pch.h"

#include "SoldierAi.h"

#include "Motion.h"
#include "SoldierShape.h"
#include "Vitals.h"
#include "Weapon.h"

#include <algorithm>
#include <cmath>
#include <optional>

using namespace DirectX;

namespace Game
{

namespace
{

// Where it looks for its target and aims, from the target's feet, in the order it prefers them: the middle
// of the body, which a player aims for when the head is not worth the risk, then the shoulders and the
// head, which are what shows over a low wall.
constexpr float AIM_HEIGHT_METERS = 1.0f;
constexpr float SHOULDER_HEIGHT_METERS = 1.4f;
constexpr float HEAD_HEIGHT_METERS = (HEAD_BASE_METERS + CHARACTER_HEIGHT_METERS) * 0.5f;
constexpr float AIM_HEIGHTS_METERS[] = {AIM_HEIGHT_METERS, SHOULDER_HEIGHT_METERS, HEAD_HEIGHT_METERS};

// Going around cover: the heading is turned this far from the line to the target, so that the soldier
// closes in on a curve and comes to see what the cover hid. Nearer than the distance it stops closing and
// circles; a soldier that has a line to the head circles at its fighting distance.
constexpr float FLANK_TURN_RADIANS = 0.9f;
constexpr float FLANK_NEAREST_UNSEEN_METERS = 6.0f;

// A soldier that wants to walk and covers less than a quarter of a running step is against something.
constexpr float BLOCKED_METERS_PER_TICK = LIGHT_RUN_METERS_PER_SECOND * TICK_SECONDS * 0.25f;
constexpr std::uint8_t BLOCKED_TICKS = 6;
constexpr std::uint8_t SIDESTEP_TICKS = 20;

// A vector without its rise or fall.
[[nodiscard]] XMVECTOR XM_CALLCONV Level(FXMVECTOR _a) noexcept
{
  return XMVectorSetY(_a, 0.0f);
}

[[nodiscard]] float XM_CALLCONV LengthOf(FXMVECTOR _a) noexcept
{
  return XMVectorGetX(XMVector3Length(_a));
}

} // namespace

SoldierAiTuning SoldierTuningFor(std::uint8_t _difficulty) noexcept
{
  SoldierAiTuning tuning;
  switch (std::clamp(_difficulty, EASIEST_DIFFICULTY, HARDEST_DIFFICULTY))
  {
  case 1:
    // Slow to shoot, wide of the mark, and nearly a standing target.
    tuning.reactionTicks = 30;
    tuning.aimErrorRadians = 0.14f;
    tuning.repositionTicks = 6 * TICKS_PER_SECOND;
    tuning.repositionArcRadians = 0.15f;
    tuning.burstTicks = 15;
    tuning.restTicks = 60;
    tuning.strength = 0.5f;
    break;
  case 3:
    tuning.reactionTicks = 18;
    tuning.aimErrorRadians = 0.065f;
    tuning.fallBackMeters = 40.0f;
    tuning.fallBackMaxTicks = 3 * TICKS_PER_SECOND;
    tuning.repositionTicks = 3 * TICKS_PER_SECOND;
    tuning.repositionArcRadians = 0.4f;
    tuning.arriveMeters = 2.0f;
    tuning.burstTicks = 30;
    tuning.restTicks = 36;
    tuning.strength = 0.8f;
    break;
  case 4:
    // The soldier of the second play test.
    tuning.reactionTicks = 14;
    tuning.aimErrorRadians = 0.04f;
    tuning.fallBackMeters = 40.0f;
    tuning.fallBackMaxTicks = 5 * TICKS_PER_SECOND;
    tuning.repositionTicks = 2 * TICKS_PER_SECOND;
    tuning.repositionArcRadians = 0.6f;
    tuning.arriveMeters = 1.0f;
    tuning.burstTicks = 30;
    tuning.restTicks = 30;
    tuning.strength = 1.0f;
    break;
  case 5:
    // The soldier of the first play test: it never lets go of the trigger.
    tuning.reactionTicks = 9;
    tuning.aimErrorRadians = 0.02f;
    tuning.fallBackMeters = 40.0f;
    tuning.fallBackMaxTicks = 5 * TICKS_PER_SECOND;
    tuning.repositionTicks = 2 * TICKS_PER_SECOND;
    tuning.repositionArcRadians = 0.6f;
    tuning.arriveMeters = 1.0f;
    tuning.burstTicks = 30;
    tuning.restTicks = 0;
    tuning.strength = 1.0f;
    break;
  default:
    break; // the default difficulty is the tuning's own values
  }
  return tuning;
}

SoldierAi::SoldierAi(const SoldierAiTuning& _tuning) noexcept
{
  Retune(_tuning);
}

void SoldierAi::Retune(const SoldierAiTuning& _tuning) noexcept
{
  m_tuning = _tuning;
  m_tuning.reactionTicks = static_cast<std::uint8_t>(std::min<std::size_t>(m_tuning.reactionTicks, MAX_REACTION_TICKS));
}

void SoldierAi::Reset() noexcept
{
  const SoldierAiTuning tuning = m_tuning;
  const float flankSign = m_flankSign;
  *this = SoldierAi(tuning);
  m_flankSign = flankSign;
}

bool SoldierAi::HoldsTrigger(Random& _random) noexcept
{
  if (m_tuning.restTicks == 0 || m_tuning.burstTicks == 0)
  {
    return true;
  }
  if (m_restTicksLeft > 0)
  {
    --m_restTicksLeft;
    return false;
  }
  if (m_burstTicksLeft == 0)
  {
    m_burstTicksLeft = m_tuning.burstTicks;
  }
  if (--m_burstTicksLeft == 0)
  {
    m_restTicksLeft = static_cast<std::uint8_t>(std::lround(static_cast<float>(m_tuning.restTicks) * (0.5f + _random.Unit())));
  }
  return true;
}

void SoldierAi::Remember(const Soldier& _target) noexcept
{
  // The speed is what the eye sees, the ground covered since the last look, and not what the target's legs
  // ask for: a target running into a wall is standing still.
  const XMVECTOR feet = XMLoadFloat3(&_target.motion.feet);
  const XMVECTOR before = m_sightingCount > 0 ? XMLoadFloat3(&m_sightings[m_newestSighting].feet) : feet;
  m_newestSighting = (m_newestSighting + 1) % m_sightings.size();
  Sighting& sighting = m_sightings[m_newestSighting];
  sighting.feet = _target.motion.feet;
  XMStoreFloat3(&sighting.velocity, XMVectorScale(Level(XMVectorSubtract(feet, before)), static_cast<float>(TICKS_PER_SECOND)));
  m_sightingCount = std::min(m_sightingCount + 1, m_sightings.size());
}

const SoldierAi::Sighting& SoldierAi::Recall(std::size_t _ticksAgo) const noexcept
{
  return m_sightings[(m_newestSighting + m_sightings.size() - _ticksAgo) % m_sightings.size()];
}

SoldierCommand SoldierAi::Think(const Arena& _arena, const Soldier& _self, const Soldier* _target, Random& _random,
                                const WayField* _ways) noexcept
{
  SoldierCommand command{.move = {.yawRadians = _self.command.move.yawRadians}, .weapon = m_weapon};
  if (_target == nullptr || !IsAlive(_target->vitals) || !IsAlive(_self.vitals))
  {
    // Nobody to fight: stand, and start from nothing when somebody turns up.
    Reset();
    return command;
  }
  Remember(*_target);

  const XMVECTOR selfFeet = XMLoadFloat3(&_self.motion.feet);
  const XMVECTOR targetFeet = XMLoadFloat3(&_target->motion.feet);
  const XMVECTOR eye = ShotOriginOf(_self);
  // It sees its target when it has a line to any part of it, and aims at the first part it has a line to.
  // A target behind a low wall shows its head and shoulders, and those are small.
  bool sees = false;
  float sightMeters = LengthOf(XMVectorSubtract(XMVectorAdd(targetFeet, XMVectorSet(0.0f, m_aimHeightMeters, 0.0f, 0.0f)), eye));
  for (const float heightMeters : AIM_HEIGHTS_METERS)
  {
    const XMVECTOR toPart = XMVectorSubtract(XMVectorAdd(targetFeet, XMVectorSet(0.0f, heightMeters, 0.0f, 0.0f)), eye);
    const float partMeters = LengthOf(toPart);
    if (partMeters < 1.0e-3f || !_arena.RayMeters(eye, XMVectorScale(toPart, 1.0f / partMeters), partMeters).has_value())
    {
      sees = true;
      sightMeters = partMeters;
      m_aimHeightMeters = heightMeters;
      break;
    }
  }
  m_targetBehindCover = sees && m_aimHeightMeters > AIM_HEIGHT_METERS;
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
    const float apartMeters = LengthOf(Level(XMVectorSubtract(targetFeet, selfFeet)));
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
  const XMVECTOR heading = Heading(_arena, _self, *_target, _random, _ways);
  const XMVECTOR facing = FacingOf(command.move.yawRadians);
  command.move.forward = XMVectorGetX(XMVector3Dot(heading, facing));
  command.move.right = XMVectorGetX(XMVector3Dot(heading, AcrossOf(facing)));

  if (m_mode != SoldierAiMode::Engage)
  {
    command.move.buttons = static_cast<std::uint8_t>(command.move.buttons | Button::SPRINT);
  }
  if (fallingBack && m_ticksFallingBack == 1)
  {
    command.move.buttons = static_cast<std::uint8_t>(command.move.buttons | Button::DASH);
  }
  const bool ready = m_ticksSeen >= m_tuning.reactionTicks && m_ticksUntilSwitched == 0;
  if (m_mode == SoldierAiMode::Engage && ready && sightMeters <= SpecOf(m_weapon).reachMeters && HoldsTrigger(_random))
  {
    command.move.buttons = static_cast<std::uint8_t>(command.move.buttons | Button::FIRE);
  }
  return command;
}

XMVECTOR XM_CALLCONV SoldierAi::Heading(const Arena& _arena, const Soldier& _self, const Soldier& _target, Random& _random,
                                        const WayField* _ways) noexcept
{
  // Notice being stopped by cover: a soldier that asked to move last tick and did not is against a box.
  const XMVECTOR selfFeet = XMLoadFloat3(&_self.motion.feet);
  const XMVECTOR targetFeet = XMLoadFloat3(&_target.motion.feet);
  const float movedMeters = LengthOf(Level(XMVectorSubtract(selfFeet, XMLoadFloat3(&m_feetLastTick))));
  m_feetLastTick = _self.motion.feet;
  m_ticksBlocked =
    m_wantedToMove && movedMeters < BLOCKED_METERS_PER_TICK ? static_cast<std::uint8_t>(m_ticksBlocked + 1) : std::uint8_t{0};
  if (m_ticksBlocked >= BLOCKED_TICKS)
  {
    m_ticksBlocked = 0;
    m_ticksSidestepping = SIDESTEP_TICKS;
    // Around cover it keeps to its own side; in the open either way is as good.
    m_sidestepSign = m_mode == SoldierAiMode::Advance || m_targetBehindCover ? m_flankSign : (_random.Unit() < 0.5f ? -1.0f : 1.0f);
  }

  const XMVECTOR toTarget = Level(XMVectorSubtract(targetFeet, selfFeet));
  const float apartMeters = LengthOf(toTarget);
  // Standing on the target, any way out is as good as another.
  const XMVECTOR toward = apartMeters > 1.0e-3f ? XMVectorScale(toTarget, 1.0f / apartMeters) : g_XMIdentityR2;

  // The way on foot to a target it cannot see, when one is known.
  const XMVECTOR way = m_mode == SoldierAiMode::Advance && _ways != nullptr ? _ways->Toward(selfFeet) : XMVectorZero();

  XMVECTOR heading = XMVectorZero();
  if (m_mode == SoldierAiMode::FallBack)
  {
    heading = XMVectorNegate(toward);
  }
  else if (LengthOf(way) > 1.0e-3f)
  {
    heading = way;
  }
  else if (m_mode == SoldierAiMode::Advance || m_targetBehindCover)
  {
    // Cover hides the target, or all of it but what shows over the top: go around the cover on its own
    // side and not into it. While it has a line to the head it shoots on the way and keeps more distance.
    const float nearestMeters = m_mode == SoldierAiMode::Advance ? FLANK_NEAREST_UNSEEN_METERS : m_tuning.engageMeters;
    const float turnRadians = apartMeters > nearestMeters ? FLANK_TURN_RADIANS : XM_PIDIV2;
    heading =
      XMVectorAdd(XMVectorScale(toward, std::cos(turnRadians)), XMVectorScale(AcrossOf(toward), std::sin(turnRadians) * m_flankSign));
  }
  else
  {
    // A place on a ring around the target, picked again every so often so that the soldier is not a standing mark.
    if (m_ticksUntilReposition == 0)
    {
      const float bearingRadians = std::atan2(-XMVectorGetX(toward), -XMVectorGetZ(toward));
      m_ringBearingRadians = bearingRadians + _random.Signed() * m_tuning.repositionArcRadians;
      m_ticksUntilReposition = m_tuning.repositionTicks;
    }
    else
    {
      --m_ticksUntilReposition;
    }
    const float ringMeters = _self.vitals.shieldPoints > 0.0f ? m_tuning.engageMeters : m_tuning.fallBackMeters;
    const XMVECTOR place = _arena.KeepClear(XMVectorAdd(targetFeet, XMVectorScale(FacingOf(m_ringBearingRadians), ringMeters)));
    const XMVECTOR toPlace = Level(XMVectorSubtract(place, selfFeet));
    heading = LengthOf(toPlace) > m_tuning.arriveMeters ? XMVector3Normalize(toPlace) : XMVectorZero();
  }

  m_wantedToMove = LengthOf(heading) > 0.5f;
  if (m_ticksSidestepping > 0 && m_wantedToMove)
  {
    --m_ticksSidestepping;
    heading = XMVectorScale(AcrossOf(heading), m_sidestepSign);
  }
  return heading;
}

void SoldierAi::Aim(const Soldier& _self, WeaponKind _weapon, Random& _random, MoveInput& _outMove) noexcept
{
  // Aim from an old picture of the target, at where it would be by now had it kept going. For a bolt,
  // add the time the bolt is in the air. A target that turns in the meantime is somewhere else.
  const std::size_t ticksAgo = std::min<std::size_t>(m_tuning.reactionTicks, m_sightingCount - 1);
  const Sighting& seen = Recall(ticksAgo);
  const XMVECTOR eye = ShotOriginOf(_self);
  const XMVECTOR seenVelocity = XMLoadFloat3(&seen.velocity);
  const WeaponSpec& spec = SpecOf(_weapon);
  // The command is acted on in the step after this one.
  const float staleSeconds = static_cast<float>(ticksAgo + 1) * TICK_SECONDS;
  XMVECTOR mark = XMVectorAdd(XMVectorAdd(XMLoadFloat3(&seen.feet), XMVectorScale(seenVelocity, staleSeconds)),
                              XMVectorSet(0.0f, m_aimHeightMeters, 0.0f, 0.0f));
  if (spec.boltMetersPerSecond > 0.0f)
  {
    const float flightSeconds = LengthOf(XMVectorSubtract(mark, eye)) / spec.boltMetersPerSecond;
    mark = XMVectorAdd(mark, XMVectorScale(seenVelocity, flightSeconds));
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

  const XMVECTOR line = XMVectorSubtract(mark, eye);
  const float levelMeters = LengthOf(Level(line));
  if (levelMeters > 1.0e-3f)
  {
    _outMove.yawRadians = std::atan2(XMVectorGetX(line), XMVectorGetZ(line)) + m_aimErrorYawRadians;
  }
  _outMove.pitchRadians = std::atan2(XMVectorGetY(line), levelMeters) + m_aimErrorPitchRadians;
}

} // namespace Game
