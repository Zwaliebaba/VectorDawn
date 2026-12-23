#include "pch.h"

#include "Arena.h"

#include "SiteKit.h"
#include "Tuning.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <iterator>
#include <string_view>
#include <system_error>
#include <utility>

using namespace DirectX;

namespace Game
{

namespace
{

constexpr float EDGE_MARGIN_METERS = 1.0f;

// A character can stand on a box when its feet are no more than a step below the top.
[[nodiscard]] bool CanStandOn(const Box& _box, float _feetMeters) noexcept
{
  return _feetMeters + STEP_HEIGHT_METERS >= _box.max.y;
}

// How many boxes near a character are read from the squares they stand in. With more than this, all are read.
constexpr std::size_t MOST_BOXES_NEAR = 64;
// How far a character may be pushed in one pass before the boxes near where it started are not enough.
constexpr float PUSH_SLACK_METERS = 2.0f;

// A character pushed out of one box that it is beside and cannot step onto. Anywhere else it stays where it is.
[[nodiscard]] XMVECTOR XM_CALLCONV ClearOf(const Box& _box, FXMVECTOR _feet) noexcept
{
  XMVECTOR feet = _feet;
  const float feetMeters = XMVectorGetY(feet);
  const bool besideIt = feetMeters < _box.max.y && feetMeters + CHARACTER_HEIGHT_METERS > _box.min.y;
  if (!besideIt || CanStandOn(_box, feetMeters))
  {
    return feet;
  }

  // The level line from the nearest point of the box to the character's center.
  const XMVECTOR boxMin = XMLoadFloat3(&_box.min);
  const XMVECTOR boxMax = XMLoadFloat3(&_box.max);
  const XMVECTOR away = XMVectorSetY(XMVectorSubtract(feet, XMVectorClamp(feet, boxMin, boxMax)), 0.0f);
  const float distanceSquared = XMVectorGetX(XMVector3LengthSq(away));
  if (distanceSquared >= CHARACTER_RADIUS_METERS * CHARACTER_RADIUS_METERS)
  {
    return feet;
  }

  if (distanceSquared > 1.0e-8f)
  {
    // The center is outside the box and the body overlaps a face or a corner: back off along the shortest line.
    const float distance = std::sqrt(distanceSquared);
    return XMVectorAdd(feet, XMVectorScale(away, (CHARACTER_RADIUS_METERS - distance) / distance));
  }

  // The center is inside the box: leave by the nearest face.
  const float toMinX = XMVectorGetX(feet) - _box.min.x;
  const float toMaxX = _box.max.x - XMVectorGetX(feet);
  const float toMinZ = XMVectorGetZ(feet) - _box.min.z;
  const float toMaxZ = _box.max.z - XMVectorGetZ(feet);
  const float nearest = std::min({toMinX, toMaxX, toMinZ, toMaxZ});
  if (nearest == toMinX)
  {
    feet = XMVectorSetX(feet, _box.min.x - CHARACTER_RADIUS_METERS);
  }
  else if (nearest == toMaxX)
  {
    feet = XMVectorSetX(feet, _box.max.x + CHARACTER_RADIUS_METERS);
  }
  else if (nearest == toMinZ)
  {
    feet = XMVectorSetZ(feet, _box.min.z - CHARACTER_RADIUS_METERS);
  }
  else
  {
    feet = XMVectorSetZ(feet, _box.max.z + CHARACTER_RADIUS_METERS);
  }
  return feet;
}

} // namespace

Arena::Arena(Heightfield _ground, std::vector<Box> _cover, std::vector<SitePlacement> _pieces)
  : m_ground(std::move(_ground)),
    m_cover(std::move(_cover)),
    m_pieces(std::move(_pieces)),
    m_start{.xMeters = (m_ground.MinXMeters() + m_ground.MaxXMeters()) * 0.5f,
            .zMeters = (m_ground.MinZMeters() + m_ground.MaxZMeters()) * 0.5f}
{
  for (const SitePlacement& piece : m_pieces)
  {
    AppendSolids(piece, m_cover);
  }
  m_solids = Solids(m_cover, {}, {});
}

float XM_CALLCONV Arena::FloorMeters(FXMVECTOR _feet) const noexcept
{
  XMFLOAT3 feet;
  XMStoreFloat3(&feet, _feet);
  float floorMeters = m_ground.HeightMeters(feet.x, feet.z);
  const auto stepOnto = [&](const Box& _box)
  {
    const bool over = feet.x >= _box.min.x && feet.x <= _box.max.x && feet.z >= _box.min.z && feet.z <= _box.max.z;
    if (over && CanStandOn(_box, feet.y))
    {
      floorMeters = std::max(floorMeters, _box.max.y);
    }
  };
  // Only the boxes of the square the feet are in can be under them (ADR-058).
  std::array<std::uint32_t, MOST_BOXES_NEAR> near{};
  const std::size_t count = m_solids.BoxesNear(feet.x, feet.z, 0.0f, near);
  if (count > near.size())
  {
    std::ranges::for_each(m_cover, stepOnto);
    return floorMeters;
  }
  for (std::size_t index = 0; index < count; ++index)
  {
    stepOnto(m_cover[near[index]]);
  }
  return floorMeters;
}

XMVECTOR XM_CALLCONV Arena::KeepClear(FXMVECTOR _feet) const noexcept
{
  // The boxes are passed in their order, each pushing on from where the one before left the character.
  // Reading only the boxes near where it started gives the same result as reading all, as long as it
  // was never pushed farther than those boxes were looked for (ADR-058). When it was, all are read.
  std::array<std::uint32_t, MOST_BOXES_NEAR> near{};
  const std::size_t count = m_solids.BoxesNear(XMVectorGetX(_feet), XMVectorGetZ(_feet), CHARACTER_RADIUS_METERS + PUSH_SLACK_METERS, near);
  if (count <= near.size())
  {
    XMVECTOR feet = _feet;
    bool stayedNear = true;
    for (std::size_t index = 0; index < count && stayedNear; ++index)
    {
      feet = ClearOf(m_cover[near[index]], feet);
      const XMVECTOR pushed = XMVectorSetY(XMVectorSubtract(feet, _feet), 0.0f);
      stayedNear = XMVectorGetX(XMVector3LengthSq(pushed)) <= PUSH_SLACK_METERS * PUSH_SLACK_METERS;
    }
    if (stayedNear)
    {
      return KeepInside(feet);
    }
  }

  XMVECTOR feet = _feet;
  for (const Box& box : m_cover)
  {
    feet = ClearOf(box, feet);
  }
  return KeepInside(feet);
}

XMVECTOR XM_CALLCONV Arena::KeepInside(FXMVECTOR _feet) const noexcept
{
  const float feetMeters = XMVectorGetY(_feet);
  const XMVECTOR fieldMin =
    XMVectorSet(m_ground.MinXMeters() + EDGE_MARGIN_METERS, feetMeters, m_ground.MinZMeters() + EDGE_MARGIN_METERS, 0.0f);
  const XMVECTOR fieldMax =
    XMVectorSet(m_ground.MaxXMeters() - EDGE_MARGIN_METERS, feetMeters, m_ground.MaxZMeters() - EDGE_MARGIN_METERS, 0.0f);
  return XMVectorClamp(XMVectorSetW(_feet, 0.0f), fieldMin, fieldMax);
}

std::optional<float> XM_CALLCONV Arena::RayMeters(FXMVECTOR _origin, FXMVECTOR _direction, float _maxMeters) const noexcept
{
  const std::optional<float> ground = m_ground.RayMeters(_origin, _direction, _maxMeters);
  const std::optional<float> solid = m_solids.RayMeters(_origin, _direction, ground.value_or(_maxMeters));
  return solid.has_value() ? solid : ground;
}

Arena MakeLandscapeArena(Heightfield _ground, std::span<const GroundPlace> _places)
{
  // The kinds of site take turns over the pads, in the order of the file, which is the order the export
  // from Blender shows them in. Picking them from a seed comes with the orders.
  constexpr SiteKitKind KITS[] = {SiteKitKind::Relay, SiteKitKind::Depot, SiteKitKind::Outpost};

  std::vector<SitePlacement> pieces;
  std::vector<Arena::SiteDesc> sites;
  Arena::HubDesc hub;
  std::size_t pads = 0;
  for (const GroundPlace& place : _places)
  {
    // The export has checked that the ground under a marker is level as far as what stands there reaches.
    const float groundMeters = _ground.HeightMeters(place.xMeters, place.zMeters);
    std::vector<SitePlacement> placed;
    if (place.kind == "Hub")
    {
      placed = PlaceHub(place.xMeters, groundMeters, place.zMeters, place.quarterTurns);
      hub.xMeters = place.xMeters;
      hub.zMeters = place.zMeters;
      // Orders are taken at the hub's terminal.
      const auto terminal = std::ranges::find(placed, SitePieceKind::Terminal, &SitePlacement::kind);
      if (terminal != placed.end())
      {
        hub.terminalXMeters = terminal->xMeters;
        hub.terminalZMeters = terminal->zMeters;
      }
    }
    else if (place.kind == "Pad")
    {
      const SiteKitKind kit = KITS[pads++ % std::size(KITS)];
      // Orders are to clear sites, so every site is the enemy's.
      placed = PlaceKit(kit, SiteHolder::Apocrypha, place.xMeters, groundMeters, place.zMeters, place.quarterTurns);
      sites.push_back({.kit = kit, .xMeters = place.xMeters, .padMeters = groundMeters, .zMeters = place.zMeters});
    }
    else if (place.kind == "Fabricator")
    {
      placed.push_back({.kind = SitePieceKind::Fabricator,
                        .xMeters = place.xMeters,
                        .baseMeters = groundMeters,
                        .zMeters = place.zMeters,
                        .quarterTurns = place.quarterTurns,
                        .holder = SiteHolder::Nobody});
    }
    pieces.insert(pieces.end(), placed.begin(), placed.end());
  }

  Arena arena(std::move(_ground), {}, std::move(pieces));
  arena.SetStart({.xMeters = hub.xMeters, .zMeters = hub.zMeters});
  arena.SetHub(hub);
  arena.SetSites(std::move(sites));
  return arena;
}

namespace
{

constexpr std::wstring_view LANDSCAPE_DIRECTORY = L"Assets/Landscape";
constexpr std::wstring_view GROUND_FILE = L"Landscape.ground";
constexpr std::wstring_view PLACES_FILE = L"Landscape.places";

} // namespace

std::optional<Arena> LoadLandscapeArena(const std::filesystem::path& _directory)
{
  std::optional<Heightfield> ground;
  if (_directory.empty() || LoadGround(_directory / GROUND_FILE, ground) != GroundFault::None || !ground.has_value())
  {
    return std::nullopt;
  }
  const std::vector<GroundPlace> places = LoadPlaces(_directory / PLACES_FILE);
  const auto names = [&places](std::string_view _kind) { return std::ranges::find(places, _kind, &GroundPlace::kind) != places.end(); };
  if (!names("Hub") || !names("Pad"))
  {
    return std::nullopt;
  }
  // The same two files, read once more: what is hashed is what lies on the disk, not what was made of it.
  const std::array<std::filesystem::path, 2> files{_directory / GROUND_FILE, _directory / PLACES_FILE};
  const std::optional<WorldHash> hash = HashFiles(files);
  if (!hash.has_value())
  {
    return std::nullopt;
  }
  Arena arena = MakeLandscapeArena(std::move(*ground), places);
  arena.SetHash(*hash);
  return arena;
}

std::filesystem::path FindLandscapeDirectory(const std::filesystem::path& _start)
{
  std::error_code ignored;
  std::filesystem::path at = std::filesystem::absolute(_start, ignored);
  while (!at.empty())
  {
    const std::filesystem::path candidate = at / LANDSCAPE_DIRECTORY;
    if (std::filesystem::is_regular_file(candidate / GROUND_FILE, ignored))
    {
      return candidate;
    }
    const std::filesystem::path above = at.parent_path();
    if (above == at)
    {
      break;
    }
    at = above;
  }
  return {};
}

} // namespace Game
