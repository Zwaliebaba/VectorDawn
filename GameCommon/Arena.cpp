#include "pch.h"

#include "Arena.h"

#include "SiteKit.h"
#include "Tuning.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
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

// The outpost stands north of the boxes, straight ahead of where the player starts and clear of all of them.
constexpr float OUTPOST_X_METERS = 0.0f;
constexpr float OUTPOST_Z_METERS = 86.0f;
// How far outside the pad the ground takes to come back to its own height.
constexpr float PAD_SHOULDER_METERS = 12.0f;

// Three waves of different length and heading: rolling ground with sightlines that open and close,
// a few meters from crest to hollow, and gentle enough to run on everywhere.
[[nodiscard]] float RollingMeters(float _xMeters, float _zMeters) noexcept
{
  const float broad = 2.2f * std::sin(_xMeters * 0.035f) * std::cos(_zMeters * 0.028f);
  const float cross = 1.1f * std::sin((_xMeters + _zMeters) * 0.061f + 1.3f);
  const float fine = 0.4f * std::cos(_xMeters * 0.13f - _zMeters * 0.11f);
  return broad + cross + fine;
}

} // namespace

Arena::Arena(Heightfield _ground, std::vector<Box> _cover, std::vector<SitePlacement> _pieces)
  : m_ground(std::move(_ground)),
    m_cover(std::move(_cover)),
    m_pieces(std::move(_pieces)),
    m_looseCoverCount(m_cover.size()),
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

Arena MakeMvpArena()
{
  constexpr std::uint32_t CELLS = 125;
  constexpr float SPACING_METERS = 2.0f;
  constexpr float HALF_METERS = static_cast<float>(CELLS) * SPACING_METERS * 0.5f;

  const Heightfield::Desc desc{
    .cellsX = CELLS, .cellsZ = CELLS, .spacingMeters = SPACING_METERS, .originXMeters = -HALF_METERS, .originZMeters = -HALF_METERS};

  // The pad takes the height the rolling ground has at its middle.
  const float padMeters = RollingMeters(OUTPOST_X_METERS, OUTPOST_Z_METERS);
  std::vector<float> heightsMeters;
  heightsMeters.reserve((static_cast<std::size_t>(CELLS) + 1) * (static_cast<std::size_t>(CELLS) + 1));
  for (std::uint32_t sampleZ = 0; sampleZ <= CELLS; ++sampleZ)
  {
    for (std::uint32_t sampleX = 0; sampleX <= CELLS; ++sampleX)
    {
      const float xMeters = desc.originXMeters + static_cast<float>(sampleX) * SPACING_METERS;
      const float zMeters = desc.originZMeters + static_cast<float>(sampleZ) * SPACING_METERS;
      const float rollingMeters = RollingMeters(xMeters, zMeters);
      // The pad is level, and the ground around it comes up or down to meet it.
      const float fromPadMeters = std::hypot(xMeters - OUTPOST_X_METERS, zMeters - OUTPOST_Z_METERS);
      const float outside = std::clamp((fromPadMeters - SITE_PAD_RADIUS_METERS) / PAD_SHOULDER_METERS, 0.0f, 1.0f);
      const float eased = outside * outside * (3.0f - 2.0f * outside);
      heightsMeters.push_back(padMeters + (rollingMeters - padMeters) * eased);
    }
  }
  Heightfield ground(desc, std::move(heightsMeters));

  // Cover around the middle of the chunk, where the player starts: center X, center Z, half width, half depth, height.
  struct Placement
  {
    float xMeters;
    float zMeters;
    float halfWidthMeters;
    float halfDepthMeters;
    float heightMeters;
  };
  constexpr Placement PLACEMENTS[] = {
    {6.0f, 10.0f, 1.5f, 0.6f, 1.3f},   {-9.0f, 14.0f, 0.6f, 2.0f, 1.3f},  {14.0f, 24.0f, 2.0f, 2.0f, 2.6f},
    {-18.0f, 30.0f, 1.2f, 1.2f, 2.6f}, {0.0f, 36.0f, 3.0f, 0.6f, 1.3f},   {24.0f, 8.0f, 0.6f, 2.5f, 1.3f},
    {-26.0f, 6.0f, 2.0f, 0.6f, 1.3f},  {10.0f, -12.0f, 1.5f, 1.5f, 2.6f}, {-12.0f, -16.0f, 2.5f, 0.6f, 1.3f},
    {30.0f, 34.0f, 1.2f, 1.2f, 2.6f},  {-34.0f, 26.0f, 0.6f, 2.0f, 1.3f}, {4.0f, 52.0f, 2.0f, 2.0f, 2.6f},
    {-22.0f, 50.0f, 3.0f, 0.6f, 1.3f}, {22.0f, 50.0f, 0.6f, 3.0f, 1.3f},  {40.0f, -6.0f, 1.5f, 1.5f, 2.6f},
    {-40.0f, -8.0f, 1.5f, 1.5f, 2.6f},
  };

  std::vector<Box> cover;
  cover.reserve(std::size(PLACEMENTS));
  for (const Placement& placement : PLACEMENTS)
  {
    // A box is sunk half a meter so that no corner hangs over a slope.
    const float groundMeters = ground.HeightMeters(placement.xMeters, placement.zMeters);
    cover.push_back(
      Box{.min = {placement.xMeters - placement.halfWidthMeters, groundMeters - 0.5f, placement.zMeters - placement.halfDepthMeters},
          .max = {placement.xMeters + placement.halfWidthMeters, groundMeters + placement.heightMeters,
                  placement.zMeters + placement.halfDepthMeters}});
  }

  return {std::move(ground), std::move(cover),
          PlaceKit(SiteKitKind::Outpost, SiteHolder::Apocrypha, OUTPOST_X_METERS, padMeters, OUTPOST_Z_METERS)};
}

Arena MakeLandscapeArena(Heightfield _ground, std::span<const GroundPlace> _places)
{
  // The kinds of site take turns over the pads, in the order of the file, which is the order the export
  // from Blender shows them in. Picking them from a seed comes with the orders.
  constexpr SiteKitKind KITS[] = {SiteKitKind::Relay, SiteKitKind::Depot, SiteKitKind::Outpost};

  std::vector<SitePlacement> pieces;
  std::vector<Arena::SiteDesc> sites;
  std::optional<Arena::StartDesc> start;
  std::optional<Arena::HubDesc> hub;
  std::size_t pads = 0;
  for (const GroundPlace& place : _places)
  {
    // The export has checked that the ground under a marker is level as far as what stands there reaches.
    const float groundMeters = _ground.HeightMeters(place.xMeters, place.zMeters);
    std::vector<SitePlacement> placed;
    if (place.kind == "Hub")
    {
      placed = PlaceHub(place.xMeters, groundMeters, place.zMeters, place.quarterTurns);
      start = Arena::StartDesc{.xMeters = place.xMeters, .zMeters = place.zMeters};
      // Orders are taken at the hub's terminal. A hub without one has no orders.
      const auto terminal = std::ranges::find(placed, SitePieceKind::Terminal, &SitePlacement::kind);
      if (terminal != placed.end())
      {
        hub = Arena::HubDesc{
          .xMeters = place.xMeters, .zMeters = place.zMeters, .terminalXMeters = terminal->xMeters, .terminalZMeters = terminal->zMeters};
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
  if (start.has_value())
  {
    arena.SetStart(*start);
  }
  if (hub.has_value())
  {
    arena.SetHub(*hub);
  }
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
  return MakeLandscapeArena(std::move(*ground), LoadPlaces(_directory / PLACES_FILE));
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
