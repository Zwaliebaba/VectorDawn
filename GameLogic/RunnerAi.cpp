#include "pch.h"

#include "RunnerAi.h"

#include <DirectXMath.h>

#include "BodyKind.h"
#include "Motion.h"
#include "Vitals.h"
#include "Weapon.h"

#include <algorithm>
#include <cmath>

using namespace DirectX;

namespace Game
{

namespace
{

// A target this far above or below is out of a blow's reach however near it is on the map.
constexpr float STRIKE_RISE_METERS = 1.5f;
// How fast the side a runner keeps to opens out with the distance still to go.
constexpr float SPREAD_PER_METER = 0.5f;
// How fast it still comes for each meter it has left to go: full speed until the last meter and a half.
constexpr float BRAKING_PER_SECOND = 6.0f;

[[nodiscard]] XMVECTOR XM_CALLCONV Level(FXMVECTOR _a) noexcept
{
  return XMVectorSetY(_a, 0.0f);
}

[[nodiscard]] float XM_CALLCONV LengthOf(FXMVECTOR _a) noexcept
{
  return XMVectorGetX(XMVector3Length(_a));
}

} // namespace

RunnerAiTuning RunnerTuningFor(std::uint8_t _difficulty) noexcept
{
  RunnerAiTuning tuning;
  switch (std::clamp(_difficulty, EASIEST_DIFFICULTY, HARDEST_DIFFICULTY))
  {
  case 1:
    tuning.runMetersPerSecond = 7.7f;
    tuning.windUpTicks = 18;
    tuning.restTicks = 45;
    tuning.strength = 0.6f;
    break;
  case 3:
    tuning.runMetersPerSecond = RUNNER_METERS_PER_SECOND;
    tuning.windUpTicks = 12;
    tuning.restTicks = 24;
    tuning.strength = 0.9f;
    break;
  case 4:
    // The runner of the design: a blow a second, after a wind-up of 0.4 seconds.
    tuning.runMetersPerSecond = RUNNER_METERS_PER_SECOND;
    tuning.windUpTicks = 12;
    tuning.restTicks = 18;
    tuning.strength = 1.0f;
    break;
  case 5:
    tuning.runMetersPerSecond = RUNNER_METERS_PER_SECOND;
    tuning.windUpTicks = 9;
    tuning.restTicks = 21;
    tuning.strength = 1.0f;
    break;
  default:
    break; // the default difficulty is the tuning's own values
  }
  return tuning;
}

RunnerAi::RunnerAi(const RunnerAiTuning& _tuning) noexcept
{
  Retune(_tuning);
}

void RunnerAi::Retune(const RunnerAiTuning& _tuning) noexcept
{
  m_tuning = _tuning;
  m_tuning.windUpTicks = std::max<std::uint8_t>(m_tuning.windUpTicks, 1);
  m_tuning.runMetersPerSecond = std::clamp(m_tuning.runMetersPerSecond, 0.0f, RUNNER_METERS_PER_SECOND);
}

void RunnerAi::Reset() noexcept
{
  const RunnerAiTuning tuning = m_tuning;
  *this = RunnerAi(tuning);
}

SoldierCommand RunnerAi::Think(const Soldier& _self, const Soldier* _target, Random& _random) noexcept
{
  SoldierCommand command{.move = {.yawRadians = _self.command.move.yawRadians}, .weapon = WeaponKind::Strike};
  if (_target == nullptr || !IsAlive(_target->vitals) || !IsAlive(_self.vitals))
  {
    m_windUpTicksLeft = 0;
    return command;
  }
  if (!m_hasSide)
  {
    m_side = _random.Signed();
    m_hasSide = true;
  }

  const XMVECTOR selfFeet = XMLoadFloat3(&_self.motion.feet);
  const XMVECTOR targetFeet = XMLoadFloat3(&_target->motion.feet);
  const XMVECTOR toTarget = Level(XMVectorSubtract(targetFeet, selfFeet));
  const float apartMeters = LengthOf(toTarget);
  // Standing on the target, any way is as good as another.
  const XMVECTOR toward = apartMeters > 1.0e-3f ? XMVectorScale(toTarget, 1.0f / apartMeters) : g_XMIdentityR2;

  // The way in: toward a point beside the target that closes on it as the runner does.
  const float wideMeters = std::clamp((apartMeters - m_tuning.straightMeters) * SPREAD_PER_METER, 0.0f, m_tuning.spreadMeters) * m_side;
  const XMVECTOR toMark = Level(XMVectorSubtract(XMVectorAdd(targetFeet, XMVectorScale(AcrossOf(toward), wideMeters)), selfFeet));
  if (LengthOf(toMark) > 1.0e-3f)
  {
    command.move.yawRadians = std::atan2(XMVectorGetX(toMark), XMVectorGetZ(toMark));
  }
  // It slows over the last stretch, so that it stops at arm's length and not in its target.
  // Not when it is on a roof over its target, where it would stop out of reach for good: there it runs
  // on, off the edge, and comes at its target again from the ground.
  const bool isHighOver = XMVectorGetY(selfFeet) - XMVectorGetY(targetFeet) > STRIKE_RISE_METERS;
  const float wantedMetersPerSecond =
    isHighOver ? m_tuning.runMetersPerSecond
               : std::clamp((apartMeters - m_tuning.standMeters) * BRAKING_PER_SECOND, 0.0f, m_tuning.runMetersPerSecond);
  command.move.forward = wantedMetersPerSecond / RUNNER_METERS_PER_SECOND;

  bool windingUp = m_windUpTicksLeft > 0;
  if (windingUp)
  {
    --m_windUpTicksLeft;
  }
  else
  {
    if (m_restTicksLeft > 0)
    {
      --m_restTicksLeft;
    }
    const float riseMeters = std::abs(XMVectorGetY(targetFeet) - XMVectorGetY(selfFeet));
    if (m_restTicksLeft == 0 && apartMeters <= m_tuning.strikeFromMeters && riseMeters <= STRIKE_RISE_METERS)
    {
      m_windUpTicksLeft = m_tuning.windUpTicks;
      windingUp = true;
    }
  }
  if (windingUp)
  {
    // The blow goes where the target is when it lands, not where it was when the wind-up began. The
    // runner cannot lead it, so a dash in the last moment leaves the blow in the air.
    const Box body = BodyOf(_target->kind, targetFeet);
    const XMVECTOR middle = XMVectorScale(XMVectorAdd(XMLoadFloat3(&body.min), XMLoadFloat3(&body.max)), 0.5f);
    const XMVECTOR line = XMVectorSubtract(middle, ShotOriginOf(_self));
    const float levelMeters = LengthOf(Level(line));
    if (levelMeters > 1.0e-3f)
    {
      command.move.yawRadians = std::atan2(XMVectorGetX(line), XMVectorGetZ(line));
    }
    command.move.pitchRadians = std::atan2(XMVectorGetY(line), levelMeters);

    // Seen from the tick the wind-up starts, and whole on the tick of the blow.
    command.windUp = 1.0f - static_cast<float>(m_windUpTicksLeft) / static_cast<float>(m_tuning.windUpTicks + 1);
    if (m_windUpTicksLeft == 0)
    {
      command.move.buttons = static_cast<std::uint8_t>(command.move.buttons | Button::FIRE);
      // Never sooner than the weapon is ready again, or the next blow would be wound up and not struck.
      const int weaponTicks = static_cast<int>(STRIKE.ticksBetweenShots) - static_cast<int>(m_tuning.windUpTicks);
      m_restTicksLeft = static_cast<std::uint8_t>(std::max<int>(m_tuning.restTicks, weaponTicks));
    }
  }
  return command;
}

} // namespace Game
