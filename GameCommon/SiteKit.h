#pragma once

#include "SitePiece.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace Game
{

/// The layouts a site can have (Design/04-first-outing.md, section 5). The nest is an abandoned fabricator that
/// still prints: nobody holds it, and only misprints stand there (ADR-092).
enum class SiteKitKind : std::uint8_t
{
  Relay,
  Depot,
  Outpost,
  Nest,
  Printer, // the same on an island that only a jump gate leads to, and it never stops printing (ADR-094)
  Station  // soldiers on such an island, whose gate is dead until its generators run (ADR-096)
};

/// The most lines that feed one printer, or generators that feed one gate: each is a bit of a byte on the wire.
inline constexpr std::size_t MOST_FEEDS = 8;

/// Every block of a kit stays this far from the middle of its pad, and the pad is level that far out.
inline constexpr float SITE_PAD_RADIUS_METERS = 20.0f;

/// A piece of a kit: where its middle stands from the middle of the pad, with +Z up the plan.
struct SiteKitPiece
{
  SitePieceKind kind = SitePieceKind::LowWall;
  float xMeters = 0.0f;
  float zMeters = 0.0f;
  std::uint8_t quarterTurns = 0;
};

/// The buildings and cover of a kit, as Design/Art/Landscape/tools/pieces.py lays them out.
[[nodiscard]] std::span<const SiteKitPiece> PiecesOf(SiteKitKind _kit) noexcept;

/// Everything of a kit as it stands on a level pad whose middle is at (`_xMeters`, `_zMeters`): its pieces,
/// the case at its place, and the emblem of `_holder` on each side of every tower's foot. The whole
/// kit is turned to the right about the middle of the pad by `_quarterTurns`.
[[nodiscard]] std::vector<SitePlacement> PlaceKit(SiteKitKind _kit, SiteHolder _holder, float _xMeters, float _padMeters, float _zMeters,
                                                  std::uint8_t _quarterTurns = 0);

/// A jump gate as it stands on level ground: the gate, and the emblem of the Canon over the way through on both sides.
/// Only gates the player's own side holds are walked through, so every gate is the Canon's.
[[nodiscard]] std::vector<SitePlacement> PlaceGate(float _xMeters, float _padMeters, float _zMeters, std::uint8_t _quarterTurns = 0);

/// A generator as it stands on level ground, with the cover around it. Nobody holds it.
[[nodiscard]] std::vector<SitePlacement> PlaceGenerator(float _xMeters, float _padMeters, float _zMeters, std::uint8_t _quarterTurns = 0);

/// The middle of the core in a generator that runs is this far over the ground.
inline constexpr float GENERATOR_CORE_UP_METERS = 4.15f;

/// Whether only a jump gate leads to a site of this kind.
[[nodiscard]] constexpr bool IsOnIsland(SiteKitKind _kit) noexcept
{
  return _kit == SiteKitKind::Printer || _kit == SiteKitKind::Station;
}

/// The middle of the field in a gate that is open is this far over the ground.
inline constexpr float JUMP_FIELD_UP_METERS = 2.25f;

/// The hub stays inside this distance of its middle, and its paving is that wide.
inline constexpr float HUB_RADIUS_METERS = 34.0f;

/// The buildings of the hub, as Design/Art/Landscape/tools/pieces.py lays them out. The paving and the lamps are not among them.
[[nodiscard]] std::span<const SiteKitPiece> HubPieces() noexcept;

/// The hub as it stands on its level ground: the paving, its buildings with the Canon's emblem on the tower, and the
/// lamps. The hub is the Canon's.
[[nodiscard]] std::vector<SitePlacement> PlaceHub(float _xMeters, float _padMeters, float _zMeters, std::uint8_t _quarterTurns = 0);

} // namespace Game
