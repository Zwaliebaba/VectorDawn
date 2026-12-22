#pragma once

#include <DirectXMath.h>

#include "Arena.h"
#include "Random.h"
#include "Simulation.h"
#include "Tuning.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace Game
{

/// The numbers that make an AI soldier easier or harder to fight. Every one is a starting hypothesis
/// from Design/03-mvp.md, section 7, and is tuned in play.
struct SoldierAiTuning
{
  // How long the soldier has to see its target before its first shot, and how old the picture is that it
  // aims from. It leads its target from that picture, so a change of direction makes it miss for this long.
  std::uint8_t reactionTicks = 14;
  // The widest its aim strays to either side and up or down. 0.04 is a meter at 25 meters, which at that
  // range puts a little over half of its shots on a soldier standing still.
  float aimErrorRadians = 0.04f;
  // The stray is drawn again this often, so that a burst wanders and is not a spray.
  std::uint8_t aimErrorHoldTicks = 10;
  // The distance it fights from while its shield holds, and the one it falls back to when the shield breaks.
  float engageMeters = 25.0f;
  float fallBackMeters = 40.0f;
  // It gives up falling back after this long and turns to fight where it stands.
  std::uint16_t fallBackMaxTicks = 5 * TICKS_PER_SECOND;
  // It picks a new place on its ring around the target this often, at most this far round from where it is.
  std::uint16_t repositionTicks = 2 * TICKS_PER_SECOND;
  float repositionArcRadians = 0.6f;
  // Close enough to a position to stop walking.
  float arriveMeters = 1.0f;
  // Changing weapons costs half a second without a shot, as it will cost the player.
  std::uint8_t weaponSwitchTicks = 15;
  // It fires in bursts: this long on the trigger, then off it for between half and one and a half times
  // the rest, drawn anew each time so that several soldiers do not fire as one. A rest of zero never lets go.
  std::uint8_t burstTicks = 30;
  std::uint8_t restTicks = 30;
};

enum class SoldierAiMode : std::uint8_t
{
  Idle,    // no target, or a dead one
  Advance, // cannot see the target: closing in on it
  Engage,  // sees the target: holding a place on its ring and shooting
  FallBack // the shield just broke: running for distance, not shooting
};

/// What one AI soldier decides. It reads what a player could see, the ground, itself and its target, and
/// answers with the same command a player sends, so its shots go through the same test as the player's.
class SoldierAi
{
public:
  explicit SoldierAi(const SoldierAiTuning& _tuning = {}) noexcept;

  /// Forget everything seen. Called when the soldier reappears.
  void Reset() noexcept;

  /// The command for the next step. `_target` is null when there is nobody to fight.
  [[nodiscard]] SoldierCommand Think(const Arena& _arena, const Soldier& _self, const Soldier* _target, Random& _random) noexcept;

  [[nodiscard]] SoldierAiMode Mode() const noexcept
  {
    return m_mode;
  }

  /// The longest reaction delay the picture of the target can hold.
  static constexpr std::size_t MAX_REACTION_TICKS = 31;

private:
  struct Sighting
  {
    DirectX::XMFLOAT3 feet{};
    DirectX::XMFLOAT3 velocity{};
  };

  void Remember(const Soldier& _target) noexcept;
  // Whether the finger is on the trigger this tick. Called only on ticks the soldier would fire.
  [[nodiscard]] bool HoldsTrigger(Random& _random) noexcept;
  [[nodiscard]] const Sighting& Recall(std::size_t _ticksAgo) const noexcept;
  [[nodiscard]] DirectX::XMVECTOR XM_CALLCONV Heading(const Arena& _arena, const Soldier& _self, const Soldier& _target,
                                                      Random& _random) noexcept;
  void Aim(const Soldier& _self, WeaponKind _weapon, Random& _random, MoveInput& _outMove) noexcept;

  SoldierAiTuning m_tuning;
  std::array<Sighting, MAX_REACTION_TICKS + 1> m_sightings{};
  std::size_t m_sightingCount = 0;
  std::size_t m_newestSighting = 0;
  SoldierAiMode m_mode = SoldierAiMode::Idle;
  WeaponKind m_weapon = WeaponKind::PulseRifle;
  DirectX::XMFLOAT3 m_feetLastTick{};
  float m_ringBearingRadians = 0.0f;
  float m_aimErrorYawRadians = 0.0f;
  float m_aimErrorPitchRadians = 0.0f;
  std::uint16_t m_ticksSeen = 0;
  std::uint16_t m_ticksFallingBack = 0;
  std::uint16_t m_ticksUntilReposition = 0;
  std::uint8_t m_ticksUntilAimError = 0;
  std::uint8_t m_ticksUntilSwitched = 0;
  std::uint8_t m_ticksBlocked = 0;
  std::uint8_t m_ticksSidestepping = 0;
  std::uint8_t m_burstTicksLeft = 0;
  std::uint8_t m_restTicksLeft = 0;
  float m_sidestepSign = 1.0f;
  bool m_wantedToMove = false;
  bool m_fellBack = false; // once for each time the shield breaks
};

} // namespace Game
