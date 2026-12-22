#pragma once

#include "Random.h"
#include "RunnerAi.h"
#include "Simulation.h"
#include "SoldierAi.h"
#include "Tuning.h"
#include "WayField.h"

#include <cstdint>
#include <optional>
#include <vector>

namespace Game
{

/// The shape of the MVP's endless fight. Every number is a starting hypothesis from Design/03-mvp.md,
/// section 7, and the wave at which the fight stops being fair is one of the things the MVP measures.
struct WaveTuning
{
  std::uint32_t firstWaveSoldiers = 1;
  std::uint32_t soldiersAddedPerWave = 1;
  // A wave is this many times as large as it is before it grows: at two, the waves hold 1, 1, 2, 2, 3 and so on.
  std::uint32_t wavesOfEachSize = 2;
  std::uint32_t mostSoldiers = 5;
  // The quiet between the last soldier of a wave falling and the next wave, and before the first one.
  std::uint32_t ticksBetweenWaves = 5 * TICKS_PER_SECOND;
  // A player still standing when a wave has fallen is made whole, plating and all. Plating does not
  // mend by itself, so without this the waves are one long fight that only a death resets.
  bool mendsPlayerBetweenWaves = true;
  // How long the player stays down. The waves do not wait.
  std::uint32_t playerRespawnTicks = 3 * TICKS_PER_SECOND;
  // A soldier that is new to the fight arrives this far from the player.
  float arriveMeters = 45.0f;
  SoldierAiTuning soldier;
  // Runners come with the soldiers (Design/04-first-outing.md, section 8, step 1). Switched off, a wave is
  // soldiers alone, as the MVP had it, so that the two can be played one after the other and compared.
  // A change counts from the next wave.
  bool mixesRunners = true;
  // A wave's pack grows as its soldiers do, one wave out of step with them: with the soldiers at
  // 1, 1, 2, 2, 3 the packs are 1, 2, 2, 3, 3, so that every wave is one body more than the last.
  std::uint32_t firstWaveRunners = 1;
  std::uint32_t runnersAddedPerWave = 1;
  std::uint32_t mostRunners = 5;
  // A pack arrives together, this far from the player, its runners this far apart. Unlike the soldiers
  // it arrives there every wave: a runner that stood up where it fell would be on the player at once.
  float packArrivesMeters = 45.0f;
  float packSpacingMeters = 2.5f;
  RunnerAiTuning runner;
  std::uint64_t seed = 0x5645435444574EULL;
};

/// Runs the fight around the simulation: sends the waves, thinks for every AI soldier, and puts the player
/// back on its feet. It reaches the simulation only through `Spawn`, `Restore` and `Command`, so an AI
/// soldier is to the simulation exactly what the player is.
class WaveDirector
{
public:
  explicit WaveDirector(SoldierId _player, const WaveTuning& _tuning = {});

  /// Decide for one tick. Call it before each `Simulation::Step`.
  void Step(Simulation& _simulation);

  /// Give every soldier, those standing and those to come, other numbers to fight by.
  void SetSoldierTuning(const SoldierAiTuning& _tuning) noexcept;
  /// The same for the runners.
  void SetRunnerTuning(const RunnerAiTuning& _tuning) noexcept;
  /// Send runners with the soldiers, or soldiers alone, from the next wave on.
  void SetMixesRunners(bool _mixesRunners) noexcept
  {
    m_tuning.mixesRunners = _mixesRunners;
  }

  /// The wave being fought, counted from one, or the one that was last fought while it is quiet. Zero before the first.
  [[nodiscard]] std::uint32_t Wave() const noexcept
  {
    return m_wave;
  }
  /// How many soldiers a wave holds.
  [[nodiscard]] std::uint32_t SoldiersIn(std::uint32_t _wave) const noexcept;
  /// How many runners a wave holds, as the waves are set now.
  [[nodiscard]] std::uint32_t RunnersIn(std::uint32_t _wave) const noexcept;
  /// How many of the current wave still stand, soldiers and runners together.
  [[nodiscard]] std::uint32_t Standing() const noexcept
  {
    return m_standing;
  }
  /// How often the player has fallen: with `Wave`, the measure of where the fight stops being fair.
  [[nodiscard]] std::uint32_t PlayerDeaths() const noexcept
  {
    return m_playerDeaths;
  }
  /// The AI soldiers, in the order they first arrived. The first `SoldiersIn(Wave())` are the current wave.
  [[nodiscard]] const std::vector<SoldierId>& Soldiers() const noexcept
  {
    return m_soldiers;
  }
  /// The runners, in the order they first arrived. Those of them that stand are of the current wave.
  [[nodiscard]] const std::vector<SoldierId>& Runners() const noexcept
  {
    return m_runners;
  }

private:
  void StepPlayer(Simulation& _simulation);
  void LeadWays(const Simulation& _simulation);
  void StartWave(Simulation& _simulation);
  void SendPack(Simulation& _simulation);

  WaveTuning m_tuning;
  Random m_random;
  SoldierId m_player;
  std::vector<SoldierId> m_soldiers;
  std::vector<SoldierAi> m_minds; // one for each of `m_soldiers`
  std::vector<SoldierId> m_runners;
  std::vector<RunnerAi> m_runnerMinds; // one for each of `m_runners`
  std::optional<WayField> m_ways;      // the ways on foot to the player, made at the first step
  std::uint32_t m_ticksUntilWays = 0;
  std::uint32_t m_wave = 0;
  std::uint32_t m_standing = 0;
  std::uint32_t m_quietTicks = 0;
  std::uint32_t m_playerDownTicks = 0;
  std::uint32_t m_playerDeaths = 0;
};

} // namespace Game
