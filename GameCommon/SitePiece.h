#pragma once

#include <DirectXMath.h>

#include "Box.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace Game
{

/// What a site is built from (ADR-030). The name of a kind is the name of its model, and the order is
/// the order of every table that is indexed by it.
enum class SitePieceKind : std::uint8_t
{
  LowWall,
  HighBlock,
  GuardHut,
  LightTower,
  RelayHouse,
  DepotHall,
  Fabricator,
  Case,         // a prop: it stops nothing
  Emblem,       // the Canon's, and it stops nothing
  EmblemBroken, // the Apocrypha's
  PrintHall,    // from here on the pieces of the hub
  Workshop,
  Pylon,
  Terminal,
  Plaza,        // the paving, which is walked on as the ground under it
  Lamp,         // a ground lamp, and it stops nothing
  JumpGate,     // walked through to come out of another one (ADR-094)
  JumpField,    // what stands in a gate that is open: it stops nothing, and no layout has one
  Generator,    // feeds the gate of an island while it runs (ADR-096)
  GeneratorCore // what turns in a generator that runs: it stops nothing, and no layout has one
};
inline constexpr std::size_t SITE_PIECE_KIND_COUNT = 20;

/// The name of a kind, which its model file carries: `GuardHut` is read from `GuardHut.cmo`.
[[nodiscard]] std::wstring_view NameOf(SitePieceKind _kind) noexcept;

/// One block of a piece that stops people and shots, in the piece's own space: the origin is the middle
/// of its footprint on the ground, its front faces +Z, and the axes are the world's (ADR-007).
struct SiteSolid
{
  float widthMeters = 0.0f; // along X
  float depthMeters = 0.0f; // along Z
  float fromMeters = 0.0f;  // above the ground
  float toMeters = 0.0f;
  float middleXMeters = 0.0f;
  float middleZMeters = 0.0f;
};

/// The blocks of a kind. A building leans above head height, so it is a stack of them; a prop has none.
[[nodiscard]] std::span<const SiteSolid> SolidsOf(SitePieceKind _kind) noexcept;

/// Who holds a piece, which is what its light is colored by (ADR-046). The rules of the fight do not read it.
enum class SiteHolder : std::uint8_t
{
  Canon,     // the green the models are made in
  Apocrypha, // everyone an order is against
  Nobody     // a machine that runs by itself: the misprints'
};

/// A piece standing in the world. It is turned by quarter turns only, so that its blocks stay on the
/// axes and the collision of boxes is enough.
struct SitePlacement
{
  SitePieceKind kind = SitePieceKind::LowWall;
  float xMeters = 0.0f;
  float baseMeters = 0.0f; // the height its origin stands at
  float zMeters = 0.0f;
  std::uint8_t quarterTurns = 0; // to the right seen from above: at 0 the front faces +Z, at 1 it faces +X
  SiteHolder holder = SiteHolder::Canon;
};

/// From a piece's own space to the world's, as a row-vector matrix. The server's boxes and the client's
/// triangles both go through it, so what is drawn is what stops a shot.
[[nodiscard]] DirectX::XMMATRIX XM_CALLCONV WorldOf(const SitePlacement& _placement) noexcept;

/// Add the blocks of a placed piece to `_boxes`. A block that stands on the ground reaches half a meter
/// into it, as its model does, so that no corner hangs over a slope.
void AppendSolids(const SitePlacement& _placement, std::vector<Box>& _boxes);

} // namespace Game
