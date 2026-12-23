#pragma once

#include <DirectXMath.h>

#include "Box.h"
#include "GroundFile.h"
#include "Heightfield.h"
#include "SiteKit.h"
#include "SitePiece.h"
#include "Solids.h"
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

  [[nodiscard]] const Heightfield& Ground() const noexcept
  {
    return m_ground;
  }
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

  /// A place a site stands on: which kit, and the middle of its level pad.
  struct SiteDesc
  {
    SiteKitKind kit = SiteKitKind::Relay;
    float xMeters = 0.0f;
    float padMeters = 0.0f; // the height of the pad
    float zMeters = 0.0f;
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
  std::vector<Box> m_cover;
  Solids m_solids; // the same boxes by where they stand, for a query that reads only what is near it (ADR-058)
  std::vector<SitePlacement> m_pieces;
  StartDesc m_start;
  std::vector<SiteDesc> m_sites;
  HubDesc m_hub;
};

/// A sculpted piece of land with what its markers say stands on it (ADR-033): the hub, a site on every
/// pad, and the fabricators in the wild. The player starts in the middle of the hub. `_places` names a
/// hub and at least one pad, or there is nowhere to take an order and nothing to take one for.
[[nodiscard]] Arena MakeLandscapeArena(Heightfield _ground, std::span<const GroundPlace> _places);

/// The arena of the `Landscape.ground` and `Landscape.places` in a directory, or nothing when the ground
/// is not there or is refused, or when the places name no hub or no pad.
[[nodiscard]] std::optional<Arena> LoadLandscapeArena(const std::filesystem::path& _directory);

/// The directory the landscape is in: `Assets/Landscape` under `_start` or under the nearest directory
/// above it that has one with a ground in it. Empty when none is found.
[[nodiscard]] std::filesystem::path FindLandscapeDirectory(const std::filesystem::path& _start);

} // namespace Game
