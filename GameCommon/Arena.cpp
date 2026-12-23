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
}

float XM_CALLCONV Arena::FloorMeters(FXMVECTOR _feet) const noexcept
{
  XMFLOAT3 feet;
  XMStoreFloat3(&feet, _feet);
  float floorMeters = m_ground.HeightMeters(feet.x, feet.z);
  for (const Box& box : m_cover)
  {
    const bool over = feet.x >= box.min.x && feet.x <= box.max.x && feet.z >= box.min.z && feet.z <= box.max.z;
    if (over && CanStandOn(box, feet.y))
    {
      floorMeters = std::max(floorMeters, box.max.y);
    }
  }
  return floorMeters;
}

XMVECTOR XM_CALLCONV Arena::KeepClear(FXMVECTOR _feet) const noexcept
{
  XMVECTOR feet = _feet;
  for (const Box& box : m_cover)
  {
    const float feetMeters = XMVectorGetY(feet);
    const bool besideIt = feetMeters < box.max.y && feetMeters + CHARACTER_HEIGHT_METERS > box.min.y;
    if (!besideIt || CanStandOn(box, feetMeters))
    {
      continue;
    }

    // The level line from the nearest point of the box to the character's center.
    const XMVECTOR boxMin = XMLoadFloat3(&box.min);
    const XMVECTOR boxMax = XMLoadFloat3(&box.max);
    const XMVECTOR away = XMVectorSetY(XMVectorSubtract(feet, XMVectorClamp(feet, boxMin, boxMax)), 0.0f);
    const float distanceSquared = XMVectorGetX(XMVector3LengthSq(away));
    if (distanceSquared >= CHARACTER_RADIUS_METERS * CHARACTER_RADIUS_METERS)
    {
      continue;
    }

    if (distanceSquared > 1.0e-8f)
    {
      // The center is outside the box and the body overlaps a face or a corner: back off along the shortest line.
      const float distance = std::sqrt(distanceSquared);
      feet = XMVectorAdd(feet, XMVectorScale(away, (CHARACTER_RADIUS_METERS - distance) / distance));
      continue;
    }

    // The center is inside the box: leave by the nearest face.
    const float toMinX = XMVectorGetX(feet) - box.min.x;
    const float toMaxX = box.max.x - XMVectorGetX(feet);
    const float toMinZ = XMVectorGetZ(feet) - box.min.z;
    const float toMaxZ = box.max.z - XMVectorGetZ(feet);
    const float nearest = std::min({toMinX, toMaxX, toMinZ, toMaxZ});
    if (nearest == toMinX)
    {
      feet = XMVectorSetX(feet, box.min.x - CHARACTER_RADIUS_METERS);
    }
    else if (nearest == toMaxX)
    {
      feet = XMVectorSetX(feet, box.max.x + CHARACTER_RADIUS_METERS);
    }
    else if (nearest == toMinZ)
    {
      feet = XMVectorSetZ(feet, box.min.z - CHARACTER_RADIUS_METERS);
    }
    else
    {
      feet = XMVectorSetZ(feet, box.max.z + CHARACTER_RADIUS_METERS);
    }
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
  std::optional<float> nearest = m_ground.RayMeters(_origin, _direction, _maxMeters);
  for (const Box& box : m_cover)
  {
    const std::optional<float> hit = RayBoxMeters(_origin, _direction, nearest.value_or(_maxMeters), box);
    if (hit.has_value())
    {
      nearest = hit;
    }
  }
  return nearest;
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
