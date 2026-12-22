#include "pch.h"

#include "Vitals.h"

#include <algorithm>

namespace Game
{

DamageResult ApplyDamage(Vitals& _vitals, DamageType _type, float _points, bool _toHead) noexcept
{
  DamageResult result;
  if (!IsAlive(_vitals) || _points <= 0.0f)
  {
    return result;
  }
  _vitals.ticksSinceHit = 0;

  const float shieldScale = _type == DamageType::Energy ? FAVORED_LAYER_SCALE : OTHER_LAYER_SCALE;
  const float platingScale =
    (_type == DamageType::Kinetic ? FAVORED_LAYER_SCALE : OTHER_LAYER_SCALE) * (_toHead ? HEAD_PLATING_SCALE : 1.0f);

  float pointsLeft = _points;
  if (_vitals.shieldPoints > 0.0f)
  {
    result.shieldPoints = std::min(_vitals.shieldPoints, pointsLeft * shieldScale);
    _vitals.shieldPoints -= result.shieldPoints;
    pointsLeft -= result.shieldPoints / shieldScale;
    if (_vitals.shieldPoints <= 0.0f)
    {
      _vitals.shieldPoints = 0.0f;
      result.shieldBroke = true;
    }
  }

  if (pointsLeft > 0.0f)
  {
    result.platingPoints = std::min(_vitals.platingPoints, pointsLeft * platingScale);
    _vitals.platingPoints -= result.platingPoints;
    if (_vitals.platingPoints <= 0.0f)
    {
      _vitals.platingPoints = 0.0f;
      result.killed = true;
    }
  }
  return result;
}

bool Overcharge(Vitals& _vitals) noexcept
{
  if (!IsAlive(_vitals) || _vitals.overchargeTicksLeft > 0 || _vitals.shieldPoints >= _vitals.fullShieldPoints)
  {
    return false;
  }
  _vitals.shieldPoints = std::min(_vitals.shieldPoints + _vitals.fullShieldPoints * OVERCHARGE_SHIELD_PART, _vitals.fullShieldPoints);
  _vitals.overchargeTicksLeft = OVERCHARGE_COOLDOWN_TICKS;
  return true;
}

void StepVitals(Vitals& _vitals) noexcept
{
  if (!IsAlive(_vitals))
  {
    return;
  }
  if (_vitals.overchargeTicksLeft > 0)
  {
    --_vitals.overchargeTicksLeft;
  }
  if (_vitals.ticksSinceHit < SHIELD_REFILL_DELAY_TICKS)
  {
    ++_vitals.ticksSinceHit;
    return;
  }
  _vitals.shieldPoints =
    std::min(_vitals.shieldPoints + _vitals.fullShieldPoints / static_cast<float>(SHIELD_REFILL_TICKS), _vitals.fullShieldPoints);
}

} // namespace Game
