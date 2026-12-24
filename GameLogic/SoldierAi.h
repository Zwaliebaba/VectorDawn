#pragma once

#include <DirectXMath.h>

#include "Arena.h"
#include "Box.h"
#include "Random.h"
#include "Simulation.h"
#include "Tuning.h"
#include "WayField.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace Game
{

/// How hard the soldiers are to fight, from 1, the easiest, to 5. The game starts at the default and
/// the player may change it while playing (ADR-014).
inline constexpr std::uint8_t EASIEST_DIFFICULTY = 1;
inline constexpr std::uint8_t HARDEST_DIFFICULTY = 5;
inline constexpr std::uint8_t DEFAULT_DIFFICULTY = 2;

/// The numbers that make an AI soldier easier or harder to fight. The values here are those of the
/// default difficulty; `SoldierTuningFor` has the others. Every one is a starting hypothesis from
/// Design/03-mvp.md, section 7, and is tuned in play.
struct SoldierAiTuning
{
  // How long the soldier has to see its target before its first shot, and how old the picture is that it
  // aims from. It leads its target from that picture, so a change of direction makes it miss for this long.
  std::uint8_t reactionTicks = 24;
  // The widest its aim strays to either side and up or down. 0.1 is two and a half meters at 25 meters,
  // which at that range puts about one shot in five on a soldier standing still.
  float aimErrorRadians = 0.1f;
  // The stray is drawn again this often, so that a burst wanders and is not a spray.
  std::uint8_t aimErrorHoldTicks = 10;
  // The distance it fights from while its shield holds, and the one it falls back to when the shield breaks.
  float engageMeters = 25.0f;
  float fallBackMeters = 30.0f;
  // It gives up falling back after this long and turns to fight where it stands. Zero never runs.
  std::uint16_t fallBackMaxTicks = 0;
  // It picks a new place on its ring around the target this often, at most this far round from where it is.
  std::uint16_t repositionTicks = 4 * TICKS_PER_SECOND;
  float repositionArcRadians = 0.25f;
  // Close enough to a position to stop walking. A soldier that is content further from its place stands
  // still for more of the fight, and a soldier standing still is one a bolt can be put on.
  float arriveMeters = 5.0f;
  // Changing weapons costs half a second without a shot, as it will cost the player.
  std::uint8_t weaponSwitchTicks = 15;
  // It fires in bursts: this long on the trigger, then off it for between half and one and a half times
  // the rest, drawn anew each time so that several soldiers do not fire as one. A rest of zero never lets go.
  std::uint8_t burstTicks = 20;
  std::uint8_t restTicks = 45;
  // The part of the light frame's shield and plating it stands up with. The combat document builds NPC
  // soldiers from the players' frames; the MVP departs from that, because a soldier as tough as the
  // player took too long to fell (ADR-014). It counts from the next garrison after it is changed.
  float strength = 0.6f;

  [[nodiscard]] friend bool operator==(const SoldierAiTuning&, const SoldierAiTuning&) = default;
};

/// The soldier of a difficulty. One outside the range is taken as the nearest inside it.
[[nodiscard]] SoldierAiTuning SoldierTuningFor(std::uint8_t _difficulty) noexcept;

enum class SoldierAiMode : std::uint8_t
{
  Idle,    // no target, or a dead one
  Advance, // cannot see the target: closing in on it
  Engage,  // sees the target: holding a place on its ring and shooting
  FallBack // the shield just broke: running for distance, not shooting
};

/// Somewhere a soldier is sent whatever its target does (ADR-096). It goes there and stays, and shoots at its target from the way.
struct SoldierErrand
{
  DirectX::XMFLOAT3 place{};
  float reachMeters = 1.0f;       // near enough to have arrived
  const WayField* ways = nullptr; // to the place, when somebody keeps them
};

/// What one AI soldier decides. It reads what a player could see, the ground, itself and its target, and
/// answers with the same command a player sends, so its shots go through the same test as the player's.
class SoldierAi
{
public:
  explicit SoldierAi(const SoldierAiTuning& _tuning = {}) noexcept;

  /// Forget everything seen. Called when the soldier reappears.
  void Reset() noexcept;

  /// Fight by other numbers from the next tick on, keeping what it has seen.
  void Retune(const SoldierAiTuning& _tuning) noexcept;

  /// Which way round it goes when cover is between it and its target: to its own right when positive.
  /// Soldiers of one garrison are given different sides, so that cover does not hide from all of them at once.
  void SetFlank(float _sign) noexcept
  {
    m_flankSign = _sign < 0.0f ? -1.0f : 1.0f;
  }
  /// Fight from behind this piece of cover from now on (ADR-043): keep it between itself and the
  /// target, step out past its side only as far as it takes to see the target, and step back behind
  /// it between bursts and when its shield breaks. It neither closes in nor falls back. It gives the
  /// cover up by itself when it has stood at the side for a while and a target that is near stays unseen.
  void HoldCover(const Box& _cover) noexcept
  {
    m_cover = _cover;
    m_ticksUnseenAtCover = 0;
    m_coverHideTicks = 0;
  }
  void LeaveCover() noexcept
  {
    m_cover.reset();
  }
  [[nodiscard]] bool HoldsCover() const noexcept
  {
    return m_cover.has_value();
  }
  /// Whether it is behind its cover for a rest between bursts.
  [[nodiscard]] bool IsResting() const noexcept
  {
    return m_coverHideTicks > 0;
  }

  /// Whether cover hides the middle of its target and it shoots at what shows over it.
  [[nodiscard]] bool TargetIsBehindCover() const noexcept
  {
    return m_targetBehindCover;
  }

  /// The command for the next step. `_target` is null when there is nobody to fight. `_ways` is the ways
  /// to the target when somebody keeps them: with them a soldier that cannot see its target walks to it
  /// around buildings and steep ground, and without them it goes around cover on a curve (ADR-034).
  /// With an errand it walks to that place and not to its target, neither falls back nor holds cover.
  [[nodiscard]] SoldierCommand Think(const Arena& _arena, const Soldier& _self, const Soldier* _target, Random& _random,
                                     const WayField* _ways = nullptr, const SoldierErrand* _errand = nullptr) noexcept;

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
  [[nodiscard]] DirectX::XMVECTOR XM_CALLCONV Heading(const Arena& _arena, const Soldier& _self, const Soldier& _target, Random& _random,
                                                      const WayField* _ways, const SoldierErrand* _errand) noexcept;
  // Which way to walk to fight from behind a piece of cover.
  [[nodiscard]] DirectX::XMVECTOR XM_CALLCONV CoverHeading(const Arena& _arena, const Soldier& _self, const Soldier& _target,
                                                           const Box& _cover) const noexcept;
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
  float m_flankSign = 1.0f;
  float m_aimHeightMeters = 1.0f; // the part of the target it last had a line to, from the target's feet
  bool m_targetBehindCover = false;
  bool m_wantedToMove = false;
  bool m_fellBack = false;                // once for each time the shield breaks
  std::optional<Box> m_cover;             // what it fights from behind, when it holds a post
  std::uint16_t m_ticksUnseenAtCover = 0; // at the side of its cover with a near target out of sight
  std::uint8_t m_coverHideTicks = 0;      // the rest between bursts, spent behind the cover
};

} // namespace Game
