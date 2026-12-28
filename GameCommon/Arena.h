#pragma once

#include <DirectXMath.h>

#include "Box.h"
#include "Fall.h"
#include "GroundFile.h"
#include "FacetGround.h"
#include "Heightfield.h"
#include "Plant.h"
#include "RiverFacets.h"
#include "Sea.h"
#include "SiteKit.h"
#include "SitePiece.h"
#include "Solids.h"
#include "Tuning.h"
#include "WorldHash.h"

#include <filesystem>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace Game
{

/// Everything that does not move: the ground and what stands on it.
class Arena
{
public:
  /// The blocks of `_pieces` are added to `_cover` (ADR-030). The land the game is played on has no other cover.
  Arena(Heightfield _ground, std::vector<Box> _cover, std::vector<SitePlacement> _pieces = {});
  /// The same with what is no box along the axes (ADR-062): turned boxes, which stop people and shots as
  /// boxes do, and triangles, which stop shots and are stood on where they are no steeper than the ground may be.
  Arena(Heightfield _ground, std::vector<Box> _cover, std::vector<TurnedBox> _turnedCover, std::vector<SolidTriangle> _decks,
        std::vector<SitePlacement> _pieces = {});

  /// The ground as a grid of heights. When the ground has facets, this is derived from them (ADR-074): path
  /// finding and the map read it, and nothing stands on it.
  [[nodiscard]] const Heightfield& Ground() const noexcept
  {
    return m_ground;
  }
  /// The facets the ground is made of, when it was given any: what is drawn, stood on and shot at (ADR-074).
  [[nodiscard]] const std::optional<FacetGround>& Facets() const noexcept
  {
    return m_facets;
  }
  /// Makes the ground these facets, and the grid the heights they have at its samples.
  void SetFacets(FacetGround _facets);
  /// The height of the ground under a point: of its facets when it has any, and of the grid when not.
  [[nodiscard]] float GroundMeters(float _xMeters, float _zMeters) const noexcept;
  /// How the ground under a point rises, as `Heightfield::SlopeAt` has it, of the same surface as `GroundMeters`.
  [[nodiscard]] DirectX::XMFLOAT2 GroundSlopeAt(float _xMeters, float _zMeters) const noexcept;
  /// Every box that stops people and shots.
  [[nodiscard]] const std::vector<Box>& Cover() const noexcept
  {
    return m_cover;
  }
  /// Every turned box that stops people and shots.
  [[nodiscard]] const std::vector<TurnedBox>& TurnedCover() const noexcept
  {
    return m_solids.TurnedBoxes();
  }
  /// Every triangle that stops shots, and is stood on where it is level enough.
  [[nodiscard]] const std::vector<SolidTriangle>& Decks() const noexcept
  {
    return m_solids.Triangles();
  }
  /// What grows here (ADR-080). The trunks of its trees are among the cover.
  [[nodiscard]] const std::vector<PlacedPlant>& Plants() const noexcept
  {
    return m_plants;
  }
  /// How high the sea stands, where the land has one (ADR-082).
  [[nodiscard]] std::optional<float> SeaMeters() const noexcept
  {
    return m_seaMeters;
  }
  void SetSea(float _seaMeters) noexcept
  {
    m_seaMeters = _seaMeters;
  }

  /// Whether the sea is deeper at a place than anybody wades: nobody swims (06-open-world.md, section 6).
  [[nodiscard]] bool IsTooDeep(float _xMeters, float _zMeters) const noexcept
  {
    return m_seaMeters.has_value() && GroundMeters(_xMeters, _zMeters) < *m_seaMeters - DEEPEST_WADE_METERS;
  }

  /// Where a step from `_from` to `_to` ends when the sea may be in its way: at `_to`, or as far along the
  /// shore as the step goes without getting into water too deep to wade, or at `_from`. Whoever stands in
  /// deep water already goes where they like, so that nobody is ever held in it. The height is that of `_to`.
  [[nodiscard]] DirectX::XMVECTOR XM_CALLCONV KeepOutOfTheDeep(DirectX::FXMVECTOR _from, DirectX::FXMVECTOR _to) const noexcept;

  /// How deep the sea is on a grid of places (ADR-107), for what draws it. What stops anybody is the ground itself.
  [[nodiscard]] const SeaDepths& SeaDepthMap() const noexcept
  {
    return m_seaDepths;
  }
  void SetSeaDepthMap(SeaDepths _sea) noexcept
  {
    m_seaDepths = std::move(_sea);
  }

  /// The falls of water (ADR-084), for what draws them.
  [[nodiscard]] const std::vector<Fall>& Falls() const noexcept
  {
    return m_falls;
  }
  void SetFalls(std::vector<Fall> _falls) noexcept
  {
    m_falls = std::move(_falls);
  }

  /// The facets of the river and how the water runs through them (ADR-106), for what draws it. They stop nobody.
  [[nodiscard]] const RiverFacets& RiverSurface() const noexcept
  {
    return m_riverFacets;
  }
  void SetRiverSurface(RiverFacets _river) noexcept
  {
    m_riverFacets = std::move(_river);
  }

  /// The middle of the river, downstream (ADR-086).
  [[nodiscard]] const std::vector<RiverPoint>& River() const noexcept
  {
    return m_river;
  }
  void SetRiver(std::vector<RiverPoint> _river) noexcept
  {
    m_river = std::move(_river);
  }

  void SetPlants(std::vector<PlacedPlant> _plants) noexcept
  {
    m_plants = std::move(_plants);
  }
  /// The buildings, walls and props that stand here.
  [[nodiscard]] const std::vector<SitePlacement>& Pieces() const noexcept
  {
    return m_pieces;
  }

  /// Where a player first stands: the middle of the field until it is said.
  struct StartDesc
  {
    float xMeters = 0.0f;
    float zMeters = 0.0f;
  };
  [[nodiscard]] const StartDesc& Start() const noexcept
  {
    return m_start;
  }
  void SetStart(const StartDesc& _start) noexcept
  {
    m_start = _start;
  }

  /// A jump gate: the middle of the way through, and which way its front faces.
  struct GateDesc
  {
    float xMeters = 0.0f;
    float zMeters = 0.0f;
    std::uint8_t quarterTurns = 0;
  };
  /// The end of a line that feeds a printer, or a generator that feeds a gate.
  struct FeedDesc
  {
    float xMeters = 0.0f;
    float zMeters = 0.0f;
  };

  /// A place a site stands on: which kit, and the middle of its level pad.
  struct SiteDesc
  {
    SiteKitKind kit = SiteKitKind::Relay;
    float xMeters = 0.0f;
    float padMeters = 0.0f; // the height of the pad
    float zMeters = 0.0f;
    // Of a site on an island only (ADR-094): the gate that is the one way there and back, and the lines that feed
    // its printer or the generators that feed the gate (ADR-096).
    std::optional<GateDesc> gate;
    std::vector<FeedDesc> feeds;
  };
  /// The sites orders can be for, in the order the land names them.
  [[nodiscard]] const std::vector<SiteDesc>& Sites() const noexcept
  {
    return m_sites;
  }
  void SetSites(std::vector<SiteDesc> _sites) noexcept
  {
    m_sites = std::move(_sites);
  }

  /// The hub: its middle, and the middle of the terminal orders are taken at.
  struct HubDesc
  {
    float xMeters = 0.0f;
    float zMeters = 0.0f;
    float terminalXMeters = 0.0f;
    float terminalZMeters = 0.0f;
    std::optional<GateDesc> gate; // the hub's jump gate
  };
  [[nodiscard]] const HubDesc& Hub() const noexcept
  {
    return m_hub;
  }
  void SetHub(const HubDesc& _hub) noexcept
  {
    m_hub = _hub;
  }

  /// What a character with its feet at `_feet` stands on: the ground, or the top of a box or the deck
  /// it is over and can step onto. A deck more than a step above its feet is a roof over it and no floor.
  [[nodiscard]] float XM_CALLCONV FloorMeters(DirectX::FXMVECTOR _feet) const noexcept;

  /// Push a character out of the boxes it cannot step onto, and keep it inside the field.
  [[nodiscard]] DirectX::XMVECTOR XM_CALLCONV KeepClear(DirectX::FXMVECTOR _feet) const noexcept;

  /// Keep a point inside the field, at whatever height, and do nothing about the boxes.
  [[nodiscard]] DirectX::XMVECTOR XM_CALLCONV KeepInside(DirectX::FXMVECTOR _feet) const noexcept;

  /// The distance along a ray to the ground or to cover, if either is within `_maxMeters`.
  /// `_direction` has length one.
  [[nodiscard]] std::optional<float> XM_CALLCONV RayMeters(DirectX::FXMVECTOR _origin, DirectX::FXMVECTOR _direction,
                                                           float _maxMeters) const noexcept;

  /// The hash of the files this was read from, which a client says at the hello (ADR-063). An arena
  /// that was made and not read has the hash of nothing.
  [[nodiscard]] WorldHash Hash() const noexcept
  {
    return m_hash;
  }
  void SetHash(WorldHash _hash) noexcept
  {
    m_hash = _hash;
  }

private:
  WorldHash m_hash = NO_WORLD_HASH;
  Heightfield m_ground;
  std::optional<FacetGround> m_facets;
  std::vector<Box> m_cover;
  std::vector<PlacedPlant> m_plants;
  std::optional<float> m_seaMeters;
  std::vector<Fall> m_falls;
  std::vector<RiverPoint> m_river;
  SeaDepths m_seaDepths;
  RiverFacets m_riverFacets;
  Solids m_solids; // the same boxes by where they stand, for a query that reads only what is near it (ADR-058)
  std::vector<SitePlacement> m_pieces;
  StartDesc m_start;
  std::vector<SiteDesc> m_sites;
  HubDesc m_hub;
};

/// A sculpted piece of land with what its markers say stands on it (ADR-033): the hub, a site on every
/// pad, and the fabricators in the wild. The player starts in the middle of the hub. `_places` names a
/// hub and at least one pad, or there is nowhere to take an order and nothing to take one for.
/// With `_facets` the ground is those (ADR-074), and `_ground` says only where the grid derived from them has its samples.
/// `_plants` grow on it (ADR-080): the trunk of every tree among them stops people and shots.
/// `_solids` stand on it as well (ADR-105): the rock at the near fall, which is a model and not ground.
[[nodiscard]] Arena MakeLandscapeArena(Heightfield _ground, std::span<const GroundPlace> _places,
                                       std::optional<FacetGround> _facets = std::nullopt, std::span<const PlacedPlant> _plants = {},
                                       std::vector<TurnedBox> _solids = {});

/// The arena of the `Landscape.ground` and `Landscape.places` in a directory, or nothing when the ground
/// is not there or is refused, or when the places name no hub or no pad.
/// When a `Landscape.pack` lies beside them, its facets are the ground (ADR-074) and its plants grow on it
/// (ADR-080), its turned boxes stand on it (ADR-105), and a pack that is refused is nothing as well.
[[nodiscard]] std::optional<Arena> LoadLandscapeArena(const std::filesystem::path& _directory);

/// The directory the landscape is in: `Assets/Landscape` under `_start` or under the nearest directory
/// above it that has one with a ground in it. Empty when none is found.
[[nodiscard]] std::filesystem::path FindLandscapeDirectory(const std::filesystem::path& _start);

} // namespace Game
