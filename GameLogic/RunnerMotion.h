#pragma once

#include "Arena.h"
#include "Motion.h"

namespace Game
{

// How a runner moves (Design/04-first-outing.md, section 3). Every number is a starting hypothesis, to be judged in play.

// Full speed in about a fifth of a second: it turns as fast as it starts.
inline constexpr float RUNNER_ACCELERATION_METERS_PER_SECOND_SQUARED = 40.0f;
// What pulls a leaping runner down. Twice the world's, so that a leap onto cover is a snap and not a float.
inline constexpr float RUNNER_LEAP_GRAVITY_METERS_PER_SECOND_SQUARED = 20.0f;
// How far above the top of a piece of cover a leap is meant to pass.
inline constexpr float RUNNER_LEAP_CLEARANCE_METERS = 0.25f;
// How far ahead a runner looks for cover in its way. A leap onto the highest box starts about five meters out.
inline constexpr float RUNNER_LOOK_AHEAD_METERS = 8.0f;
// The hardest a runner pushes off. A leap that would need more starts too close, and ends against the box.
inline constexpr float RUNNER_MOST_LEAP_METERS_PER_SECOND = 14.0f;
// A runner on the ground stays on it when it falls away by less than this in a tick, and falls when it is more.
inline constexpr float RUNNER_DROP_METERS = 0.6f;

// The highest a runner gets onto: what its hardest leap rises, less the clearance it leaps with. Cover
// that stands higher than this over its feet is a wall to it, as it is to a soldier (ADR-043).
inline constexpr float RUNNER_HIGHEST_CLIMB_METERS =
  RUNNER_MOST_LEAP_METERS_PER_SECOND * RUNNER_MOST_LEAP_METERS_PER_SECOND / (2.0f * RUNNER_LEAP_GRAVITY_METERS_PER_SECOND_SQUARED) -
  RUNNER_LEAP_CLEARANCE_METERS;

/// What a runner at a point has under it: the ground, or the top of any cover it is over, however high.
/// Cover counts from half a runner's width outside its faces, so that a runner on top of a box is all on it.
[[nodiscard]] float RunnerFloorMeters(const Arena& _arena, float _xMeters, float _zMeters) noexcept;
/// The same for a runner with its feet at a height: cover whose top is further over them than a runner
/// climbs is not under it but in its way, and does not count.
[[nodiscard]] float RunnerFloorMeters(const Arena& _arena, float _xMeters, float _zMeters, float _feetMeters) noexcept;

/// Advance one runner by one tick. A runner goes where its input faces, over the ground at any slope, and
/// over cover: it leaps onto what is in its way, runs across the top and drops off the far side. In the air
/// it cannot turn. Nothing lower than `RUNNER_HIGHEST_CLIMB_METERS` stops it, so cover and ridges are safe
/// from soldiers and not from runners. What is higher, a tower, it is kept out of and goes around.
///
/// The rule is the server's alone (ADR-031). No client predicts a runner, so prediction knows nothing of it.
void StepRunnerMotion(MotionState& _state, const MoveInput& _input, const Arena& _arena) noexcept;

} // namespace Game
