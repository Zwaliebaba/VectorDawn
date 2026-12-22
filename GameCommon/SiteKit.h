#pragma once

#include "SitePiece.h"

#include <cstdint>
#include <span>
#include <vector>

namespace Game
{

/// The layouts a site can have (Design/04-first-outing.md, section 5).
enum class SiteKitKind : std::uint8_t
{
  Relay,
  Depot,
  Outpost
};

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
/// the case at its place, and the emblem of who holds it on each side of every tower's foot.
[[nodiscard]] std::vector<SitePlacement> PlaceKit(SiteKitKind _kit, float _xMeters, float _padMeters, float _zMeters);

} // namespace Game
