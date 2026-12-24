#include "pch.h"

#include "SitePiece.h"

#include <algorithm>
#include <array>

using namespace DirectX;

namespace Game
{

namespace
{

constexpr float SUNK_METERS = 0.5f;

// In the order of `SitePieceKind`.
constexpr std::array<std::wstring_view, SITE_PIECE_KIND_COUNT> NAMES = {
  L"LowWall", L"HighBlock", L"GuardHut",     L"LightTower", L"RelayHouse", L"DepotHall",    L"Fabricator",
  L"Case",    L"Emblem",    L"EmblemBroken", L"PrintHall",  L"Workshop",   L"Pylon",        L"Terminal",
  L"Plaza",   L"Lamp",      L"JumpGate",     L"JumpField",  L"Generator",  L"GeneratorCore"};

// The sizes are those of Design/Art/Landscape/tools/pieces.py, which the models are checked against when
// they are exported. That table is in Blender's axes and this one in the world's: a middle that is off
// the origin changes sign on both axes on the way.
constexpr SiteSolid LOW_WALL[] = {{6.0f, 1.2f, 0.0f, 1.2f}};
constexpr SiteSolid HIGH_BLOCK[] = {{4.0f, 4.0f, 0.0f, 2.6f}};
constexpr SiteSolid GUARD_HUT[] = {{6.0f, 4.0f, 0.0f, 2.5f}, {5.7f, 3.7f, 2.5f, 4.0f}};
constexpr SiteSolid LIGHT_TOWER[] = {
  {4.0f, 4.0f, 0.0f, 2.5f}, {3.0f, 3.0f, 2.5f, 9.0f}, {2.1f, 2.1f, 9.0f, 17.0f}, {4.6f, 4.6f, 17.0f, 20.4f}};
constexpr SiteSolid RELAY_HOUSE[] = {{8.0f, 8.0f, 0.0f, 2.5f}, {7.4f, 7.4f, 2.5f, 6.0f}};
constexpr SiteSolid DEPOT_HALL[] = {{14.0f, 6.0f, 0.0f, 2.5f}, {13.6f, 5.6f, 2.5f, 4.5f}};
constexpr SiteSolid FABRICATOR[] = {{8.0f, 6.0f, 0.0f, 2.5f}, {7.6f, 5.6f, 2.5f, 4.4f}, {2.0f, 5.1f, 4.4f, 5.0f, -2.5f, 0.0f}};
constexpr SiteSolid PRINT_HALL[] = {{26.0f, 16.0f, 0.0f, 4.0f},
                                    {18.0f, 13.2f, 4.0f, 13.0f, 0.0f, 0.6f},
                                    {1.2f, 1.2f, 13.0f, 19.0f, 6.9f, -4.1f},
                                    {1.2f, 1.2f, 13.0f, 19.0f, -6.9f, -4.1f},
                                    {9.5f, 9.7f, 13.0f, 17.0f, 0.0f, 0.45f},
                                    {8.1f, 7.2f, 17.0f, 23.0f},
                                    {5.6f, 5.6f, 23.0f, 27.0f}};
constexpr SiteSolid WORKSHOP[] = {{20.0f, 8.0f, 0.0f, 2.5f},
                                  {19.5f, 7.5f, 2.5f, 5.0f},
                                  {11.0f, 4.2f, 5.0f, 7.6f, 3.5f, -0.6f},
                                  {1.2f, 1.2f, 5.0f, 9.4f, -3.9f, -0.9f},
                                  {1.2f, 1.2f, 5.0f, 11.2f, -5.9f, -0.9f},
                                  {1.2f, 1.2f, 5.0f, 11.2f, -7.9f, -0.9f}};
constexpr SiteSolid PYLON[] = {{3.0f, 3.0f, 0.0f, 2.5f}, {2.05f, 2.05f, 2.5f, 9.0f}};
constexpr SiteSolid TERMINAL[] = {{1.2f, 0.8f, 0.0f, 2.1f}};
// A closed foot, and the claws over it that hold the core.
constexpr SiteSolid GENERATOR[] = {{3.2f, 3.2f, 0.0f, 2.5f}, {2.4f, 2.4f, 2.5f, 5.6f}};
// Two piers with a lintel between them. The way through is 4.4 meters wide and 4.4 high.
constexpr SiteSolid JUMP_GATE[] = {{2.8f, 3.0f, 0.0f, 2.5f, -3.6f, 0.0f},
                                   {2.8f, 3.0f, 0.0f, 2.5f, 3.6f, 0.0f},
                                   {4.4f, 1.65f, 4.4f, 6.2f},
                                   {2.3f, 2.25f, 2.5f, 8.0f, -3.35f, 0.0f},
                                   {2.3f, 2.25f, 2.5f, 8.0f, 3.35f, 0.0f}};

// A quarter turn has a cosine and a sine of exactly zero or one, so a turned piece lands on the axes to the last bit.
constexpr std::array<float, 4> TURN_COSINE = {1.0f, 0.0f, -1.0f, 0.0f};
constexpr std::array<float, 4> TURN_SINE = {0.0f, 1.0f, 0.0f, -1.0f};

} // namespace

std::wstring_view NameOf(SitePieceKind _kind) noexcept
{
  const auto index = static_cast<std::size_t>(_kind);
  return index < NAMES.size() ? NAMES[index] : std::wstring_view{};
}

std::span<const SiteSolid> SolidsOf(SitePieceKind _kind) noexcept
{
  switch (_kind)
  {
  case SitePieceKind::LowWall:
    return LOW_WALL;
  case SitePieceKind::HighBlock:
    return HIGH_BLOCK;
  case SitePieceKind::GuardHut:
    return GUARD_HUT;
  case SitePieceKind::LightTower:
    return LIGHT_TOWER;
  case SitePieceKind::RelayHouse:
    return RELAY_HOUSE;
  case SitePieceKind::DepotHall:
    return DEPOT_HALL;
  case SitePieceKind::Fabricator:
    return FABRICATOR;
  case SitePieceKind::PrintHall:
    return PRINT_HALL;
  case SitePieceKind::Workshop:
    return WORKSHOP;
  case SitePieceKind::Pylon:
    return PYLON;
  case SitePieceKind::Terminal:
    return TERMINAL;
  case SitePieceKind::JumpGate:
    return JUMP_GATE;
  case SitePieceKind::Generator:
    return GENERATOR;
  case SitePieceKind::Case:
  case SitePieceKind::Emblem:
  case SitePieceKind::EmblemBroken:
  case SitePieceKind::Plaza:
  case SitePieceKind::Lamp:
  case SitePieceKind::JumpField:
  case SitePieceKind::GeneratorCore:
    break;
  }
  return {};
}

XMMATRIX XM_CALLCONV WorldOf(const SitePlacement& _placement) noexcept
{
  const float cosine = TURN_COSINE[_placement.quarterTurns % 4U];
  const float sine = TURN_SINE[_placement.quarterTurns % 4U];
  // A turn to the right about +Y, then the move to where the piece stands.
  return XMMatrixSet(cosine, 0.0f, -sine, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, sine, 0.0f, cosine, 0.0f, _placement.xMeters, _placement.baseMeters,
                     _placement.zMeters, 1.0f);
}

void AppendSolids(const SitePlacement& _placement, std::vector<Box>& _boxes)
{
  const XMMATRIX world = WorldOf(_placement);
  for (const SiteSolid& solid : SolidsOf(_placement.kind))
  {
    const float fromMeters = solid.fromMeters > 0.0f ? solid.fromMeters : -SUNK_METERS;
    const XMVECTOR one = XMVector3Transform(
      XMVectorSet(solid.middleXMeters - solid.widthMeters * 0.5f, fromMeters, solid.middleZMeters - solid.depthMeters * 0.5f, 0.0f), world);
    const XMVECTOR other = XMVector3Transform(
      XMVectorSet(solid.middleXMeters + solid.widthMeters * 0.5f, solid.toMeters, solid.middleZMeters + solid.depthMeters * 0.5f, 0.0f),
      world);
    // A turn can carry either corner to either end of an axis.
    Box& box = _boxes.emplace_back();
    XMStoreFloat3(&box.min, XMVectorMin(one, other));
    XMStoreFloat3(&box.max, XMVectorMax(one, other));
  }
}

} // namespace Game
