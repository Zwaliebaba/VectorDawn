#pragma once

#include "Arena.h"
#include "CmoModel.h"
#include "Order.h"
#include "MeshCopy.h"
#include "MeshVertex.h"
#include "Plant.h"
#include "SitePiece.h"

#include <array>
#include <filesystem>
#include <optional>
#include <span>
#include <vector>

namespace Game
{

/// The models of the site pieces, read from deployed Assets/Sites and turned into the world's axes (ADR-030).
class SiteModels
{
public:
  /// Read every model that is there. A kind whose file is missing or refused has no model, and is
  /// drawn as its blocks. An empty `_directory` reads nothing.
  [[nodiscard]] static SiteModels Load(const std::filesystem::path& _directory);

  /// The model of a kind, or null.
  [[nodiscard]] const Neuron::CmoMesh* Find(SitePieceKind _kind) const noexcept;

private:
  std::array<std::optional<Neuron::CmoMesh>, SITE_PIECE_KIND_COUNT> m_meshes;
};

/// The directory the site models are in: `Assets/Sites` under `_start` or under the nearest directory
/// above it that has one. Empty when none is found.
[[nodiscard]] std::filesystem::path FindSiteModelDirectory(const std::filesystem::path& _start);

/// Everything that stands in the world as one list of triangles in the world's space, three vertices to
/// a triangle, clockwise seen from the front. A face takes the color of its material, and a material
/// that glows becomes a light of its own. The material named Glow takes the color of who holds the piece (ADR-046). A piece without a model is drawn as the blocks that stop a shot.
[[nodiscard]] std::vector<Neuron::MeshVertex> MakeSiteVertices(const SiteModels& _models, std::span<const SitePlacement> _pieces);

/// A piece that comes and goes with the orders, such as the field of a gate, with its own origin at the world's. Empty
/// without its model.
[[nodiscard]] std::vector<Neuron::MeshVertex> MakeLoosePieceVertices(const SiteModels& _models, SitePieceKind _kind);

/// Where the field of a jump gate stands now: in the hub's gate while it is open to the player (ADR-094), and in that of
/// each island while it leads back. None on land whose gate leads nowhere.
[[nodiscard]] std::vector<Neuron::MeshCopy> MakeJumpFieldCopies(const Arena& _arena, const OrderBoard& _board);

/// Where the cores stand in the generators that run (ADR-096), turned as they are after this time.
[[nodiscard]] std::vector<Neuron::MeshCopy> MakeGeneratorCoreCopies(const Arena& _arena, const OrderBoard& _board, double _seconds);

/// The pieces that never move: all of them but the cases, which a Recover order takes from where they lie (ADR-097).
[[nodiscard]] std::vector<SitePlacement> StillPiecesOf(std::span<const SitePlacement> _pieces);

/// How far before the feet of whoever carries a case it is held, and how far over the ground.
inline constexpr float CASE_HELD_AHEAD_METERS = 0.55f;
inline constexpr float CASE_HELD_UP_METERS = 0.95f;

/// Where the cases are now (ADR-097): each where its kit laid it, but for the one a Recover order is out for once it
/// was lifted. That one is before whoever carries it, who stands at `_ownFeet` and faces `_yawRadians`, or lies where
/// it was put down. It is what is drawn without a model of the soldier, whose back would hold it (ADR-108).
[[nodiscard]] std::vector<Neuron::MeshCopy> MakeCaseCopies(const Arena& _arena, const OrderBoard& _board, const DirectX::XMFLOAT3& _ownFeet,
                                                           float _yawRadians);

/// The case a Recover order is out for as its site has it, wherever it is by now, or null while no such order is out.
[[nodiscard]] const SitePlacement* FindOrderCase(const Arena& _arena, const OrderBoard& _board) noexcept;

/// Every case but the one a Recover order is out for: that one is `CaseHarness`'s to draw (ADR-108).
[[nodiscard]] std::vector<Neuron::MeshCopy> MakeOtherCaseCopies(const Arena& _arena, const OrderBoard& _board);

/// The most copies of a case there can be: one for each that lies on the land.
[[nodiscard]] std::size_t MostCaseCopies(const Arena& _arena) noexcept;

/// The most copies of either there can be: one for each gate or generator of the land.
[[nodiscard]] std::size_t MostLooseCopies(const Arena& _arena) noexcept;

/// The land that is only looked at (ADR-040): `FarLand.cmo` of `_directory`, at the origin of the world
/// without a turn, as the same kind of triangles. Empty when the file is not there or is refused.
[[nodiscard]] std::vector<Neuron::MeshVertex> MakeFarLandVertices(const std::filesystem::path& _directory);

/// The rock that the near fall comes down between (ADR-105): `FallRock.cmo` of `_directory`, read and placed as the far
/// land is. What of it stops people and shots is in the pack. Empty when the file is not there or is refused.
[[nodiscard]] std::vector<Neuron::MeshVertex> MakeFallRockVertices(const std::filesystem::path& _directory);

/// One plant's model (ADR-080) in its own space, as the same kind of triangles: its foot at the origin and
/// +Y up. Empty when its file is not in `_directory` or is refused.
[[nodiscard]] std::vector<Neuron::MeshVertex> MakePlantVertices(const std::filesystem::path& _directory, PlantKind _kind);

/// Where the plants of one kind stand, as the copies their model is drawn in (ADR-078).
[[nodiscard]] std::vector<Neuron::MeshCopy> MakePlantCopies(std::span<const PlacedPlant> _plants, PlantKind _kind);

} // namespace Game
