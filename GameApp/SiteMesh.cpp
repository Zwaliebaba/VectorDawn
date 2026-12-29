#include "pch.h"

#include "SiteMesh.h"

#include "ArenaMesh.h"
#include "Box.h"
#include "OrderGuide.h"
#include "SiteKit.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

using namespace DirectX;

namespace Game
{

namespace
{

using Neuron::MeshVertex;

constexpr std::wstring_view MODEL_DIRECTORY = L"Assets/Sites";
constexpr std::wstring_view MODEL_EXTENSION = L".cmo";
constexpr std::wstring_view FAR_LAND_FILE = L"FarLand.cmo";
constexpr std::wstring_view FALL_ROCK_FILE = L"FallRock.cmo";

[[nodiscard]] std::filesystem::path FileOf(SitePieceKind _kind)
{
  std::wstring file(NameOf(_kind));
  file += MODEL_EXTENSION;
  return file;
}

[[nodiscard]] std::uint8_t ByteOf(float _channel) noexcept
{
  return static_cast<std::uint8_t>(std::lround(std::clamp(_channel, 0.0f, 1.0f) * 255.0f));
}

// The material that says who holds a piece. Whatever else glows, a lamp or a screen, is nobody's.
constexpr std::wstring_view HOLDER_MATERIAL = L"Glow";
// The signal colors of Design/Art/Style/README.md, section 4: the red of the hostile soldiers' lights,
// and the misprints' white, which is weak.
constexpr std::uint32_t APOCRYPHA_LIGHT = Neuron::PackLight(255, 31, 20);
constexpr std::uint32_t MISPRINT_LIGHT = Neuron::PackLight(128, 130, 132);

// What the materials of Design/Art/Style/README.md, section 6, are made of. The rest is dull.
struct NamedSurface
{
  std::wstring_view material;
  Neuron::Surface surface;
};
constexpr std::array NAMED_SURFACES{NamedSurface{L"Rock", Neuron::Surface::Rock},       NamedSurface{L"Slab", Neuron::Surface::Plate},
                                    NamedSurface{L"SlabDeep", Neuron::Surface::Plate},  NamedSurface{L"SlabLight", Neuron::Surface::Plate},
                                    NamedSurface{L"Pavement", Neuron::Surface::Paving}, NamedSurface{L"Screen", Neuron::Surface::Glass},
                                    NamedSurface{L"WetRock", Neuron::Surface::Rock},    NamedSurface{L"DarkRock", Neuron::Surface::Rock}};

[[nodiscard]] Neuron::Surface SurfaceOf(std::wstring_view _material) noexcept
{
  const auto found = std::ranges::find(NAMED_SURFACES, _material, &NamedSurface::material);
  return found == NAMED_SURFACES.end() ? Neuron::Surface::Plain : found->surface;
}

// The color every vertex of a material carries. One that glows at all is shown as its glow.
[[nodiscard]] std::uint32_t ColorOf(const Neuron::CmoMaterial& _material, SiteHolder _holder) noexcept
{
  // The models are made in the Canon's green, so what the Canon holds is drawn as it was made.
  if (_holder != SiteHolder::Canon && std::wstring_view(_material.name) == HOLDER_MATERIAL)
  {
    return _holder == SiteHolder::Apocrypha ? APOCRYPHA_LIGHT : MISPRINT_LIGHT;
  }
  const bool glows = _material.emissive[0] > 0.0f || _material.emissive[1] > 0.0f || _material.emissive[2] > 0.0f;
  return glows ? Neuron::PackLight(ByteOf(_material.emissive[0]), ByteOf(_material.emissive[1]), ByteOf(_material.emissive[2]))
               : Neuron::PackColor(ByteOf(_material.diffuse[0]), ByteOf(_material.diffuse[1]), ByteOf(_material.diffuse[2]),
                                   SurfaceOf(_material.name));
}

// A material the file does not have is drawn in a color nobody would choose.
constexpr std::uint32_t MISSING_MATERIAL_COLOR = Neuron::PackColor(255, 0, 255);

void AppendModel(const Neuron::CmoMesh& _mesh, const SitePlacement& _piece, std::vector<MeshVertex>& _vertices)
{
  const XMMATRIX world = WorldOf(_piece);
  for (const Neuron::CmoSubMesh& part : _mesh.subMeshes)
  {
    // The reader has held every one of these numbers against what it indexes.
    const std::vector<std::uint16_t>& indices = _mesh.indexBuffers[part.indexBufferIndex];
    const std::vector<Neuron::CmoVertex>& corners = _mesh.vertexBuffers[part.vertexBufferIndex];
    const std::uint32_t color =
      part.materialIndex < _mesh.materials.size() ? ColorOf(_mesh.materials[part.materialIndex], _piece.holder) : MISSING_MATERIAL_COLOR;
    const std::size_t indexCount = static_cast<std::size_t>(part.triangleCount) * 3;
    for (std::size_t index = 0; index < indexCount; ++index)
    {
      const Neuron::CmoVertex& corner = corners[indices[part.startIndex + index]];
      MeshVertex& vertex = _vertices.emplace_back();
      XMStoreFloat3(&vertex.position, XMVector3Transform(XMLoadFloat3(&corner.position), world));
      // A turn and a move leave a normal its length.
      XMStoreFloat3(&vertex.normal, XMVector3TransformNormal(XMLoadFloat3(&corner.normal), world));
      vertex.colorSrgb = color;
    }
  }
}

// A model that was built where it stands: at the origin of the world, without a turn.
[[nodiscard]] std::vector<MeshVertex> MakeStandingVertices(const std::filesystem::path& _directory, std::wstring_view _file)
{
  std::vector<MeshVertex> vertices;
  Neuron::CmoModel model;
  if (_directory.empty() || Neuron::LoadCmo(_directory / _file, model) != Neuron::CmoFault::None || model.meshes.empty())
  {
    return vertices;
  }
  Neuron::MirrorX(model.meshes.front());
  AppendModel(model.meshes.front(), SitePlacement{}, vertices);
  return vertices;
}

} // namespace

SiteModels SiteModels::Load(const std::filesystem::path& _directory)
{
  SiteModels models;
  if (_directory.empty())
  {
    return models;
  }
  for (std::size_t kind = 0; kind < SITE_PIECE_KIND_COUNT; ++kind)
  {
    Neuron::CmoModel model;
    if (Neuron::LoadCmo(_directory / FileOf(static_cast<SitePieceKind>(kind)), model) != Neuron::CmoFault::None || model.meshes.empty())
    {
      continue;
    }
    // The files are right-handed and the world is not (ADR-007).
    Neuron::MirrorX(model.meshes.front());
    models.m_meshes[kind] = std::move(model.meshes.front());
  }
  return models;
}

const Neuron::CmoMesh* SiteModels::Find(SitePieceKind _kind) const noexcept
{
  const auto index = static_cast<std::size_t>(_kind);
  if (index >= m_meshes.size())
  {
    return nullptr;
  }
  const std::optional<Neuron::CmoMesh>& mesh = m_meshes[index];
  return mesh.has_value() ? &*mesh : nullptr;
}

std::filesystem::path FindSiteModelDirectory(const std::filesystem::path& _start)
{
  std::error_code ignored;
  std::filesystem::path at = std::filesystem::absolute(_start, ignored);
  while (!at.empty())
  {
    const std::filesystem::path candidate = at / MODEL_DIRECTORY;
    if (std::filesystem::is_directory(candidate, ignored))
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

std::vector<MeshVertex> MakeSiteVertices(const SiteModels& _models, std::span<const SitePlacement> _pieces)
{
  std::vector<MeshVertex> vertices;
  std::vector<Box> blocks;
  for (const SitePlacement& piece : _pieces)
  {
    if (const Neuron::CmoMesh* const mesh = _models.Find(piece.kind); mesh != nullptr)
    {
      AppendModel(*mesh, piece, vertices);
      continue;
    }
    blocks.clear();
    AppendSolids(piece, blocks);
    const std::vector<MeshVertex> boxes = MakeCoverVertices(blocks);
    vertices.insert(vertices.end(), boxes.begin(), boxes.end());
  }
  return vertices;
}

std::vector<MeshVertex> MakeLoosePieceVertices(const SiteModels& _models, SitePieceKind _kind)
{
  if (_models.Find(_kind) == nullptr)
  {
    return {};
  }
  const SitePlacement piece{.kind = _kind};
  return MakeSiteVertices(_models, {&piece, 1});
}

std::vector<Neuron::MeshCopy> MakeJumpFieldCopies(const Arena& _arena, const OrderBoard& _board)
{
  std::vector<Neuron::MeshCopy> copies;
  const auto add = [&](const Arena::GateDesc& _gate)
  {
    copies.push_back(
      {.placeMeters = {_gate.xMeters, _arena.GroundMeters(_gate.xMeters, _gate.zMeters) + JUMP_FIELD_UP_METERS, _gate.zMeters},
       .turnRadians = static_cast<float>(_gate.quarterTurns) * DirectX::XM_PIDIV2});
  };
  for (const Arena::SiteDesc& site : _arena.Sites())
  {
    if (site.gate.has_value() && IsWayBackOpen(_board, site.kit))
    {
      add(*site.gate);
    }
  }
  if (HasGate(_arena) && _arena.Hub().gate.has_value() && _board.gateTrips > 0 && _board.stage == OrderStage::None)
  {
    add(*_arena.Hub().gate);
  }
  return copies;
}

std::vector<Neuron::MeshCopy> MakeGeneratorCoreCopies(const Arena& _arena, const OrderBoard& _board, double _seconds)
{
  // Once around in four seconds.
  constexpr double SECONDS_AROUND = 4.0;
  std::vector<Neuron::MeshCopy> copies;
  if (_board.stage == OrderStage::None || _board.active.kind != OrderKind::Restart || _board.active.site >= _arena.Sites().size())
  {
    return copies;
  }
  const float turnRadians = static_cast<float>(std::fmod(_seconds / SECONDS_AROUND, 1.0)) * DirectX::XM_2PI;
  const std::vector<Arena::FeedDesc>& feeds = _arena.Sites()[_board.active.site].feeds;
  for (std::size_t index = 0; index < feeds.size(); ++index)
  {
    if ((_board.feedsDone >> index & 1U) != 0)
    {
      const Arena::FeedDesc& feed = feeds[index];
      copies.push_back(
        {.placeMeters = {feed.xMeters, _arena.GroundMeters(feed.xMeters, feed.zMeters) + GENERATOR_CORE_UP_METERS, feed.zMeters},
         .turnRadians = turnRadians});
    }
  }
  return copies;
}

std::vector<SitePlacement> StillPiecesOf(std::span<const SitePlacement> _pieces)
{
  std::vector<SitePlacement> still;
  still.reserve(_pieces.size());
  std::ranges::copy_if(_pieces, std::back_inserter(still), [](const SitePlacement& _piece) { return _piece.kind != SitePieceKind::Case; });
  return still;
}

std::vector<Neuron::MeshCopy> MakeCaseCopies(const Arena& _arena, const OrderBoard& _board, const DirectX::XMFLOAT3& _ownFeet,
                                             float _yawRadians)
{
  const bool isOut =
    _board.stage == OrderStage::Out && _board.active.kind == OrderKind::Recover && _board.active.site < _arena.Sites().size();
  const bool wasMoved = isOut && (_board.caseState == CaseState::Carried || _board.caseState == CaseState::Down);
  std::vector<Neuron::MeshCopy> copies;
  for (const SitePlacement& piece : _arena.Pieces())
  {
    if (piece.kind != SitePieceKind::Case)
    {
      continue;
    }
    // The case of the order is the one on its pad.
    const bool isTheOrders = wasMoved && std::hypot(piece.xMeters - _arena.Sites()[_board.active.site].xMeters,
                                                    piece.zMeters - _arena.Sites()[_board.active.site].zMeters) <= SITE_PAD_RADIUS_METERS;
    if (!isTheOrders)
    {
      copies.push_back({.placeMeters = {piece.xMeters, piece.baseMeters, piece.zMeters},
                        .turnRadians = static_cast<float>(piece.quarterTurns) * DirectX::XM_PIDIV2});
    }
  }
  if (wasMoved && _board.caseState == CaseState::Carried)
  {
    // Held across the body: there is no clip for carrying yet, so it floats before the chest.
    copies.push_back({.placeMeters = {_ownFeet.x + std::sin(_yawRadians) * CASE_HELD_AHEAD_METERS, _ownFeet.y + CASE_HELD_UP_METERS,
                                      _ownFeet.z + std::cos(_yawRadians) * CASE_HELD_AHEAD_METERS},
                      .turnRadians = _yawRadians});
  }
  else if (wasMoved)
  {
    copies.push_back(
      {.placeMeters = {_board.caseXMeters, _arena.GroundMeters(_board.caseXMeters, _board.caseZMeters), _board.caseZMeters}});
  }
  return copies;
}

const SitePlacement* FindOrderCase(const Arena& _arena, const OrderBoard& _board) noexcept
{
  if (_board.stage != OrderStage::Out || _board.active.kind != OrderKind::Recover || _board.active.site >= _arena.Sites().size())
  {
    return nullptr;
  }
  // The case of the order is the one on its pad.
  const Arena::SiteDesc& site = _arena.Sites()[_board.active.site];
  for (const SitePlacement& piece : _arena.Pieces())
  {
    if (piece.kind == SitePieceKind::Case &&
        std::hypot(piece.xMeters - site.xMeters, piece.zMeters - site.zMeters) <= SITE_PAD_RADIUS_METERS)
    {
      return &piece;
    }
  }
  return nullptr;
}

std::vector<Neuron::MeshCopy> MakeOtherCaseCopies(const Arena& _arena, const OrderBoard& _board)
{
  const SitePlacement* const orders = FindOrderCase(_arena, _board);
  std::vector<Neuron::MeshCopy> copies;
  for (const SitePlacement& piece : _arena.Pieces())
  {
    if (piece.kind == SitePieceKind::Case && &piece != orders)
    {
      copies.push_back({.placeMeters = {piece.xMeters, piece.baseMeters, piece.zMeters},
                        .turnRadians = static_cast<float>(piece.quarterTurns) * DirectX::XM_PIDIV2});
    }
  }
  return copies;
}

std::size_t MostCaseCopies(const Arena& _arena) noexcept
{
  return static_cast<std::size_t>(std::ranges::count(_arena.Pieces(), SitePieceKind::Case, &SitePlacement::kind));
}

std::size_t MostLooseCopies(const Arena& _arena) noexcept
{
  std::size_t gates = _arena.Hub().gate.has_value() ? 1 : 0;
  std::size_t feeds = 0;
  for (const Arena::SiteDesc& site : _arena.Sites())
  {
    gates += site.gate.has_value() ? 1 : 0;
    feeds = std::max(feeds, site.feeds.size());
  }
  return std::max(gates, feeds);
}

std::vector<MeshVertex> MakeFarLandVertices(const std::filesystem::path& _directory)
{
  return MakeStandingVertices(_directory, FAR_LAND_FILE);
}

std::vector<MeshVertex> MakeFallRockVertices(const std::filesystem::path& _directory)
{
  return MakeStandingVertices(_directory, FALL_ROCK_FILE);
}

std::vector<MeshVertex> MakePlantVertices(const std::filesystem::path& _directory, PlantKind _kind)
{
  std::wstring file(PLANT_MODEL_NAMES.at(std::to_underlying(_kind)));
  file += MODEL_EXTENSION;
  return MakeStandingVertices(_directory, file);
}

std::vector<Neuron::MeshCopy> MakePlantCopies(std::span<const PlacedPlant> _plants, PlantKind _kind)
{
  std::vector<Neuron::MeshCopy> copies;
  copies.reserve(_plants.size());
  for (const PlacedPlant& plant : _plants)
  {
    if (plant.kind == _kind)
    {
      copies.push_back({.placeMeters = plant.placeMeters, .scale = plant.scale, .turnRadians = plant.turnRadians});
    }
  }
  return copies;
}

} // namespace Game
