#pragma once

#include "CombatEvent.h"
#include "GameClient.h"
#include "OverlayVertex.h"
#include "Tuning.h"
#include "Vitals.h"
#include "Weapon.h"

#include <cstdint>
#include <span>
#include <vector>

namespace Game
{

/// What the mark around the crosshair says of the player's last shot that landed. Later ones outrank earlier ones.
enum class HitMarker : std::uint8_t
{
  None,
  Hit,
  HeadHit,
  ShieldBroke, // the target's shield went with it
  Kill
};

// How long each mark stays, fading as it goes, and how long the player's own shield bar shows that it broke.
inline constexpr std::uint8_t HIT_MARKER_TICKS = 6;
inline constexpr std::uint8_t SHIELD_BROKE_MARKER_TICKS = 9;
inline constexpr std::uint8_t KILL_MARKER_TICKS = 15;
inline constexpr std::uint8_t SHIELD_FLASH_TICKS = 15;

// The HUD's colors, sRGB, as Neuron::PackColor packs them. No two share their red, green and blue, so a
// vertex says which part of the HUD it belongs to. The marks and the flash fade: their alpha is not fixed.
inline constexpr std::uint32_t HUD_OUTLINE_COLOR = Neuron::PackColor(0, 0, 0, 150);
inline constexpr std::uint32_t HUD_CROSSHAIR_COLOR = Neuron::PackColor(255, 255, 255, 235);
// The crosshair when cover stands between the weapon and what the crosshair is on: dim, as a shot there is wasted.
inline constexpr std::uint32_t HUD_CROSSHAIR_BLOCKED_COLOR = Neuron::PackColor(150, 152, 158, 130);
inline constexpr std::uint32_t HUD_BAR_BACK_COLOR = Neuron::PackColor(12, 14, 18, 170);
inline constexpr std::uint32_t HUD_SHIELD_COLOR = Neuron::PackColor(70, 200, 255, 235);
inline constexpr std::uint32_t HUD_PLATING_COLOR = Neuron::PackColor(240, 176, 64, 235);
inline constexpr std::uint32_t HUD_SHIELD_FLASH_COLOR = Neuron::PackColor(255, 60, 48, 255);
inline constexpr std::uint32_t HUD_HIT_COLOR = Neuron::PackColor(250, 250, 250, 255);
inline constexpr std::uint32_t HUD_HEAD_HIT_COLOR = Neuron::PackColor(255, 226, 80, 255);
inline constexpr std::uint32_t HUD_SHIELD_BROKE_COLOR = Neuron::PackColor(110, 220, 255, 255);
inline constexpr std::uint32_t HUD_KILL_COLOR = Neuron::PackColor(255, 70, 56, 255);
inline constexpr std::uint32_t HUD_WAVE_COLOR = Neuron::PackColor(236, 238, 228, 235);
inline constexpr std::uint32_t HUD_SOLDIER_COLOR = Neuron::PackColor(255, 148, 96, 235);
inline constexpr std::uint32_t HUD_DEATH_COLOR = Neuron::PackColor(206, 64, 84, 235);

/// A count as marks, the way a tally is kept: a large mark for every five and a small one for each of the rest.
struct Tally
{
  std::uint32_t fives = 0;
  std::uint32_t ones = 0;
};

/// The most a tally shows. A count past it is drawn as this.
inline constexpr std::uint32_t MAX_TALLY = 49;
/// The most soldiers shown as still standing, one mark each.
inline constexpr std::uint32_t MAX_SOLDIER_MARKS = 24;

[[nodiscard]] constexpr Tally TallyOf(std::uint32_t _count) noexcept
{
  const std::uint32_t shown = _count < MAX_TALLY ? _count : MAX_TALLY;
  return {.fives = shown / 5, .ones = shown % 5};
}

/// A part of the picture, in pixels from its top left corner.
struct HudRect
{
  float left = 0.0f;
  float top = 0.0f;
  float right = 0.0f;
  float bottom = 0.0f;
};

/// Where the HUD's parts are in a picture of one size.
struct HudLayout
{
  float scale = 1.0f; // one at a picture 1080 pixels high; every size in the HUD is multiplied by it
  float centerX = 0.0f;
  float centerY = 0.0f;
  HudRect shieldBar;          // the part a full shield fills
  HudRect platingBar;         // below it, and thicker
  float waveRowY = 0.0f;      // the middle of the row of wave marks, at the top in the middle
  float soldierRowY = 0.0f;   // the middle of the row of soldiers still standing, below it
  float deathRowY = 0.0f;     // the middle of the row of the player's deaths, at the top
  float deathRowRight = 0.0f; // where that row ends, at the right
};

/// Lay the HUD out for a picture. The crosshair is at the middle and the bars are at the bottom, in the middle.
[[nodiscard]] HudLayout LayOutHud(std::uint32_t _widthPixels, std::uint32_t _heightPixels) noexcept;

/// The MVP's HUD (ADR-022): a crosshair, a mark on it when a shot of the player's lands, and the player's
/// shield and plating as two bars, and how the fight stands as rows of marks: the wave, the soldiers of
/// it still standing, and how often the player has fallen. No text. It holds what it shows and makes triangles of it; it draws nothing.
///
/// `Step` is called once for each step of the client, and `Build` once for each frame.
class Hud
{
public:
  /// Take in one step: the player's health as of now, what happened, and the weapon in hand.
  /// `_events` is `GameClient::Events()`, and `_own` is the player's soldier.
  void Step(const Vitals& _ownVitals, std::span<const CombatEvent> _events, SoldierId _own, WeaponKind _weapon) noexcept;

  /// Take in how the fight stands: `GameClient::FightStanding()`, once for each step of the client.
  void SetStanding(const GameClient::Standing& _standing) noexcept
  {
    m_standing = _standing;
  }

  /// Say whether a shot would stop short of what the crosshair is on: `CrosshairAim::shotBlocked`, once for each step of the client.
  void SetAimBlocked(bool _isBlocked) noexcept
  {
    m_isAimBlocked = _isBlocked;
  }
  [[nodiscard]] bool IsAimBlocked() const noexcept
  {
    return m_isAimBlocked;
  }

  /// The HUD as triangles for a picture of this size, `_stepFraction` of the way from the last step to
  /// the next, from 0 to 1. Replaces `_outVertices`.
  void Build(std::uint32_t _widthPixels, std::uint32_t _heightPixels, float _stepFraction,
             std::vector<Neuron::OverlayVertex>& _outVertices) const;

  /// How full each bar is, from 0 to 1.
  [[nodiscard]] float ShieldFraction() const noexcept
  {
    return m_shieldFraction;
  }
  [[nodiscard]] float PlatingFraction() const noexcept
  {
    return m_platingFraction;
  }
  [[nodiscard]] const GameClient::Standing& Standing() const noexcept
  {
    return m_standing;
  }
  /// The mark that is showing.
  [[nodiscard]] HitMarker Marker() const noexcept
  {
    return m_marker;
  }
  /// True for a while after the player's own shield broke.
  [[nodiscard]] bool IsShieldFlashing() const noexcept
  {
    return m_shieldFlashTicksLeft > 0;
  }

private:
  GameClient::Standing m_standing;
  float m_shieldFraction = 1.0f;
  float m_platingFraction = 1.0f;
  WeaponKind m_weapon = WeaponKind::PulseRifle;
  HitMarker m_marker = HitMarker::None;
  std::uint8_t m_markerTicksLeft = 0;
  std::uint8_t m_shieldFlashTicksLeft = 0;
  bool m_isAimBlocked = false;
};

} // namespace Game
