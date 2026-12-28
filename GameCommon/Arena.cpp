#include "pch.h"

#include "Arena.h"

#include "SiteKit.h"
#include "Tuning.h"
#include "WorldPack.h"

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
#include <vector>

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

// The same for a box that is turned: seen from the box it lies along the axes.
[[nodiscard]] XMVECTOR XM_CALLCONV ClearOf(const TurnedBox& _box, FXMVECTOR _feet) noexcept
{
  const Box seen{.min = {-_box.halfMeters.x, _box.centerMeters.y - _box.halfMeters.y, -_box.halfMeters.z},
                 .max = {_box.halfMeters.x, _box.centerMeters.y + _box.halfMeters.y, _box.halfMeters.z}};
  const XMVECTOR from = IntoTurnedBox(_box, _feet);
  const XMVECTOR cleared = ClearOf(seen, from);
  // A character the box does not touch stays where it is to the last bit, which a turn there and back would not give.
  return XMVector3Equal(cleared, from) ? _feet : OutOfTurnedBox(_box, cleared);
}

// Whether a triangle is level enough to be stood on: no steeper than ground may be climbed.
[[nodiscard]] bool IsFloor(const SolidTriangle& _triangle) noexcept
{
  const XMVECTOR first = XMLoadFloat3(&_triangle.first);
  const XMVECTOR across =
    XMVector3Cross(XMVectorSubtract(XMLoadFloat3(&_triangle.second), first), XMVectorSubtract(XMLoadFloat3(&_triangle.third), first));
  const float level = std::hypot(XMVectorGetX(across), XMVectorGetZ(across));
  return level <= std::abs(XMVectorGetY(across)) * STEEPEST_CLIMB_RISE_PER_METER;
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

Arena::Arena(Heightfield _ground, std::vector<Box> _cover, std::vector<TurnedBox> _turnedCover, std::vector<SolidTriangle> _decks,
             std::vector<SitePlacement> _pieces)
  : Arena(std::move(_ground), std::move(_cover), std::move(_pieces))
{
  m_solids = Solids(m_cover, std::move(_turnedCover), std::move(_decks));
}

void Arena::SetFacets(FacetGround _facets)
{
  // The grid reaches as far as the facets do, on the lines it had: the land can be wider than the heights it
  // was built around (06-open-world.md, section 6).
  Heightfield::Desc desc = m_ground.Description();
  const float spacing = desc.spacingMeters;
  const float stepsWest = std::floor((_facets.MinXMeters() - desc.originXMeters) / spacing);
  const float stepsSouth = std::floor((_facets.MinZMeters() - desc.originZMeters) / spacing);
  desc.originXMeters += stepsWest * spacing;
  desc.originZMeters += stepsSouth * spacing;
  desc.cellsX = static_cast<std::uint32_t>(std::max(1.0f, std::ceil((_facets.MaxXMeters() - desc.originXMeters) / spacing)));
  desc.cellsZ = static_cast<std::uint32_t>(std::max(1.0f, std::ceil((_facets.MaxZMeters() - desc.originZMeters) / spacing)));
  m_ground = _facets.OnGrid(desc);
  m_facets.emplace(std::move(_facets));
}

float Arena::GroundMeters(float _xMeters, float _zMeters) const noexcept
{
  return m_facets.has_value() ? m_facets->HeightMeters(_xMeters, _zMeters) : m_ground.HeightMeters(_xMeters, _zMeters);
}

XMFLOAT2 Arena::GroundSlopeAt(float _xMeters, float _zMeters) const noexcept
{
  return m_facets.has_value() ? m_facets->SlopeAt(_xMeters, _zMeters) : m_ground.SlopeAt(_xMeters, _zMeters);
}

float XM_CALLCONV Arena::FloorMeters(FXMVECTOR _feet) const noexcept
{
  XMFLOAT3 feet;
  XMStoreFloat3(&feet, _feet);
  float floorMeters = GroundMeters(feet.x, feet.z);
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
  }
  else
  {
    for (std::size_t index = 0; index < count; ++index)
    {
      stepOnto(m_cover[near[index]]);
    }
  }

  const std::vector<TurnedBox>& turned = m_solids.TurnedBoxes();
  const auto stepOntoTurned = [&](const TurnedBox& _box)
  {
    const XMVECTOR seen = XMVectorAbs(IntoTurnedBox(_box, _feet));
    const float topMeters = _box.centerMeters.y + _box.halfMeters.y;
    const bool over = XMVectorGetX(seen) <= _box.halfMeters.x && XMVectorGetZ(seen) <= _box.halfMeters.z;
    if (over && feet.y + STEP_HEIGHT_METERS >= topMeters)
    {
      floorMeters = std::max(floorMeters, topMeters);
    }
  };
  const std::size_t turnedCount = turned.empty() ? 0 : m_solids.TurnedBoxesNear(feet.x, feet.z, 0.0f, near);
  if (turnedCount > near.size())
  {
    std::ranges::for_each(turned, stepOntoTurned);
  }
  else
  {
    for (std::size_t index = 0; index < turnedCount; ++index)
    {
      stepOntoTurned(turned[near[index]]);
    }
  }

  const std::vector<SolidTriangle>& decks = m_solids.Triangles();
  const auto stepOntoDeck = [&](const SolidTriangle& _deck)
  {
    const std::optional<float> deckMeters = HeightOnTriangleMeters(_deck, feet.x, feet.z);
    if (deckMeters.has_value() && feet.y + STEP_HEIGHT_METERS >= *deckMeters && IsFloor(_deck))
    {
      floorMeters = std::max(floorMeters, *deckMeters);
    }
  };
  const std::size_t deckCount = decks.empty() ? 0 : m_solids.TrianglesNear(feet.x, feet.z, 0.0f, near);
  if (deckCount > near.size())
  {
    std::ranges::for_each(decks, stepOntoDeck);
  }
  else
  {
    for (std::size_t index = 0; index < deckCount; ++index)
    {
      stepOntoDeck(decks[near[index]]);
    }
  }
  return floorMeters;
}

XMVECTOR XM_CALLCONV Arena::KeepClear(FXMVECTOR _feet) const noexcept
{
  // The boxes are passed in their order, each pushing on from where the one before left the character.
  // Reading only the boxes near where it started gives the same result as reading all, as long as it
  // was never pushed farther than those boxes were looked for (ADR-058). When it was, all are read.
  // The turned boxes follow in the same way, from where the boxes left it (ADR-062).
  const auto passed = [](FXMVECTOR _from, const auto& _all, std::span<const std::uint32_t> _near, std::size_t _count)
  {
    if (_count <= _near.size())
    {
      XMVECTOR feet = _from;
      bool stayedNear = true;
      for (std::size_t index = 0; index < _count && stayedNear; ++index)
      {
        feet = ClearOf(_all[_near[index]], feet);
        const XMVECTOR pushed = XMVectorSetY(XMVectorSubtract(feet, _from), 0.0f);
        stayedNear = XMVectorGetX(XMVector3LengthSq(pushed)) <= PUSH_SLACK_METERS * PUSH_SLACK_METERS;
      }
      if (stayedNear)
      {
        return feet;
      }
    }
    XMVECTOR feet = _from;
    for (const auto& solid : _all)
    {
      feet = ClearOf(solid, feet);
    }
    return feet;
  };

  constexpr float REACH_METERS = CHARACTER_RADIUS_METERS + PUSH_SLACK_METERS;
  std::array<std::uint32_t, MOST_BOXES_NEAR> near{};
  const std::size_t count = m_solids.BoxesNear(XMVectorGetX(_feet), XMVectorGetZ(_feet), REACH_METERS, near);
  XMVECTOR feet = passed(_feet, m_cover, near, count);

  const std::vector<TurnedBox>& turned = m_solids.TurnedBoxes();
  if (!turned.empty())
  {
    const XMVECTOR from = feet;
    const std::size_t turnedCount = m_solids.TurnedBoxesNear(XMVectorGetX(from), XMVectorGetZ(from), REACH_METERS, near);
    feet = passed(from, turned, near, turnedCount);
  }
  return KeepInside(feet);
}

XMVECTOR XM_CALLCONV Arena::KeepOutOfTheDeep(FXMVECTOR _from, FXMVECTOR _to) const noexcept
{
  const float toX = XMVectorGetX(_to);
  const float toZ = XMVectorGetZ(_to);
  const float fromX = XMVectorGetX(_from);
  const float fromZ = XMVectorGetZ(_from);
  if (!IsTooDeep(toX, toZ) || IsTooDeep(fromX, fromZ))
  {
    return _to;
  }
  // The part of the step along one axis, then along the other: one of them is along the shore more than into it.
  if (!IsTooDeep(toX, fromZ))
  {
    return XMVectorSetZ(_to, fromZ);
  }
  if (!IsTooDeep(fromX, toZ))
  {
    return XMVectorSetX(_to, fromX);
  }
  return XMVectorSetZ(XMVectorSetX(_to, fromX), fromZ);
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
  const std::optional<float> ground =
    m_facets.has_value() ? m_facets->RayMeters(_origin, _direction, _maxMeters) : m_ground.RayMeters(_origin, _direction, _maxMeters);
  const std::optional<float> solid = m_solids.RayMeters(_origin, _direction, ground.value_or(_maxMeters));
  return solid.has_value() ? solid : ground;
}

Arena MakeLandscapeArena(Heightfield _ground, std::span<const GroundPlace> _places, std::optional<FacetGround> _facets,
                         std::span<const PlacedPlant> _plants, std::vector<TurnedBox> _solids)
{
  // The kinds of site take turns over the pads, in the order of the file, which is the order the export
  // from Blender shows them in. Picking them from a seed comes with the orders.
  constexpr SiteKitKind KITS[] = {SiteKitKind::Relay, SiteKitKind::Depot, SiteKitKind::Outpost};

  std::vector<SitePlacement> pieces;
  // Pads and nests are numbered through, and the file lists every nest before the first pad.
  struct NumberedSite
  {
    std::uint32_t number = 0;
    Arena::SiteDesc site;
  };
  std::vector<NumberedSite> numbered;
  Arena::HubDesc hub;
  std::vector<Arena::GateDesc> gates;
  std::vector<Arena::FeedDesc> feeds;
  std::size_t pads = 0;
  for (const GroundPlace& place : _places)
  {
    // The export has checked that the ground under a marker is level as far as what stands there reaches.
    const float groundMeters =
      _facets.has_value() ? _facets->HeightMeters(place.xMeters, place.zMeters) : _ground.HeightMeters(place.xMeters, place.zMeters);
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
      const auto gate = std::ranges::find(placed, SitePieceKind::JumpGate, &SitePlacement::kind);
      if (gate != placed.end())
      {
        hub.gate = {.xMeters = gate->xMeters, .zMeters = gate->zMeters, .quarterTurns = gate->quarterTurns};
      }
    }
    else if (place.kind == "Pad")
    {
      const SiteKitKind kit = KITS[pads++ % std::size(KITS)];
      // Orders are to clear sites, so every pad is the enemy's.
      placed = PlaceKit(kit, SiteHolder::Apocrypha, place.xMeters, groundMeters, place.zMeters, place.quarterTurns);
      numbered.push_back(
        {.number = place.number, .site = {.kit = kit, .xMeters = place.xMeters, .padMeters = groundMeters, .zMeters = place.zMeters}});
    }
    else if (place.kind == "Nest" || place.kind == "Printer")
    {
      const SiteKitKind kit = place.kind == "Nest" ? SiteKitKind::Nest : SiteKitKind::Printer;
      // Misprints hold nothing: the site is nobody's.
      placed = PlaceKit(kit, SiteHolder::Nobody, place.xMeters, groundMeters, place.zMeters, place.quarterTurns);
      numbered.push_back(
        {.number = place.number, .site = {.kit = kit, .xMeters = place.xMeters, .padMeters = groundMeters, .zMeters = place.zMeters}});
    }
    else if (place.kind == "Station")
    {
      placed = PlaceKit(SiteKitKind::Station, SiteHolder::Apocrypha, place.xMeters, groundMeters, place.zMeters, place.quarterTurns);
      numbered.push_back(
        {.number = place.number,
         .site = {.kit = SiteKitKind::Station, .xMeters = place.xMeters, .padMeters = groundMeters, .zMeters = place.zMeters}});
    }
    else if (place.kind == "Generator")
    {
      placed = PlaceGenerator(place.xMeters, groundMeters, place.zMeters, place.quarterTurns);
      feeds.push_back({.xMeters = place.xMeters, .zMeters = place.zMeters});
    }
    else if (place.kind == "Gate")
    {
      placed = PlaceGate(place.xMeters, groundMeters, place.zMeters, place.quarterTurns);
      gates.push_back({.xMeters = place.xMeters, .zMeters = place.zMeters, .quarterTurns = place.quarterTurns});
    }
    else if (place.kind == "Feed")
    {
      // A feed is seen from all over its island, which a pylon is tall enough for.
      placed.push_back({.kind = SitePieceKind::Pylon,
                        .xMeters = place.xMeters,
                        .baseMeters = groundMeters,
                        .zMeters = place.zMeters,
                        .quarterTurns = place.quarterTurns,
                        .holder = SiteHolder::Nobody});
      feeds.push_back({.xMeters = place.xMeters, .zMeters = place.zMeters});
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

  std::ranges::stable_sort(numbered, {}, &NumberedSite::number);
  std::vector<Arena::SiteDesc> sites;
  sites.reserve(numbered.size());
  std::ranges::transform(numbered, std::back_inserter(sites), &NumberedSite::site);

  // A gate, a feed and a generator belong to the printer or station nearest to them, as the build has it.
  const auto islandNear = [&sites](float _xMeters, float _zMeters) -> Arena::SiteDesc*
  {
    Arena::SiteDesc* nearest = nullptr;
    float nearestMeters = 0.0f;
    for (Arena::SiteDesc& site : sites)
    {
      const float meters = std::hypot(site.xMeters - _xMeters, site.zMeters - _zMeters);
      if (IsOnIsland(site.kit) && (nearest == nullptr || meters < nearestMeters))
      {
        nearest = &site;
        nearestMeters = meters;
      }
    }
    return nearest;
  };
  for (const Arena::GateDesc& gate : gates)
  {
    if (Arena::SiteDesc* const island = islandNear(gate.xMeters, gate.zMeters))
    {
      island->gate = gate;
    }
  }
  for (const Arena::FeedDesc& feed : feeds)
  {
    if (Arena::SiteDesc* const island = islandNear(feed.xMeters, feed.zMeters); island != nullptr && island->feeds.size() < MOST_FEEDS)
    {
      island->feeds.push_back(feed);
    }
  }

  std::vector<Box> trunks;
  trunks.reserve(_plants.size());
  for (const PlacedPlant& plant : _plants)
  {
    if (IsTree(plant.kind))
    {
      trunks.push_back(TrunkOf(plant));
    }
  }
  Arena arena(std::move(_ground), std::move(trunks), std::move(_solids), {}, std::move(pieces));
  arena.SetPlants({_plants.begin(), _plants.end()});
  if (_facets.has_value())
  {
    arena.SetFacets(std::move(*_facets));
  }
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
constexpr std::wstring_view PACK_FILE = L"Landscape.pack";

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
  // The pack beside them holds the ground's facets (ADR-074). Land without one is its grid, as before; a pack
  // that cannot be read is no land at all, because what would be stood on is not what was built.
  std::optional<FacetGround> facets;
  std::vector<PlacedPlant> plants;
  std::vector<TurnedBox> solids;
  std::optional<float> seaMeters;
  std::vector<Fall> falls;
  std::vector<RiverPoint> river;
  SeaDepths seaDepths;
  RiverFacets riverFacets;
  std::vector<std::filesystem::path> files{_directory / GROUND_FILE, _directory / PLACES_FILE};
  std::error_code ignored;
  if (std::filesystem::is_regular_file(_directory / PACK_FILE, ignored))
  {
    std::optional<WorldPack> pack;
    if (LoadPack(_directory / PACK_FILE, pack) != PackFault::None || !pack.has_value())
    {
      return std::nullopt;
    }
    if (!pack->facets.empty())
    {
      facets.emplace(std::move(pack->facets));
    }
    plants = std::move(pack->plants);
    solids = std::move(pack->turnedBoxes);
    seaMeters = pack->seaMeters;
    falls = std::move(pack->falls);
    river = std::move(pack->river);
    seaDepths = std::move(pack->seaDepths);
    riverFacets = std::move(pack->riverFacets);
    // What the pack adds to the land is part of what both sides must have the same.
    if (facets.has_value() || !plants.empty() || !solids.empty() || seaMeters.has_value() || !falls.empty() || !river.empty() ||
        !seaDepths.IsEmpty() || !riverFacets.IsEmpty())
    {
      files.push_back(_directory / PACK_FILE);
    }
  }
  // The same files, read once more: what is hashed is what lies on the disk, not what was made of it.
  const std::optional<WorldHash> hash = HashFiles(files);
  if (!hash.has_value())
  {
    return std::nullopt;
  }
  Arena arena = MakeLandscapeArena(std::move(*ground), places, std::move(facets), plants, std::move(solids));
  arena.SetHash(*hash);
  if (seaMeters.has_value())
  {
    arena.SetSea(*seaMeters);
  }
  arena.SetFalls(std::move(falls));
  arena.SetRiver(std::move(river));
  arena.SetSeaDepthMap(std::move(seaDepths));
  arena.SetRiverSurface(std::move(riverFacets));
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
