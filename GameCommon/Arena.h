#pragma once

#include <DirectXMath.h>

#include "Box.h"
#include "GroundFile.h"
#include "Heightfield.h"
#include "SiteKit.h"
#include "SitePiece.h"

#include <cstddef>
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
  /// `_cover` is boxes that are nothing but boxes. The blocks of `_pieces` are added to it (ADR-030).
  Arena(Heightfield _ground, std::vector<Box> _cover, std::vector<SitePlacement> _pieces = {});

  [[nodiscard]] const Heightfield& Ground() const noexcept
  {
    return m_ground;
  }
  /// Every box that stops people and shots.
  [[nodiscard]] const std::vector<Box>& Cover() const noexcept
  {
    return m_cover;
  }
  /// The boxes that are no part of a piece: they are drawn as boxes, and a piece is drawn as its model.
  [[nodiscard]] std::span<const Box> LooseCover() const noexcept
  {
    return std::span<const Box>(m_cover).first(m_looseCoverCount);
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
  /// The sites orders can be for, in the order the land names them. None on ground that has no pads.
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
  /// Nothing on ground that has no hub: there are no orders there.
  [[nodiscard]] const std::optional<HubDesc>& Hub() const noexcept
  {
    return m_hub;
  }
  void SetHub(const HubDesc& _hub) noexcept
  {
    m_hub = _hub;
  }

  /// What a character with its feet at `_feet` stands on: the ground, or the top of a box it is over
  /// and can step onto.
  [[nodiscard]] float XM_CALLCONV FloorMeters(DirectX::FXMVECTOR _feet) const noexcept;

  /// Push a character out of the boxes it cannot step onto, and keep it inside the field.
  [[nodiscard]] DirectX::XMVECTOR XM_CALLCONV KeepClear(DirectX::FXMVECTOR _feet) const noexcept;

  /// Keep a point inside the field, at whatever height, and do nothing about the boxes.
  [[nodiscard]] DirectX::XMVECTOR XM_CALLCONV KeepInside(DirectX::FXMVECTOR _feet) const noexcept;

  /// The distance along a ray to the ground or to cover, if either is within `_maxMeters`.
  /// `_direction` has length one.
  [[nodiscard]] std::optional<float> XM_CALLCONV RayMeters(DirectX::FXMVECTOR _origin, DirectX::FXMVECTOR _direction,
                                                           float _maxMeters) const noexcept;

private:
  Heightfield m_ground;
  std::vector<Box> m_cover; // the loose boxes first, then the blocks of the pieces
  std::vector<SitePlacement> m_pieces;
  std::size_t m_looseCoverCount = 0;
  StartDesc m_start;
  std::vector<SiteDesc> m_sites;
  std::optional<HubDesc> m_hub;
};

/// The one chunk of Tessel the MVP is fought on: about 250 meters across, rolling, with boxes as cover
/// around the middle and an outpost on a level pad to the north of them (ADR-030).
/// It is computed, not loaded, so the server and the client cannot hold different ground (ADR-008).
[[nodiscard]] Arena MakeMvpArena();

/// A sculpted piece of land with what its markers say stands on it (ADR-033): the hub, a site on every
/// pad, and the fabricators in the wild. The player starts in the middle of the hub.
[[nodiscard]] Arena MakeLandscapeArena(Heightfield _ground, std::span<const GroundPlace> _places);

/// The arena of the `Landscape.ground` and `Landscape.places` in a directory, or nothing when the ground
/// is not there or is refused.
[[nodiscard]] std::optional<Arena> LoadLandscapeArena(const std::filesystem::path& _directory);

/// The directory the landscape is in: `Assets/Landscape` under `_start` or under the nearest directory
/// above it that has one with a ground in it. Empty when none is found.
[[nodiscard]] std::filesystem::path FindLandscapeDirectory(const std::filesystem::path& _start);

} // namespace Game
