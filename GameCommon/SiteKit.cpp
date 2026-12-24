#include "pch.h"

#include "SiteKit.h"

#include <cstddef>

namespace Game
{

namespace
{

using enum SitePieceKind;

constexpr SiteKitPiece RELAY[] = {{RelayHouse, 0.0f, 8.0f, 2},   {LightTower, -11.0f, 10.0f, 0}, {GuardHut, 12.0f, 5.0f, 3},
                                  {LowWall, -8.0f, -1.0f, 0},    {LowWall, 4.0f, -4.0f, 0},      {LowWall, -3.0f, -12.0f, 1},
                                  {HighBlock, -13.0f, -7.0f, 0}, {LowWall, 11.0f, -8.0f, 1}};
constexpr SiteKitPiece DEPOT[] = {{DepotHall, -2.0f, 11.0f, 2}, {LightTower, 11.0f, 9.0f, 0}, {HighBlock, -13.0f, 2.0f, 0},
                                  {HighBlock, -5.0f, -8.0f, 0}, {LowWall, 4.0f, 1.0f, 0},     {LowWall, 11.0f, -5.0f, 1},
                                  {LowWall, -5.0f, 0.0f, 1},    {LowWall, 3.0f, -13.0f, 0}};
constexpr SiteKitPiece OUTPOST[] = {{LightTower, 0.0f, 0.0f, 0}, {GuardHut, -10.0f, 10.0f, 2}, {GuardHut, 10.0f, -10.0f, 0},
                                    {LowWall, 8.0f, 9.0f, 0},    {LowWall, -8.0f, -9.0f, 0},   {LowWall, 0.0f, 14.0f, 0},
                                    {LowWall, -15.0f, 0.0f, 1},  {LowWall, 15.0f, 1.0f, 1},    {HighBlock, 0.0f, -14.0f, 0}};
constexpr SiteKitPiece NEST[] = {{Fabricator, 0.0f, 6.0f, 2},  {HighBlock, -12.0f, 3.0f, 0}, {HighBlock, 11.0f, 8.0f, 0},
                                 {HighBlock, -3.0f, 14.5f, 0}, {LowWall, 8.0f, -4.0f, 0},    {LowWall, -7.0f, -6.0f, 1},
                                 {LowWall, 2.0f, -13.0f, 0}};

// A generator and the cover around it: walls to its sides and a block behind it.
constexpr SiteKitPiece GENERATOR[] = {
  {Generator, 0.0f, 0.0f, 0}, {LowWall, -6.0f, 1.5f, 1}, {LowWall, 6.0f, -1.5f, 1}, {HighBlock, 1.5f, 6.5f, 0}};

struct Spot
{
  float xMeters;
  float zMeters;
};
// Where the case lies, in the order of `SiteKitKind`.
constexpr Spot CASES[] = {{0.0f, 1.5f}, {0.0f, 5.5f}, {-5.0f, 3.0f}, {0.0f, 0.0f}};

// An emblem hangs on the foot of a tower: this far out from its middle, which is the face of the foot,
// and this far above the ground.
constexpr float EMBLEM_OUT_METERS = 2.0f;
constexpr float EMBLEM_UP_METERS = 0.8f;
// And on the dark block in the lintel of a gate.
constexpr float GATE_EMBLEM_OUT_METERS = 1.0f;
constexpr float GATE_EMBLEM_UP_METERS = 5.0f;
// The way the front of a piece faces after each quarter turn.
constexpr Spot FRONTS[] = {{0.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, -1.0f}, {-1.0f, 0.0f}};

// Seen from the middle, the relay house stands between the towers of two pads and hides neither (TheHubHidesOneTowerAtMost).
constexpr SiteKitPiece HUB[] = {{PrintHall, 0.0f, -21.0f, 0},   {Workshop, 26.0f, 2.0f, 3},      {Pylon, -9.0f, 27.0f, 0},
                                {Pylon, 9.0f, 27.0f, 0},        {Terminal, -10.0f, -5.0f, 1},    {DepotHall, -27.0f, -5.0f, 1},
                                {RelayHouse, -19.5f, 18.5f, 2}, {LightTower, -18.0f, -22.0f, 0}, {JumpGate, 14.0f, 2.0f, 1}};
// Along the way from the print hall's gate out between the pylons, facing who walks it, beside the doors, and where the paving ends.
constexpr SiteKitPiece HUB_LAMPS[] = {
  {Lamp, -6.5f, 6.0f, 0},     {Lamp, 6.5f, 6.0f, 0},      {Lamp, -6.5f, 12.0f, 0},  {Lamp, 6.5f, 12.0f, 0},    {Lamp, -6.5f, 18.0f, 0},
  {Lamp, 6.5f, 18.0f, 0},     {Lamp, -6.5f, 24.0f, 0},    {Lamp, 6.5f, 24.0f, 0},   {Lamp, -6.0f, -11.0f, 0},  {Lamp, 6.0f, -11.0f, 0},
  {Lamp, -22.25f, 13.25f, 0}, {Lamp, -16.75f, 13.25f, 0}, {Lamp, -22.5f, 3.0f, 1},  {Lamp, -22.5f, -13.0f, 1}, {Lamp, 19.5f, 13.5f, 1},
  {Lamp, 19.5f, -9.5f, 1},    {Lamp, -14.0f, 28.5f, 0},   {Lamp, 14.0f, 28.5f, 0},  {Lamp, 20.5f, 24.0f, 0},   {Lamp, 26.0f, 18.0f, 1},
  {Lamp, -30.5f, 8.0f, 1},    {Lamp, -25.5f, -17.5f, 1},  {Lamp, 27.0f, -15.5f, 1}, {Lamp, 21.5f, -23.0f, 0},  {Lamp, 17.0f, -15.0f, 1}};

// A piece of a layout as it stands when the layout is turned about its middle and put somewhere.
[[nodiscard]] SitePlacement Placed(const SiteKitPiece& _piece, float _xMeters, float _padMeters, float _zMeters,
                                   std::uint8_t _quarterTurns) noexcept
{
  // A quarter turn to the right takes what was north of the middle to the east of it.
  float xMeters = _piece.xMeters;
  float zMeters = _piece.zMeters;
  for (std::uint8_t turn = 0; turn < _quarterTurns % 4U; ++turn)
  {
    const float wasX = xMeters;
    xMeters = zMeters;
    zMeters = -wasX;
  }
  return {.kind = _piece.kind,
          .xMeters = _xMeters + xMeters,
          .baseMeters = _padMeters,
          .zMeters = _zMeters + zMeters,
          .quarterTurns = static_cast<std::uint8_t>((_piece.quarterTurns + _quarterTurns) % 4U)};
}

// The emblem on each side of a tower's foot.
void AppendEmblems(const SitePlacement& _tower, SitePieceKind _emblem, std::vector<SitePlacement>& _placements)
{
  for (std::uint8_t turns = 0; turns < 4; ++turns)
  {
    _placements.push_back({.kind = _emblem,
                           .xMeters = _tower.xMeters + FRONTS[turns].xMeters * EMBLEM_OUT_METERS,
                           .baseMeters = _tower.baseMeters + EMBLEM_UP_METERS,
                           .zMeters = _tower.zMeters + FRONTS[turns].zMeters * EMBLEM_OUT_METERS,
                           .quarterTurns = turns});
  }
}

// The emblem on both sides of a gate, over the way through.
void AppendGateEmblems(const SitePlacement& _gate, std::vector<SitePlacement>& _placements)
{
  for (const std::uint8_t halfTurn : {std::uint8_t{0}, std::uint8_t{2}})
  {
    const auto turns = static_cast<std::uint8_t>((_gate.quarterTurns + halfTurn) % 4U);
    _placements.push_back({.kind = Emblem,
                           .xMeters = _gate.xMeters + FRONTS[turns].xMeters * GATE_EMBLEM_OUT_METERS,
                           .baseMeters = _gate.baseMeters + GATE_EMBLEM_UP_METERS,
                           .zMeters = _gate.zMeters + FRONTS[turns].zMeters * GATE_EMBLEM_OUT_METERS,
                           .quarterTurns = turns});
  }
}

} // namespace

std::span<const SiteKitPiece> PiecesOf(SiteKitKind _kit) noexcept
{
  switch (_kit)
  {
  case SiteKitKind::Relay:
  case SiteKitKind::Station:
    return RELAY;
  case SiteKitKind::Depot:
    return DEPOT;
  case SiteKitKind::Outpost:
    return OUTPOST;
  case SiteKitKind::Nest:
  case SiteKitKind::Printer:
    return NEST;
  }
  return {};
}

std::vector<SitePlacement> PlaceKit(SiteKitKind _kit, SiteHolder _holder, float _xMeters, float _padMeters, float _zMeters,
                                    std::uint8_t _quarterTurns)
{
  // The Apocrypha's emblem is the Canon's, broken.
  const SitePieceKind emblem = _holder == SiteHolder::Apocrypha ? EmblemBroken : Emblem;
  std::vector<SitePlacement> placements;
  for (const SiteKitPiece& piece : PiecesOf(_kit))
  {
    const SitePlacement placed = Placed(piece, _xMeters, _padMeters, _zMeters, _quarterTurns);
    placements.push_back(placed);
    if (piece.kind == LightTower)
    {
      AppendEmblems(placed, emblem, placements);
    }
  }
  // No Case goes through a gate, so none stands where only a gate leads to (ADR-094).
  if (!IsOnIsland(_kit))
  {
    const Spot& caseAt = CASES[static_cast<std::size_t>(_kit)];
    placements.push_back(
      Placed({.kind = Case, .xMeters = caseAt.xMeters, .zMeters = caseAt.zMeters}, _xMeters, _padMeters, _zMeters, _quarterTurns));
  }
  for (SitePlacement& placement : placements)
  {
    placement.holder = _holder;
  }
  return placements;
}

std::vector<SitePlacement> PlaceGate(float _xMeters, float _padMeters, float _zMeters, std::uint8_t _quarterTurns)
{
  std::vector<SitePlacement> placements = {Placed({.kind = JumpGate}, _xMeters, _padMeters, _zMeters, _quarterTurns)};
  // A copy, because the list grows while the emblems are added.
  const SitePlacement gate = placements.front();
  AppendGateEmblems(gate, placements);
  return placements;
}

std::vector<SitePlacement> PlaceGenerator(float _xMeters, float _padMeters, float _zMeters, std::uint8_t _quarterTurns)
{
  std::vector<SitePlacement> placements;
  for (const SiteKitPiece& piece : GENERATOR)
  {
    placements.push_back(Placed(piece, _xMeters, _padMeters, _zMeters, _quarterTurns));
    placements.back().holder = SiteHolder::Nobody;
  }
  return placements;
}

std::span<const SiteKitPiece> HubPieces() noexcept
{
  return HUB;
}

std::vector<SitePlacement> PlaceHub(float _xMeters, float _padMeters, float _zMeters, std::uint8_t _quarterTurns)
{
  // The paving first, so that what stands on it is listed after it.
  std::vector<SitePlacement> placements = {Placed({.kind = Plaza}, _xMeters, _padMeters, _zMeters, _quarterTurns)};
  for (const SiteKitPiece& piece : HUB)
  {
    const SitePlacement placed = Placed(piece, _xMeters, _padMeters, _zMeters, _quarterTurns);
    placements.push_back(placed);
    if (piece.kind == LightTower)
    {
      AppendEmblems(placed, Emblem, placements);
    }
    else if (piece.kind == JumpGate)
    {
      AppendGateEmblems(placed, placements);
    }
  }
  for (const SiteKitPiece& lamp : HUB_LAMPS)
  {
    placements.push_back(Placed(lamp, _xMeters, _padMeters, _zMeters, _quarterTurns));
  }
  return placements;
}

} // namespace Game
