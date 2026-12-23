#pragma once

#include <cstdint>

namespace Game
{

// Every number here is a starting hypothesis from Design/02-combat-and-arena.md and Design/03-mvp.md,
// and is tuned in play. The simulation rate is the one both documents fix.

inline constexpr std::uint32_t TICKS_PER_SECOND = 30;
inline constexpr float TICK_SECONDS = 1.0f / 30.0f;

// The light frame.
inline constexpr float LIGHT_SHIELD_POINTS = 90.0f;
inline constexpr float LIGHT_PLATING_POINTS = 110.0f;
inline constexpr float LIGHT_RUN_METERS_PER_SECOND = 5.5f;
inline constexpr float LIGHT_SPRINT_METERS_PER_SECOND = 7.5f;
inline constexpr float LIGHT_ENERGY_POINTS = 120.0f;

// The shield starts to refill six seconds after the last hit and is full four seconds later.
inline constexpr std::uint32_t SHIELD_REFILL_DELAY_TICKS = 6 * TICKS_PER_SECOND;
inline constexpr std::uint32_t SHIELD_REFILL_TICKS = 4 * TICKS_PER_SECOND;

// A weapon deals 125% to the layer it is good against and 75% to the other.
inline constexpr float FAVORED_LAYER_SCALE = 1.25f;
inline constexpr float OTHER_LAYER_SCALE = 0.75f;
inline constexpr float HEAD_PLATING_SCALE = 1.5f;

// Movement. Full speed in about a quarter of a second, measured against the sprint speed.
inline constexpr float GROUND_ACCELERATION_METERS_PER_SECOND_SQUARED = 30.0f;
inline constexpr float GRAVITY_METERS_PER_SECOND_SQUARED = 9.81f;
inline constexpr float JUMP_METERS_PER_SECOND = 4.5f;
inline constexpr float STEP_HEIGHT_METERS = 0.3f;
// Water deeper than this is not waded into: the 0.35 m that reaches the ankles, and a little for a bed that is not level.
inline constexpr float DEEPEST_WADE_METERS = 0.4f;
// Ground that rises more than this for each meter along it cannot be walked up: 40 degrees (ADR-034).
inline constexpr float STEEPEST_CLIMB_RISE_PER_METER = 0.839f;
inline constexpr float CHARACTER_RADIUS_METERS = 0.35f;
inline constexpr float CHARACTER_HEIGHT_METERS = 1.84f;

// The dash: about six meters in about a quarter of a second for 40 energy. Eight ticks at 22.5 m/s is six meters.
inline constexpr std::uint8_t DASH_TICKS = 8;
inline constexpr float DASH_METERS_PER_SECOND = 22.5f;
inline constexpr float DASH_ENERGY_POINTS = 40.0f;
inline constexpr float ENERGY_REFILL_POINTS_PER_SECOND = 10.0f;

// The runner, the first of the misprints (Design/04-first-outing.md, section 3): plating and no shield,
// faster than a sprint, and one box as wide as it is long, so that it needs no turning to be hit fairly.
inline constexpr float RUNNER_PLATING_POINTS = 60.0f;
inline constexpr float RUNNER_METERS_PER_SECOND = 8.5f;
inline constexpr float RUNNER_HALF_WIDTH_METERS = 0.6f;
inline constexpr float RUNNER_HEIGHT_METERS = 0.9f;

// How far back the server will look for where a target was when an instant shot was fired at it: 400 milliseconds.
// A shooter whose picture of the fight is older than this is shooting at the nearest moment the server still has.
inline constexpr std::uint32_t MAX_REWIND_TICKS = 12;

} // namespace Game
