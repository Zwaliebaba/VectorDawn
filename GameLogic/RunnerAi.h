#pragma once

#include "Random.h"
#include "Simulation.h"
#include "SoldierAi.h"
#include "Tuning.h"

#include <cstdint>

namespace Game
{

/// The numbers that make a runner easier or harder to fight. The values here are those of the default
/// difficulty; `RunnerTuningFor` has the others. Every one is a starting hypothesis, and the fourth
/// difficulty is the runner of Design/04-first-outing.md, section 3.
struct RunnerAiTuning
{
  // How fast it comes, at most `RUNNER_METERS_PER_SECOND`. Faster than a sprint at every difficulty, or
  // it is no runner: running away must not work.
  float runMetersPerSecond = 8.0f;
  // How long a blow is seen coming. The runner keeps coming while it winds up, so walking off does not
  // save the player and a dash does.
  std::uint8_t windUpTicks = 15;
  // How long after a blow before it winds up the next. With the wind-up, never less than the weapon allows.
  std::uint8_t restTicks = 36;
  // It starts a blow when its target is this near, a little more than the blow reaches, and stops closing at the second.
  float strikeFromMeters = 2.2f;
  float standMeters = 1.2f;
  // A pack does not come in a line. Each runner keeps to one side of the straight way, by up to this much,
  // and comes straight for the last stretch.
  float spreadMeters = 8.0f;
  float straightMeters = 6.0f;
  // The part of a runner's plating it stands up with.
  float strength = 0.75f;

  [[nodiscard]] friend bool operator==(const RunnerAiTuning&, const RunnerAiTuning&) = default;
};

/// The runner of a difficulty, on the scale the soldiers use. One outside the range is taken as the nearest inside it.
[[nodiscard]] RunnerAiTuning RunnerTuningFor(std::uint8_t _difficulty) noexcept;

/// What one runner decides: close in on its target from its own side, wind up, strike, and again. Like
/// `SoldierAi` it answers with a command and has no other way to act, so its blow goes through the same
/// test as every shot (ADR-031).
class RunnerAi
{
public:
  explicit RunnerAi(const RunnerAiTuning& _tuning = {}) noexcept;

  /// Start from nothing. Called when the runner reappears.
  void Reset() noexcept;

  /// Fight by other numbers from the next tick on.
  void Retune(const RunnerAiTuning& _tuning) noexcept;

  /// The command for the next step. `_target` is null when there is nobody to go for.
  [[nodiscard]] SoldierCommand Think(const Soldier& _self, const Soldier* _target, Random& _random) noexcept;

  [[nodiscard]] bool IsWindingUp() const noexcept
  {
    return m_windUpTicksLeft > 0;
  }

private:
  RunnerAiTuning m_tuning;
  float m_side = 0.0f; // from -1 to 1: which side of the straight way it keeps to, and how far
  bool m_hasSide = false;
  std::uint8_t m_windUpTicksLeft = 0;
  std::uint8_t m_restTicksLeft = 0;
};

} // namespace Game
