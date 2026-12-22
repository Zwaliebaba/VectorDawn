#pragma once

#include "Random.h"
#include "Simulation.h"
#include "SoldierAi.h"
#include "Tuning.h"

#include <cstdint>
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

  /// The wave being fought, counted from one, or the one that was last fought while it is quiet. Zero before the first.
  [[nodiscard]] std::uint32_t Wave() const noexcept
  {
    return m_wave;
  }
  /// How many soldiers a wave holds.
  [[nodiscard]] std::uint32_t SoldiersIn(std::uint32_t _wave) const noexcept;
  /// How many of the current wave still stand.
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

private:
  void StepPlayer(Simulation& _simulation);
  void StartWave(Simulation& _simulation);

  WaveTuning m_tuning;
  Random m_random;
  SoldierId m_player;
  std::vector<SoldierId> m_soldiers;
  std::vector<SoldierAi> m_minds; // one for each of `m_soldiers`
  std::uint32_t m_wave = 0;
  std::uint32_t m_standing = 0;
  std::uint32_t m_quietTicks = 0;
  std::uint32_t m_playerDownTicks = 0;
  std::uint32_t m_playerDeaths = 0;
};

} // namespace Game
