#include "pch.h"

#include "Arena.h"
#include "SiteMesh.h"
#include "TestRig.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

using namespace DirectX;
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

namespace
{

constexpr Game::SitePieceKind SOLID_KINDS[] = {
  Game::SitePieceKind::LowWall,    Game::SitePieceKind::HighBlock, Game::SitePieceKind::GuardHut,  Game::SitePieceKind::LightTower,
  Game::SitePieceKind::RelayHouse, Game::SitePieceKind::DepotHall, Game::SitePieceKind::Fabricator};

/// The real site models, read once from Assets/Sites.
[[nodiscard]] const Game::SiteModels& TestSiteModels()
{
  static const Game::SiteModels MODELS = Game::SiteModels::Load(Game::FindSiteModelDirectory(FindGameAssetRoot()));
  return MODELS;
}

} // namespace

TEST_CLASS(SiteMeshTests)
{
public:
  TEST_METHOD(EveryPieceHasAModel)
  {
    for (std::size_t kind = 0; kind < Game::SITE_PIECE_KIND_COUNT; ++kind)
    {
      Assert::IsNotNull(TestSiteModels().Find(static_cast<Game::SitePieceKind>(kind)));
    }
  }

  TEST_METHOD(AModelFillsTheBlockThatStopsAShot)
  {
    // Below head height a building is upright, and what is seen there is what a shot is tested against:
    // the model reaches every side of its lowest block and does not reach past it.
    constexpr float SLACK_METERS = 0.15f;
    for (const Game::SitePieceKind kind : SOLID_KINDS)
    {
      const Game::SiteSolid& foot = Game::SolidsOf(kind).front();
      const Game::SitePlacement piece{.kind = kind};
      const std::vector<Neuron::MeshVertex> vertices = Game::MakeSiteVertices(TestSiteModels(), std::span(&piece, 1));
      Assert::IsFalse(vertices.empty());
      float minX = 0.0f;
      float maxX = 0.0f;
      float minZ = 0.0f;
      float maxZ = 0.0f;
      for (const Neuron::MeshVertex& vertex : vertices)
      {
        if (vertex.position.y > foot.toMeters)
        {
          continue;
        }
        minX = std::min(minX, vertex.position.x);
        maxX = std::max(maxX, vertex.position.x);
        minZ = std::min(minZ, vertex.position.z);
        maxZ = std::max(maxZ, vertex.position.z);
      }
      Assert::AreEqual(-foot.widthMeters * 0.5f, minX, SLACK_METERS);
      Assert::AreEqual(foot.widthMeters * 0.5f, maxX, SLACK_METERS);
      Assert::AreEqual(-foot.depthMeters * 0.5f, minZ, SLACK_METERS);
      Assert::AreEqual(foot.depthMeters * 0.5f, maxZ, SLACK_METERS);
    }
  }

  TEST_METHOD(AModelIsMirroredTheWayItsBlocksAre)
  {
    // The fabricator's stack is the one thing in the kits that is not the same on both sides. Its model
    // and its block have to put it on the same one.
    const Game::SitePlacement fabricator{.kind = Game::SitePieceKind::Fabricator};
    const std::vector<Neuron::MeshVertex> vertices = Game::MakeSiteVertices(TestSiteModels(), std::span(&fabricator, 1));
    std::vector<Game::Box> blocks;
    Game::AppendSolids(fabricator, blocks);
    const Game::Box& stack = blocks.back();
    std::size_t above = 0;
    for (const Neuron::MeshVertex& vertex : vertices)
    {
      // Between the roof and the top of the block there is nothing but the stack.
      if (vertex.position.y > stack.min.y + 0.05f && vertex.position.y <= stack.max.y)
      {
        ++above;
        Assert::IsTrue(vertex.position.x > stack.min.x - 0.15f && vertex.position.x < stack.max.x + 0.15f);
        Assert::IsTrue(vertex.position.z > stack.min.z - 0.15f && vertex.position.z < stack.max.z + 0.15f);
      }
    }
    Assert::IsTrue(above > 0);
  }

  TEST_METHOD(TrianglesFaceTheWayTheirNormalsSay)
  {
    // Clockwise seen from the front, as the pipeline culls, at every turn. A model that was mirrored or
    // turned wrongly has every triangle inside out. One stray triangle in a model is the model's own
    // flaw, which the export from Blender is the place to catch, so one in five hundred is let through.
    for (std::size_t kind = 0; kind < Game::SITE_PIECE_KIND_COUNT; ++kind)
    {
      for (std::uint8_t turns = 0; turns < 4; ++turns)
      {
        const Game::SitePlacement piece{
          .kind = static_cast<Game::SitePieceKind>(kind), .xMeters = 7.0f, .baseMeters = 1.0f, .zMeters = -3.0f, .quarterTurns = turns};
        const std::vector<Neuron::MeshVertex> vertices = Game::MakeSiteVertices(TestSiteModels(), std::span(&piece, 1));
        Assert::IsTrue(!vertices.empty() && vertices.size() % 3 == 0);
        std::size_t insideOut = 0;
        for (std::size_t first = 0; first < vertices.size(); first += 3)
        {
          const XMVECTOR one = XMLoadFloat3(&vertices[first].position);
          const XMVECTOR facing = XMVector3Cross(XMVectorSubtract(XMLoadFloat3(&vertices[first + 1].position), one),
                                                 XMVectorSubtract(XMLoadFloat3(&vertices[first + 2].position), one));
          if (XMVectorGetX(XMVector3Length(facing)) < 1.0e-7f)
          {
            continue; // a sliver has no side
          }
          const XMVECTOR normal = XMLoadFloat3(&vertices[first].normal);
          Assert::AreEqual(1.0f, XMVectorGetX(XMVector3Length(normal)), 1.0e-3f);
          insideOut += XMVectorGetX(XMVector3Dot(facing, normal)) > 0.0f ? 0 : 1;
        }
        Assert::IsTrue(insideOut * 500 <= vertices.size() / 3);
      }
    }
  }

  TEST_METHOD(APieceStandsWhereItIsPlaced)
  {
    const Game::SitePlacement wall{
      .kind = Game::SitePieceKind::LowWall, .xMeters = 50.0f, .baseMeters = 4.0f, .zMeters = 20.0f, .quarterTurns = 1};
    const std::vector<Neuron::MeshVertex> vertices = Game::MakeSiteVertices(TestSiteModels(), std::span(&wall, 1));
    std::vector<Game::Box> blocks;
    Game::AppendSolids(wall, blocks);
    for (const Neuron::MeshVertex& vertex : vertices)
    {
      Assert::IsTrue(vertex.position.x >= blocks[0].min.x - 0.01f && vertex.position.x <= blocks[0].max.x + 0.01f);
      Assert::IsTrue(vertex.position.y >= blocks[0].min.y - 0.01f && vertex.position.y <= blocks[0].max.y + 0.01f);
      Assert::IsTrue(vertex.position.z >= blocks[0].min.z - 0.01f && vertex.position.z <= blocks[0].max.z + 0.01f);
    }
  }

  TEST_METHOD(WhatGlowsIsALightOfItsOwn)
  {
    // The emblem is all glow, and a low wall has none. The top byte is zero for a light, and says what anything else is made of.
    const Game::SitePlacement emblem{.kind = Game::SitePieceKind::Emblem};
    for (const Neuron::MeshVertex& vertex : Game::MakeSiteVertices(TestSiteModels(), std::span(&emblem, 1)))
    {
      Assert::IsTrue((vertex.colorSrgb >> 24U) == 0U);
      Assert::IsTrue((vertex.colorSrgb & 0x00FFFFFFU) != 0U);
    }
    const Game::SitePlacement wall{.kind = Game::SitePieceKind::LowWall};
    for (const Neuron::MeshVertex& vertex : Game::MakeSiteVertices(TestSiteModels(), std::span(&wall, 1)))
    {
      Assert::IsTrue((vertex.colorSrgb >> 24U) == 0xFFU - static_cast<std::uint32_t>(Neuron::Surface::Plate));
    }
  }

  TEST_METHOD(WhatShowsAHolderTakesTheHoldersColorAndNothingElseDoes)
  {
    const auto drawn = [](Game::SiteHolder _holder)
    {
      const Game::SitePlacement hut{.kind = Game::SitePieceKind::GuardHut, .holder = _holder};
      return Game::MakeSiteVertices(TestSiteModels(), std::span(&hut, 1));
    };
    const std::vector<Neuron::MeshVertex> canon = drawn(Game::SiteHolder::Canon);
    const std::vector<Neuron::MeshVertex> apocrypha = drawn(Game::SiteHolder::Apocrypha);
    const std::vector<Neuron::MeshVertex> nobody = drawn(Game::SiteHolder::Nobody);
    Assert::IsTrue(canon.size() == apocrypha.size() && canon.size() == nobody.size());
    constexpr std::uint32_t CANON_LIGHT = Neuron::PackLight(140, 255, 31);
    std::size_t strips = 0;
    std::size_t lamps = 0;
    for (std::size_t index = 0; index < canon.size(); ++index)
    {
      if (canon[index].colorSrgb == CANON_LIGHT)
      {
        ++strips;
        // Red, with next to no green or blue, and a gray that is the same in all three to a hair.
        const std::uint32_t red = apocrypha[index].colorSrgb;
        Assert::IsTrue((red & 0xFFU) == 0xFFU && ((red >> 8U) & 0xFFU) < 0x30U && ((red >> 16U) & 0xFFU) < 0x30U);
        Assert::IsTrue((nobody[index].colorSrgb & 0xFFU) > 0x60U && ((nobody[index].colorSrgb >> 16U) & 0xFFU) > 0x60U);
        Assert::IsTrue((red >> 24U) == 0U && (nobody[index].colorSrgb >> 24U) == 0U);
        continue;
      }
      // The walls, and the lamps too: amber says that people are inside and not whose they are.
      lamps += (canon[index].colorSrgb >> 24U) == 0U ? 1 : 0;
      Assert::IsTrue(canon[index].colorSrgb == apocrypha[index].colorSrgb && canon[index].colorSrgb == nobody[index].colorSrgb);
    }
    Assert::IsTrue(strips > 0 && lamps > 0);
  }

  TEST_METHOD(APieceWithoutAModelIsDrawnAsItsBlocks)
  {
    const Game::SiteModels none = Game::SiteModels::Load({});
    const Game::SitePlacement pieces[] = {{.kind = Game::SitePieceKind::LightTower}, {.kind = Game::SitePieceKind::Case}};
    // Four blocks of six faces, two triangles a face; the case stops nothing and shows nothing.
    Assert::IsTrue(Game::MakeSiteVertices(none, pieces).size() == std::size_t{4} * 36);
  }

  TEST_METHOD(TheFarLandIsReadAndLeavesTheGroundFree)
  {
    const std::vector<Neuron::MeshVertex> vertices = Game::MakeFarLandVertices(Game::FindSiteModelDirectory(FindGameAssetRoot()));
    Assert::IsTrue(vertices.size() >= std::size_t{3} * 10000);
    // The material named Rock: the land itself, without the sea, the far falls and the capital.
    constexpr std::uint32_t ROCK_COLOR = Neuron::PackColor(143, 140, 136, Neuron::Surface::Rock);
    Assert::AreEqual(std::size_t{0}, vertices.size() % 3);
    for (const Neuron::MeshVertex& vertex : vertices)
    {
      // Around the two kilometers that are walked on and not over them, and out to the sea's end at six kilometers.
      // Only the sea lies under all of it, and a far fall may come down on land that is walked on.
      const float fromMiddleMeters = std::max(std::abs(vertex.position.x), std::abs(vertex.position.z));
      Assert::IsTrue(fromMiddleMeters >= 1000.0f - 0.01f || vertex.colorSrgb != ROCK_COLOR);
      Assert::IsTrue(fromMiddleMeters <= 6000.0f + 0.01f);
    }
  }

  TEST_METHOD(TheFarLandMeetsTheEdgeOfTheGround)
  {
    // It is built to the ground's edge and has to be built again when the edge is changed: a gap here
    // is a far land older than the ground. The ground is the one that is drawn, its facets (ADR-074).
    const std::optional<Game::Arena> land = Game::LoadLandscapeArena(Game::FindLandscapeDirectory(FindGameAssetRoot()));
    if (!land.has_value())
    {
      Assert::Fail(L"The landscape is not deployed.");
      return;
    }
    constexpr std::uint32_t ROCK_COLOR = Neuron::PackColor(143, 140, 136, Neuron::Surface::Rock);
    std::size_t onTheEdge = 0;
    for (const Neuron::MeshVertex& vertex : Game::MakeFarLandVertices(Game::FindSiteModelDirectory(FindGameAssetRoot())))
    {
      if (std::max(std::abs(vertex.position.x), std::abs(vertex.position.z)) <= 1000.0f + 0.01f && vertex.colorSrgb == ROCK_COLOR)
      {
        ++onTheEdge;
        Assert::AreEqual(land->GroundMeters(vertex.position.x, vertex.position.z), vertex.position.y, 0.02f);
      }
    }
    // Every corner the facets have on all four sides, 44 m apart, at the least.
    Assert::IsTrue(onTheEdge >= std::size_t{4} * 45);
  }

  TEST_METHOD(EveryPlantHasAModelThatStandsOnItsFootAndACopyWhereItGrows)
  {
    const std::optional<Game::Arena> land = Game::LoadLandscapeArena(Game::FindLandscapeDirectory(FindGameAssetRoot()));
    if (!land.has_value())
    {
      Assert::Fail(L"The landscape is not deployed.");
      return;
    }
    std::size_t copiesInAll = 0;
    for (std::size_t number = 0; number < Game::PLANT_KIND_COUNT; ++number)
    {
      const auto kind = static_cast<Game::PlantKind>(number);
      const std::vector<Neuron::MeshVertex> vertices = Game::MakePlantVertices(Game::FindSiteModelDirectory(FindGameAssetRoot()), kind);
      Assert::IsFalse(vertices.empty(), L"A plant has no model among the deployed ones.");
      Assert::AreEqual(std::size_t{0}, vertices.size() % 3);
      float lowest = vertices.front().position.y;
      float highest = lowest;
      float widest = 0.0f;
      for (const Neuron::MeshVertex& vertex : vertices)
      {
        lowest = std::min(lowest, vertex.position.y);
        highest = std::max(highest, vertex.position.y);
        widest = std::max(widest, std::hypot(vertex.position.x, vertex.position.z));
      }
      // Its foot is at its origin, a little in the ground so that no gap shows on a slope.
      Assert::IsTrue(lowest <= 0.0f && lowest >= -0.6f);
      // A tree, near or far, is taller than a soldier by far and a tuft of grass stays under 0.3 m (style guide, section 9).
      const bool tree = Game::IsTree(kind) || Game::IsFarTree(kind);
      Assert::IsTrue(tree ? highest > 5.0f && highest < 15.5f : highest <= 0.3f);
      Assert::IsTrue(widest < (tree ? 6.6f : 1.0f));

      const std::vector<Neuron::MeshCopy> copies = Game::MakePlantCopies(land->Plants(), kind);
      copiesInAll += copies.size();
      // The far woods have many copies and stand beyond the ground that anything is asked of.
      Assert::IsTrue(!Game::IsFarTree(kind) || copies.size() > 1000);
      for (const Neuron::MeshCopy& copy : copies)
      {
        if (!Game::IsFarTree(kind))
        {
          Assert::AreEqual(land->GroundMeters(copy.placeMeters.x, copy.placeMeters.z), copy.placeMeters.y, 0.02f);
        }
      }
    }
    Assert::AreEqual(land->Plants().size(), copiesInAll);
    Assert::IsTrue(copiesInAll > 0);
  }

  TEST_METHOD(WithoutItsFileThereIsNoFarLand)
  {
    Assert::IsTrue(Game::MakeFarLandVertices({}).empty());
    Assert::IsTrue(Game::MakeFarLandVertices(FindGameAssetRoot() / L"Assets" / L"Models").empty());
  }

  TEST_METHOD(TheRiverLiesInItsBed)
  {
    // The water is built into the bed that was cut in the ground: a river that stands above the ground,
    // or in it from end to end, is older than the ground or mirrored the wrong way.
    const std::optional<Game::Arena> land = Game::LoadLandscapeArena(Game::FindLandscapeDirectory(FindGameAssetRoot()));
    if (!land.has_value())
    {
      Assert::Fail(L"The landscape is not deployed.");
      return;
    }
    // The material named River: still water, without the fall and its foam.
    constexpr std::uint32_t WATER_COLOR = Neuron::PackColor(74, 116, 136, Neuron::Surface::Water);
    constexpr float DEEPEST_METERS = 0.4f;
    const std::vector<Neuron::MeshVertex> vertices = Game::MakeRiverVertices(Game::FindSiteModelDirectory(FindGameAssetRoot()));
    Assert::IsFalse(vertices.empty());
    Assert::AreEqual(std::size_t{0}, vertices.size() % 3);
    std::size_t wet = 0;
    for (std::size_t first = 0; first < vertices.size(); first += 3)
    {
      XMFLOAT3 middle{};
      for (std::size_t corner = first; corner < first + 3; ++corner)
      {
        const XMFLOAT3& at = vertices[corner].position;
        // Inside the 512 meters that are walked on; the far land has a fall of its own.
        Assert::IsTrue(std::max(std::abs(at.x), std::abs(at.z)) <= 256.0f + 0.01f);
        middle = XMFLOAT3(middle.x + at.x / 3.0f, middle.y + at.y / 3.0f, middle.z + at.z / 3.0f);
      }
      if (vertices[first].colorSrgb != WATER_COLOR)
      {
        continue;
      }
      const float deepMeters = middle.y - land->Ground().HeightMeters(middle.x, middle.z);
      Assert::IsTrue(deepMeters <= DEEPEST_METERS);
      wet += deepMeters > 0.0f ? 1 : 0;
    }
    Assert::IsTrue(wet >= 100);
  }

  TEST_METHOD(TheRockAtTheFallStopsShotsWhereItIsSeen)
  {
    // The rock is drawn from a model and stopped at by the pack's boxes, and the two are made in one go (ADR-105).
    const std::optional<Game::Arena> land = Game::LoadLandscapeArena(Game::FindLandscapeDirectory(FindGameAssetRoot()));
    const std::vector<Neuron::MeshVertex> vertices = Game::MakeFallRockVertices(Game::FindSiteModelDirectory(FindGameAssetRoot()));
    if (!land.has_value() || vertices.empty())
    {
      Assert::Fail(L"The landscape or its rock is not deployed.");
      return;
    }
    Assert::IsTrue(land->TurnedCover().size() > 100);
    for (const Game::TurnedBox& box : land->TurnedCover())
    {
      // Some corner of the model stands over the box's middle, no farther off than a column is wide, and at its top.
      const bool isSeen =
        std::ranges::any_of(vertices,
                            [&box](const Neuron::MeshVertex& _vertex)
                            {
                              return std::hypot(_vertex.position.x - box.centerMeters.x, _vertex.position.z - box.centerMeters.z) < 0.05f &&
                                     std::abs(_vertex.position.y - box.centerMeters.y - box.halfMeters.y) < 0.05f;
                            });
      Assert::IsTrue(isSeen);
    }
    Assert::IsTrue(Game::MakeFallRockVertices({}).empty());
  }

  TEST_METHOD(WithoutItsFileThereIsNoRiver)
  {
    Assert::IsTrue(Game::MakeRiverVertices({}).empty());
    Assert::IsTrue(Game::MakeRiverVertices(FindGameAssetRoot() / L"Assets" / L"Models").empty());
  }

  TEST_METHOD(TheFieldStandsInAGateWhileItLeadsSomewhere)
  {
    const auto land = [](const char* _places)
    {
      return Game::MakeLandscapeArena(Game::Heightfield::Flat({.cellsX = 200, .cellsZ = 200, .spacingMeters = 2.0f}, 0.0f),
                                      Game::ParsePlaces(_places));
    };
    const Game::Arena arena = land("Hub 60 60 0\nPrinter.001 300 300 1\nGate.001 300 238 1\nFeed.001 240 320 0\n");
    Game::OrderBoard board;
    const std::vector<Neuron::MeshCopy> shut = Game::MakeJumpFieldCopies(arena, board);
    Assert::IsTrue(shut.size() == 1);
    Assert::AreEqual(300.0f, shut[0].placeMeters.x, 1.0e-4f);
    Assert::AreEqual(Game::JUMP_FIELD_UP_METERS, shut[0].placeMeters.y, 1.0e-4f);
    Assert::AreEqual(DirectX::XM_PIDIV2, shut[0].turnRadians, 1.0e-4f);
    board.gateTrips = 1;
    Assert::IsTrue(Game::MakeJumpFieldCopies(arena, board).size() == 2);
    board.stage = Game::OrderStage::Out;
    Assert::IsTrue(Game::MakeJumpFieldCopies(arena, board).size() == 1);
    // A gate that leads nowhere is never open.
    board.stage = Game::OrderStage::None;
    Assert::IsTrue(Game::MakeJumpFieldCopies(land("Hub 60 60 0\nPad.001 300 300 1\n"), board).empty());

    // The gate of a station is dead for as long as its order is out.
    const Game::Arena station = land("Hub 60 60 0\nStation.001 300 300 1\nGate.001 300 238 1\nGenerator.001 240 320 0\n");
    board.active = {.kind = Game::OrderKind::Restart, .site = 0, .strength = 3};
    board.stage = Game::OrderStage::Out;
    Assert::IsTrue(Game::MakeJumpFieldCopies(station, board).empty());
    board.stage = Game::OrderStage::Homeward;
    Assert::IsTrue(Game::MakeJumpFieldCopies(station, board).size() == 1);
  }

  TEST_METHOD(ACoreTurnsInEachGeneratorThatRuns)
  {
    const Game::Arena arena = Game::MakeLandscapeArena(
      Game::Heightfield::Flat({.cellsX = 200, .cellsZ = 200, .spacingMeters = 2.0f}, 0.0f),
      Game::ParsePlaces("Hub 60 60 0\nStation.001 300 300 0\nGate.001 300 238 0\nGenerator.001 240 320 0\nGenerator.002 360 320 0\n"));
    Game::OrderBoard board;
    board.stage = Game::OrderStage::Out;
    board.active = {.kind = Game::OrderKind::Restart, .site = 0, .strength = 3};
    Assert::IsTrue(Game::MakeGeneratorCoreCopies(arena, board, 1.0).empty());
    board.feedsDone = 2;
    const std::vector<Neuron::MeshCopy> cores = Game::MakeGeneratorCoreCopies(arena, board, 1.0);
    Assert::IsTrue(cores.size() == 1);
    Assert::AreEqual(360.0f, cores[0].placeMeters.x, 1.0e-4f);
    Assert::AreEqual(Game::GENERATOR_CORE_UP_METERS, cores[0].placeMeters.y, 1.0e-4f);
    Assert::IsTrue(std::abs(cores[0].turnRadians - Game::MakeGeneratorCoreCopies(arena, board, 1.5)[0].turnRadians) > 0.1f);
    Assert::IsTrue(Game::MostLooseCopies(arena) == 2);
    // A feed that is cut has no core.
    board.active.kind = Game::OrderKind::Shutdown;
    Assert::IsTrue(Game::MakeGeneratorCoreCopies(arena, board, 1.0).empty());
  }

  TEST_METHOD(EveryCaseLiesAtItsSiteButTheOneThatWasLifted)
  {
    const Game::Arena arena = Game::MakeLandscapeArena(Game::Heightfield::Flat({.cellsX = 200, .cellsZ = 200, .spacingMeters = 2.0f}, 0.0f),
                                                       Game::ParsePlaces("Hub 60 60 0\nPad.001 300 60 0\nPad.002 60 300 1\n"));
    // What stands still has no case among it, and nothing else is missing.
    const std::vector<Game::SitePlacement> still = Game::StillPiecesOf(arena.Pieces());
    Assert::IsTrue(Game::MostCaseCopies(arena) == 2);
    Assert::IsTrue(still.size() + 2 == arena.Pieces().size());
    Assert::IsTrue(std::ranges::none_of(still, [](const Game::SitePlacement& _piece) { return _piece.kind == Game::SitePieceKind::Case; }));

    const DirectX::XMFLOAT3 feet{200.0f, 0.0f, 80.0f};
    Game::OrderBoard board;
    const std::vector<Neuron::MeshCopy> lying = Game::MakeCaseCopies(arena, board, feet, 0.0f);
    Assert::IsTrue(lying.size() == 2);
    // Each where its kit laid it, turned as its site is.
    Assert::IsTrue(std::hypot(lying[0].placeMeters.x - 300.0f, lying[0].placeMeters.z - 60.0f) < Game::SITE_PAD_RADIUS_METERS);
    Assert::IsTrue(std::hypot(lying[1].placeMeters.x - 60.0f, lying[1].placeMeters.z - 300.0f) < Game::SITE_PAD_RADIUS_METERS);
    Assert::AreEqual(DirectX::XM_PIDIV2, lying[1].turnRadians, 1.0e-4f);

    // A Recover order whose case nobody has touched changes nothing.
    board.stage = Game::OrderStage::Out;
    board.active = {.kind = Game::OrderKind::Recover, .site = 0, .strength = 1};
    board.caseState = Game::CaseState::AtSite;
    board.caseXMeters = lying[0].placeMeters.x;
    board.caseZMeters = lying[0].placeMeters.z;
    const std::vector<Neuron::MeshCopy> untouched = Game::MakeCaseCopies(arena, board, feet, 0.0f);
    Assert::IsTrue(untouched.size() == 2);
    Assert::AreEqual(lying[0].placeMeters.x, untouched[0].placeMeters.x, 0.0f);

    // Carried: gone from its site, and before whoever carries it, the way it faces.
    board.caseState = Game::CaseState::Carried;
    const std::vector<Neuron::MeshCopy> carried = Game::MakeCaseCopies(arena, board, feet, DirectX::XM_PIDIV2);
    Assert::IsTrue(carried.size() == 2);
    Assert::AreEqual(60.0f, carried[0].placeMeters.x, Game::SITE_PAD_RADIUS_METERS);
    Assert::AreEqual(200.0f + Game::CASE_HELD_AHEAD_METERS, carried[1].placeMeters.x, 1.0e-4f);
    Assert::AreEqual(Game::CASE_HELD_UP_METERS, carried[1].placeMeters.y, 1.0e-4f);
    Assert::AreEqual(80.0f, carried[1].placeMeters.z, 1.0e-4f);
    Assert::AreEqual(DirectX::XM_PIDIV2, carried[1].turnRadians, 1.0e-4f);

    // Put down: on the ground where the board says.
    board.caseState = Game::CaseState::Down;
    board.caseXMeters = 210.0f;
    board.caseZMeters = 90.0f;
    const std::vector<Neuron::MeshCopy> down = Game::MakeCaseCopies(arena, board, feet, 0.0f);
    Assert::IsTrue(down.size() == 2);
    Assert::AreEqual(210.0f, down[1].placeMeters.x, 1.0e-4f);
    Assert::AreEqual(0.0f, down[1].placeMeters.y, 1.0e-4f);
    Assert::AreEqual(90.0f, down[1].placeMeters.z, 1.0e-4f);
  }
};

} // namespace GameAppTests
