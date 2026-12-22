#include "pch.h"

#include "Tuning.h"
#include "Vitals.h"
#include "Weapon.h"

#include <cstdint>
#include <initializer_list>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameCommonTests
{

TEST_CLASS(VitalsTests)
{
public:
  TEST_METHOD(BoltsBreakShieldsAndSlugsBreakPlating)
  {
    Game::Vitals vitals;
    Assert::AreEqual(12.5f, Game::ApplyDamage(vitals, Game::DamageType::Energy, 10.0f, false).shieldPoints, 1.0e-4f);
    Assert::AreEqual(7.5f, Game::ApplyDamage(vitals, Game::DamageType::Kinetic, 10.0f, false).shieldPoints, 1.0e-4f);
    vitals.shieldPoints = 0.0f;
    Assert::AreEqual(7.5f, Game::ApplyDamage(vitals, Game::DamageType::Energy, 10.0f, false).platingPoints, 1.0e-4f);
    Assert::AreEqual(12.5f, Game::ApplyDamage(vitals, Game::DamageType::Kinetic, 10.0f, false).platingPoints, 1.0e-4f);
  }

  TEST_METHOD(TheHeadCountsOnPlatingOnly)
  {
    Game::Vitals vitals;
    Assert::AreEqual(7.5f, Game::ApplyDamage(vitals, Game::DamageType::Kinetic, 10.0f, true).shieldPoints, 1.0e-4f);
    vitals.shieldPoints = 0.0f;
    Assert::AreEqual(18.75f, Game::ApplyDamage(vitals, Game::DamageType::Kinetic, 10.0f, true).platingPoints, 1.0e-4f);
  }

  TEST_METHOD(WhatTheShieldDoesNotAbsorbCarriesThrough)
  {
    Game::Vitals vitals;
    vitals.shieldPoints = 5.0f;
    // A bolt of 10 spends 4 of its points on the last 5 of shield, and the other 6 reach the plating at 75%.
    const Game::DamageResult result = Game::ApplyDamage(vitals, Game::DamageType::Energy, 10.0f, false);
    Assert::IsTrue(result.shieldBroke);
    Assert::IsFalse(result.killed);
    Assert::AreEqual(5.0f, result.shieldPoints, 1.0e-4f);
    Assert::AreEqual(4.5f, result.platingPoints, 1.0e-4f);
    Assert::AreEqual(Game::LIGHT_PLATING_POINTS - 4.5f, vitals.platingPoints, 1.0e-4f);
  }

  TEST_METHOD(TheShieldRefillsAfterSixSecondsOverFourAndThePlatingDoesNot)
  {
    Game::Vitals vitals;
    vitals.shieldPoints = 0.0f;
    (void)Game::ApplyDamage(vitals, Game::DamageType::Kinetic, 8.0f, false);
    const float plating = vitals.platingPoints;
    for (std::uint32_t tick = 0; tick < Game::SHIELD_REFILL_DELAY_TICKS; ++tick)
    {
      Game::StepVitals(vitals);
    }
    Assert::AreEqual(0.0f, vitals.shieldPoints, 1.0e-4f);
    for (std::uint32_t tick = 0; tick < Game::SHIELD_REFILL_TICKS / 2; ++tick)
    {
      Game::StepVitals(vitals);
    }
    Assert::AreEqual(Game::LIGHT_SHIELD_POINTS * 0.5f, vitals.shieldPoints, 1.0e-2f);
    for (std::uint32_t tick = 0; tick < Game::SHIELD_REFILL_TICKS; ++tick)
    {
      Game::StepVitals(vitals);
    }
    Assert::AreEqual(Game::LIGHT_SHIELD_POINTS, vitals.shieldPoints, 1.0e-4f);
    Assert::AreEqual(plating, vitals.platingPoints, 1.0e-4f);
  }

  TEST_METHOD(AnInstantHitLosesDamagePastItsRange)
  {
    Assert::AreEqual(6.0f, Game::DamageAt(Game::AUTORIFLE, 40.0f), 1.0e-4f);
    Assert::AreEqual(4.2f, Game::DamageAt(Game::AUTORIFLE, 80.0f), 1.0e-4f);
    Assert::AreEqual(2.4f, Game::DamageAt(Game::AUTORIFLE, 500.0f), 1.0e-4f);
    Assert::AreEqual(10.0f, Game::DamageAt(Game::PULSE_RIFLE, 59.0f), 1.0e-4f);
  }

  TEST_METHOD(BothWeaponsDealSixtyPointsASecond)
  {
    for (const Game::WeaponSpec& spec : {Game::PULSE_RIFLE, Game::AUTORIFLE})
    {
      const float perSecond = spec.damagePoints * static_cast<float>(Game::TICKS_PER_SECOND) / static_cast<float>(spec.ticksBetweenShots);
      Assert::AreEqual(60.0f, perSecond, 1.0e-3f);
    }
  }

  TEST_METHOD(AWeakerCharacterRefillsToItsOwnShieldAndNoFurther)
  {
    Game::Vitals vitals = Game::VitalsOf(0.5f);
    Assert::AreEqual(Game::LIGHT_SHIELD_POINTS * 0.5f, vitals.shieldPoints, 1.0e-4f);
    Assert::AreEqual(Game::LIGHT_PLATING_POINTS * 0.5f, vitals.platingPoints, 1.0e-4f);
    (void)Game::ApplyDamage(vitals, Game::DamageType::Energy, 20.0f, false);
    for (std::uint32_t tick = 0; tick < Game::SHIELD_REFILL_DELAY_TICKS + Game::SHIELD_REFILL_TICKS + 30; ++tick)
    {
      Game::StepVitals(vitals);
    }
    Assert::AreEqual(Game::LIGHT_SHIELD_POINTS * 0.5f, vitals.shieldPoints, 1.0e-3f);
    // The frame itself is the strength of one.
    Assert::AreEqual(Game::LIGHT_SHIELD_POINTS, Game::VitalsOf(1.0f).shieldPoints, 0.0f);
  }

  TEST_METHOD(AnOverchargeGivesHalfTheShieldBackAtOnceAndIsReadyAfterTwentySeconds)
  {
    Game::Vitals vitals = Game::VitalsOf(1.0f);
    (void)Game::ApplyDamage(vitals, Game::DamageType::Energy, 80.0f, false);
    const float left = vitals.shieldPoints;
    Assert::IsTrue(Game::Overcharge(vitals));
    Assert::AreEqual(left + Game::LIGHT_SHIELD_POINTS * Game::OVERCHARGE_SHIELD_PART, vitals.shieldPoints, 1.0e-3f);
    Assert::IsTrue(vitals.overchargeTicksLeft == Game::OVERCHARGE_COOLDOWN_TICKS);
    // It is not the refill: the wait after a hit goes on as it was.
    Assert::IsTrue(vitals.ticksSinceHit == 0);

    (void)Game::ApplyDamage(vitals, Game::DamageType::Energy, 30.0f, false);
    const float after = vitals.shieldPoints;
    Assert::IsFalse(Game::Overcharge(vitals));
    Assert::AreEqual(after, vitals.shieldPoints, 0.0f);
    for (int tick = 0; tick < Game::OVERCHARGE_COOLDOWN_TICKS - 1; ++tick)
    {
      Game::StepVitals(vitals);
      (void)Game::ApplyDamage(vitals, Game::DamageType::Energy, 0.01f, false); // kept from refilling by itself
    }
    Assert::IsFalse(Game::Overcharge(vitals));
    Game::StepVitals(vitals);
    Assert::IsTrue(Game::Overcharge(vitals));
  }

  TEST_METHOD(AnOverchargeStopsAtAFullShieldAndIsNotSpentOnOneOrOnTheDead)
  {
    Game::Vitals vitals = Game::VitalsOf(1.0f);
    Assert::IsFalse(Game::Overcharge(vitals));
    Assert::IsTrue(vitals.overchargeTicksLeft == 0);

    (void)Game::ApplyDamage(vitals, Game::DamageType::Energy, 10.0f, false);
    Assert::IsTrue(Game::Overcharge(vitals));
    Assert::AreEqual(Game::LIGHT_SHIELD_POINTS, vitals.shieldPoints, 0.0f);

    Game::Vitals dead = Game::VitalsOf(0.0f);
    Assert::IsFalse(Game::Overcharge(dead));
    Assert::IsTrue(dead.overchargeTicksLeft == 0);
  }
};

} // namespace GameCommonTests
