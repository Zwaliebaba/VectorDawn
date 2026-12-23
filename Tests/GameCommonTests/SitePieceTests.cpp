#include "pch.h"

#include "Arena.h"
#include "SiteKit.h"
#include "SitePiece.h"
#include "Tuning.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

using namespace DirectX;
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameCommonTests
{

namespace
{

constexpr Game::SiteKitKind KITS[] = {Game::SiteKitKind::Relay, Game::SiteKitKind::Depot, Game::SiteKitKind::Outpost};

// The level gap between two boxes, zero when one is over the other.
[[nodiscard]] float GapMeters(const Game::Box& _a, const Game::Box& _b)
{
  const float alongX = std::max({_b.min.x - _a.max.x, _a.min.x - _b.max.x, 0.0f});
  const float alongZ = std::max({_b.min.z - _a.max.z, _a.min.z - _b.max.z, 0.0f});
  return std::hypot(alongX, alongZ);
}

} // namespace

TEST_CLASS(SitePieceTests)
{
public:
  TEST_METHOD(APieceThatIsNotTurnedStandsAsItsSizesSay)
  {
    std::vector<Game::Box> boxes;
    Game::AppendSolids({.kind = Game::SitePieceKind::LowWall, .xMeters = 10.0f, .baseMeters = 2.0f, .zMeters = 30.0f}, boxes);
    Assert::IsTrue(boxes.size() == 1);
    Assert::AreEqual(7.0f, boxes[0].min.x, 1.0e-5f);
    Assert::AreEqual(13.0f, boxes[0].max.x, 1.0e-5f);
    Assert::AreEqual(29.4f, boxes[0].min.z, 1.0e-5f);
    Assert::AreEqual(30.6f, boxes[0].max.z, 1.0e-5f);
    Assert::AreEqual(3.2f, boxes[0].max.y, 1.0e-5f);
    // It reaches into the ground, as its model does.
    Assert::AreEqual(1.5f, boxes[0].min.y, 1.0e-5f);
  }

  TEST_METHOD(AQuarterTurnSwapsWidthAndDepthAndStaysOnTheAxes)
  {
    std::vector<Game::Box> boxes;
    Game::AppendSolids({.kind = Game::SitePieceKind::LowWall, .xMeters = 10.0f, .zMeters = 30.0f, .quarterTurns = 1}, boxes);
    Assert::AreEqual(9.4f, boxes[0].min.x, 1.0e-5f);
    Assert::AreEqual(10.6f, boxes[0].max.x, 1.0e-5f);
    Assert::AreEqual(27.0f, boxes[0].min.z, 1.0e-5f);
    Assert::AreEqual(33.0f, boxes[0].max.z, 1.0e-5f);
  }

  TEST_METHOD(TheFrontOfAPieceTurnsToTheRight)
  {
    // A point a meter in front of a piece, after each quarter turn: north, east, south, west.
    const float expected[4][2] = {{0.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, -1.0f}, {-1.0f, 0.0f}};
    for (std::uint8_t turns = 0; turns < 4; ++turns)
    {
      const XMVECTOR front = XMVector3Transform(XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), Game::WorldOf({.quarterTurns = turns}));
      Assert::AreEqual(expected[turns][0], XMVectorGetX(front), 1.0e-6f);
      Assert::AreEqual(expected[turns][1], XMVectorGetZ(front), 1.0e-6f);
    }
  }

  TEST_METHOD(ABlockThatIsOffTheMiddleTurnsWithItsPiece)
  {
    // The fabricator's stack stands to the left of its middle for someone it faces.
    std::vector<Game::Box> boxes;
    Game::AppendSolids({.kind = Game::SitePieceKind::Fabricator}, boxes);
    Assert::IsTrue(boxes.size() == 3);
    Assert::AreEqual(-3.5f, boxes[2].min.x, 1.0e-5f);
    Assert::AreEqual(-1.5f, boxes[2].max.x, 1.0e-5f);
    Assert::AreEqual(4.4f, boxes[2].min.y, 1.0e-5f);

    boxes.clear();
    Game::AppendSolids({.kind = Game::SitePieceKind::Fabricator, .quarterTurns = 1}, boxes);
    Assert::AreEqual(1.5f, boxes[2].min.z, 1.0e-5f);
    Assert::AreEqual(3.5f, boxes[2].max.z, 1.0e-5f);
    Assert::AreEqual(-2.55f, boxes[2].min.x, 1.0e-5f);
  }

  TEST_METHOD(APropStopsNothing)
  {
    Assert::IsTrue(Game::SolidsOf(Game::SitePieceKind::Case).empty());
    Assert::IsTrue(Game::SolidsOf(Game::SitePieceKind::Emblem).empty());
    Assert::IsTrue(Game::SolidsOf(Game::SitePieceKind::EmblemBroken).empty());
    Assert::IsTrue(Game::SolidsOf(Game::SitePieceKind::Lamp).empty());
  }

  TEST_METHOD(EveryKitFitsItsPadAndLeavesItsWaysOpen)
  {
    // What Design/Art/Landscape/tools/kits.py checks of the same layouts: nothing reaches off the pad, and
    // two people pass between any two pieces.
    constexpr float WAY_METERS = 2.5f;
    for (const Game::SiteKitKind kit : KITS)
    {
      std::vector<Game::Box> feet;
      for (const Game::SiteKitPiece& piece : Game::PiecesOf(kit))
      {
        std::vector<Game::Box> boxes;
        Game::AppendSolids({.kind = piece.kind, .xMeters = piece.xMeters, .zMeters = piece.zMeters, .quarterTurns = piece.quarterTurns},
                           boxes);
        Assert::IsFalse(boxes.empty());
        // The block on the ground is the widest of a piece.
        const Game::Box& foot = boxes.front();
        for (const float xMeters : {foot.min.x, foot.max.x})
        {
          for (const float zMeters : {foot.min.z, foot.max.z})
          {
            Assert::IsTrue(std::hypot(xMeters, zMeters) <= Game::SITE_PAD_RADIUS_METERS);
          }
        }
        for (const Game::Box& other : feet)
        {
          Assert::IsTrue(GapMeters(foot, other) >= WAY_METERS);
        }
        feet.push_back(foot);
      }
    }
  }

  TEST_METHOD(TheHubFitsItsLevelGroundAndLeavesItsWaysOpen)
  {
    constexpr float WAY_METERS = 2.5f;
    std::vector<Game::Box> feet;
    for (const Game::SiteKitPiece& piece : Game::HubPieces())
    {
      std::vector<Game::Box> boxes;
      Game::AppendSolids({.kind = piece.kind, .xMeters = piece.xMeters, .zMeters = piece.zMeters, .quarterTurns = piece.quarterTurns},
                         boxes);
      Assert::IsFalse(boxes.empty());
      const Game::Box& foot = boxes.front();
      for (const float xMeters : {foot.min.x, foot.max.x})
      {
        for (const float zMeters : {foot.min.z, foot.max.z})
        {
          Assert::IsTrue(std::hypot(xMeters, zMeters) <= Game::HUB_RADIUS_METERS);
        }
      }
      for (const Game::Box& other : feet)
      {
        Assert::IsTrue(GapMeters(foot, other) >= WAY_METERS);
      }
      feet.push_back(foot);
    }
  }

  TEST_METHOD(TheHubHasLampsThatStandClearOfItsBuildings)
  {
    const std::vector<Game::SitePlacement> hub = Game::PlaceHub(0.0f, 0.0f, 0.0f);
    std::vector<Game::Box> blocks;
    for (const Game::SitePlacement& piece : hub)
    {
      Assert::IsTrue(piece.holder == Game::SiteHolder::Canon);
      Game::AppendSolids(piece, blocks);
    }
    std::size_t lamps = 0;
    for (const Game::SitePlacement& piece : hub)
    {
      if (piece.kind != Game::SitePieceKind::Lamp)
      {
        continue;
      }
      ++lamps;
      Assert::IsTrue(std::hypot(piece.xMeters, piece.zMeters) < Game::HUB_RADIUS_METERS);
      const Game::Box middle{.min = {piece.xMeters, 0.0f, piece.zMeters}, .max = {piece.xMeters, 0.5f, piece.zMeters}};
      for (const Game::Box& block : blocks)
      {
        // Half a lamp is 0.35 meters, and the rest keeps its light off the face of a wall.
        Assert::IsTrue(GapMeters(middle, block) >= 0.9f);
      }
    }
    Assert::IsTrue(lamps == 25);
    // The tower of the hub carries the Canon's emblem, as a site's tower carries its holder's.
    Assert::IsTrue(std::ranges::count(hub, Game::SitePieceKind::Emblem, &Game::SitePlacement::kind) == 4);
  }

  TEST_METHOD(APlacedKitHasItsCaseAndAnEmblemOnEachSideOfItsTower)
  {
    const std::vector<Game::SitePlacement> placed =
      Game::PlaceKit(Game::SiteKitKind::Outpost, Game::SiteHolder::Apocrypha, 100.0f, 3.0f, 200.0f);
    Assert::IsTrue(placed.size() == Game::PiecesOf(Game::SiteKitKind::Outpost).size() + 5);

    std::size_t emblems = 0;
    for (const Game::SitePlacement& piece : placed)
    {
      Assert::IsTrue(piece.holder == Game::SiteHolder::Apocrypha);
      // The enemy's emblem is the broken one.
      Assert::IsTrue(piece.kind != Game::SitePieceKind::Emblem);
      if (piece.kind == Game::SitePieceKind::EmblemBroken)
      {
        ++emblems;
        // On the face of the tower's foot, which is two meters from its middle, and off the ground.
        Assert::AreEqual(2.0f, std::hypot(piece.xMeters - 100.0f, piece.zMeters - 200.0f), 1.0e-4f);
        Assert::AreEqual(3.8f, piece.baseMeters, 1.0e-5f);
      }
    }
    Assert::IsTrue(emblems == 4);
    Assert::IsTrue(std::ranges::count(Game::PlaceKit(Game::SiteKitKind::Outpost, Game::SiteHolder::Canon, 100.0f, 3.0f, 200.0f),
                                      Game::SitePieceKind::Emblem, &Game::SitePlacement::kind) == 4);
    Assert::IsTrue(placed.back().kind == Game::SitePieceKind::Case);
    Assert::AreEqual(95.0f, placed.back().xMeters, 1.0e-5f);
    Assert::AreEqual(203.0f, placed.back().zMeters, 1.0e-5f);
  }

  TEST_METHOD(TheMvpArenaHasAnOutpostOnLevelGround)
  {
    const Game::Arena arena = Game::MakeMvpArena();
    Assert::IsFalse(arena.Pieces().empty());
    Assert::IsTrue(arena.LooseCover().size() == 16);

    std::vector<Game::Box> blocks;
    for (const Game::SitePlacement& piece : arena.Pieces())
    {
      Game::AppendSolids(piece, blocks);
    }
    Assert::IsTrue(arena.Cover().size() == arena.LooseCover().size() + blocks.size());

    // The tower stands in the middle of the pad.
    const Game::SitePlacement& tower = arena.Pieces().front();
    Assert::IsTrue(tower.kind == Game::SitePieceKind::LightTower);
    constexpr int REACH_METERS = static_cast<int>(Game::SITE_PAD_RADIUS_METERS) - 2;
    for (int stepZ = -REACH_METERS; stepZ <= REACH_METERS; ++stepZ)
    {
      for (int stepX = -REACH_METERS; stepX <= REACH_METERS; ++stepX)
      {
        const auto xMeters = static_cast<float>(stepX);
        const auto zMeters = static_cast<float>(stepZ);
        if (std::hypot(xMeters, zMeters) <= static_cast<float>(REACH_METERS))
        {
          Assert::AreEqual(tower.baseMeters, arena.Ground().HeightMeters(tower.xMeters + xMeters, tower.zMeters + zMeters), 1.0e-4f);
        }
      }
    }
    // No loose box is on the pad or on the ground that was moved to meet it.
    for (const Game::Box& box : arena.LooseCover())
    {
      const float fromTowerMeters =
        std::hypot((box.min.x + box.max.x) * 0.5f - tower.xMeters, (box.min.z + box.max.z) * 0.5f - tower.zMeters);
      Assert::IsTrue(fromTowerMeters > Game::SITE_PAD_RADIUS_METERS + 12.0f);
    }
  }

  TEST_METHOD(ABuildingStopsAShotWhereItIsAndNotWhereItLeansAway)
  {
    const Game::Heightfield ground = Game::Heightfield::Flat({.cellsX = 40, .cellsZ = 40, .spacingMeters = 2.0f}, 0.0f);
    const Game::Arena arena(ground, {}, {{.kind = Game::SitePieceKind::LightTower, .xMeters = 40.0f, .zMeters = 40.0f}});
    const XMVECTOR north = XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f);
    // At chest height the foot is four meters wide, and a shot 1.6 meters off the middle hits it.
    Assert::AreEqual(18.0f, arena.RayMeters(XMVectorSet(41.6f, 1.2f, 20.0f, 0.0f), north, 60.0f).value_or(-1.0f), 1.0e-3f);
    // At five meters up the shaft is three wide, and the same line passes it.
    Assert::IsFalse(arena.RayMeters(XMVectorSet(41.6f, 5.0f, 20.0f, 0.0f), north, 60.0f).has_value());
    // Nobody walks through the foot.
    const XMVECTOR pushed = arena.KeepClear(XMVectorSet(40.0f, 0.0f, 38.1f, 0.0f));
    Assert::AreEqual(38.0f - Game::CHARACTER_RADIUS_METERS, XMVectorGetZ(pushed), 1.0e-4f);
  }
};

} // namespace GameCommonTests
