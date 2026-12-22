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

struct Spot
{
  float xMeters;
  float zMeters;
};
// Where the case lies, in the order of `SiteKitKind`.
constexpr Spot CASES[] = {{0.0f, 1.5f}, {0.0f, 5.5f}, {-5.0f, 3.0f}};

// An emblem hangs on the foot of a tower: this far out from its middle, which is the face of the foot,
// and this far above the ground.
constexpr float EMBLEM_OUT_METERS = 2.0f;
constexpr float EMBLEM_UP_METERS = 0.8f;
// The way the front of a piece faces after each quarter turn.
constexpr Spot FRONTS[] = {{0.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, -1.0f}, {-1.0f, 0.0f}};

} // namespace

std::span<const SiteKitPiece> PiecesOf(SiteKitKind _kit) noexcept
{
  switch (_kit)
  {
  case SiteKitKind::Relay:
    return RELAY;
  case SiteKitKind::Depot:
    return DEPOT;
  case SiteKitKind::Outpost:
    return OUTPOST;
  }
  return {};
}

std::vector<SitePlacement> PlaceKit(SiteKitKind _kit, float _xMeters, float _padMeters, float _zMeters)
{
  std::vector<SitePlacement> placements;
  for (const SiteKitPiece& piece : PiecesOf(_kit))
  {
    const float xMeters = _xMeters + piece.xMeters;
    const float zMeters = _zMeters + piece.zMeters;
    placements.push_back(
      {.kind = piece.kind, .xMeters = xMeters, .baseMeters = _padMeters, .zMeters = zMeters, .quarterTurns = piece.quarterTurns});
    if (piece.kind == LightTower)
    {
      for (std::uint8_t turns = 0; turns < 4; ++turns)
      {
        placements.push_back({.kind = Emblem,
                              .xMeters = xMeters + FRONTS[turns].xMeters * EMBLEM_OUT_METERS,
                              .baseMeters = _padMeters + EMBLEM_UP_METERS,
                              .zMeters = zMeters + FRONTS[turns].zMeters * EMBLEM_OUT_METERS,
                              .quarterTurns = turns});
      }
    }
  }
  const Spot& caseAt = CASES[static_cast<std::size_t>(_kit)];
  placements.push_back(
    {.kind = Case, .xMeters = _xMeters + caseAt.xMeters, .baseMeters = _padMeters, .zMeters = _zMeters + caseAt.zMeters});
  return placements;
}

} // namespace Game
