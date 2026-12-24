#pragma once

#include "Arena.h"
#include "CmoModel.h"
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

/// The field that stands in a jump gate that is open (ADR-094), with its middle at the origin. Empty without its model.
[[nodiscard]] std::vector<Neuron::MeshVertex> MakeJumpFieldVertices(const SiteModels& _models);

/// Where that field stands now: in the hub's gate while it is open to the player, and in that of each island always,
/// because the way back is never shut. None on land whose gate leads nowhere.
[[nodiscard]] std::vector<Neuron::MeshCopy> MakeJumpFieldCopies(const Arena& _arena, bool _isHubOpen);

/// The land that is only looked at (ADR-040): `FarLand.cmo` of `_directory`, at the origin of the world
/// without a turn, as the same kind of triangles. Empty when the file is not there or is refused.
[[nodiscard]] std::vector<Neuron::MeshVertex> MakeFarLandVertices(const std::filesystem::path& _directory);

/// The river and the fall it comes down (ADR-053): `River.cmo` of `_directory`, read and placed as the
/// far land is. It stops nothing. Empty when the file is not there or is refused.
[[nodiscard]] std::vector<Neuron::MeshVertex> MakeRiverVertices(const std::filesystem::path& _directory);

/// One plant's model (ADR-080) in its own space, as the same kind of triangles: its foot at the origin and
/// +Y up. Empty when its file is not in `_directory` or is refused.
[[nodiscard]] std::vector<Neuron::MeshVertex> MakePlantVertices(const std::filesystem::path& _directory, PlantKind _kind);

/// Where the plants of one kind stand, as the copies their model is drawn in (ADR-078).
[[nodiscard]] std::vector<Neuron::MeshCopy> MakePlantCopies(std::span<const PlacedPlant> _plants, PlantKind _kind);

} // namespace Game
