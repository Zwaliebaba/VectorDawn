#include "pch.h"

#include "Arena.h"
#include "GroundFile.h"
#include "Order.h"
#include "SiteKit.h"
#include "Tuning.h"
#include "WorldPack.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <ios>
#include <span>
#include <string_view>
#include <system_error>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameCommonTests
{

namespace
{

template <typename T> void Put(std::vector<std::byte>& _bytes, T _value)
{
  const std::size_t at = _bytes.size();
  _bytes.resize(at + sizeof(T));
  std::memcpy(_bytes.data() + at, &_value, sizeof(T));
}

// A ground file of three samples by two, two meters apart, whose steps count up from zero.
[[nodiscard]] std::vector<std::byte> SmallGround()
{
  std::vector<std::byte> bytes;
  for (const char letter : {'V', 'D', 'G', 'R'})
  {
    Put(bytes, letter);
  }
  Put(bytes, std::uint32_t{1});
  Put(bytes, std::uint32_t{3});
  Put(bytes, std::uint32_t{2});
  Put(bytes, 2.0f);   // spacing
  Put(bytes, -10.0f); // first X
  Put(bytes, 40.0f);  // first Z
  Put(bytes, -5.0f);  // the height of step 0
  Put(bytes, 0.5f);   // the height of one step
  for (std::uint16_t steps = 0; steps < 6; ++steps)
  {
    Put(bytes, steps);
  }
  return bytes;
}

// The deployed landscape, found from the working directory as the game finds it from its own.
[[nodiscard]] std::filesystem::path LandscapeDirectory()
{
  std::error_code ignored;
  std::filesystem::path at = std::filesystem::absolute(std::filesystem::current_path(), ignored);
  while (!at.empty())
  {
    const std::filesystem::path found = Game::FindLandscapeDirectory(at / "VectorDawn");
    if (!found.empty())
    {
      return found;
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

} // namespace

TEST_CLASS(GroundFileTests)
{
public:
  TEST_METHOD(AGroundIsReadAsItWasWritten)
  {
    std::optional<Game::Heightfield> ground;
    Assert::IsTrue(Game::ParseGround(SmallGround(), ground) == Game::GroundFault::None);
    if (!ground.has_value())
    {
      Assert::Fail(L"No ground came back.");
      return;
    }
    Assert::IsTrue(ground->Description().cellsX == 2 && ground->Description().cellsZ == 1);
    Assert::AreEqual(-10.0f, ground->MinXMeters(), 1.0e-6f);
    Assert::AreEqual(-6.0f, ground->MaxXMeters(), 1.0e-6f);
    Assert::AreEqual(42.0f, ground->MaxZMeters(), 1.0e-6f);
    // Rows run along +X, and the second row is the one further north.
    Assert::AreEqual(-5.0f, ground->SampleMeters(0, 0), 1.0e-6f);
    Assert::AreEqual(-4.0f, ground->SampleMeters(2, 0), 1.0e-6f);
    Assert::AreEqual(-3.5f, ground->SampleMeters(0, 1), 1.0e-6f);
    Assert::AreEqual(-2.5f, ground->SampleMeters(2, 1), 1.0e-6f);
  }

  TEST_METHOD(AGroundThatIsNotWhatItSaysIsRefused)
  {
    std::optional<Game::Heightfield> ground;
    const std::vector<std::byte> good = SmallGround();

    std::vector<std::byte> bytes = good;
    bytes[0] = std::byte{'X'};
    Assert::IsTrue(Game::ParseGround(bytes, ground) == Game::GroundFault::NotAGround);

    bytes = good;
    bytes[4] = std::byte{2}; // a version from the future
    Assert::IsTrue(Game::ParseGround(bytes, ground) == Game::GroundFault::NotAGround);

    Assert::IsTrue(Game::ParseGround(std::span(good).first(20), ground) == Game::GroundFault::NotAGround);

    bytes = good;
    bytes.pop_back();
    Assert::IsTrue(Game::ParseGround(bytes, ground) == Game::GroundFault::WrongLength);
    bytes = good;
    bytes.push_back(std::byte{0});
    Assert::IsTrue(Game::ParseGround(bytes, ground) == Game::GroundFault::WrongLength);

    bytes = good;
    bytes[8] = std::byte{1}; // one sample along X is no cell
    Assert::IsTrue(Game::ParseGround(bytes, ground) == Game::GroundFault::BadSize);
    bytes = good;
    bytes[11] = std::byte{0x7F}; // two thousand million samples
    Assert::IsTrue(Game::ParseGround(bytes, ground) == Game::GroundFault::BadSize);

    bytes = good;
    const float nothing = 0.0f;
    std::memcpy(bytes.data() + 16, &nothing, sizeof(nothing)); // no spacing
    Assert::IsTrue(Game::ParseGround(bytes, ground) == Game::GroundFault::BadSize);

    bytes = good;
    const float notANumber = std::nanf("");
    std::memcpy(bytes.data() + 32, &notANumber, sizeof(notANumber));
    Assert::IsTrue(Game::ParseGround(bytes, ground) == Game::GroundFault::BadHeights);
    Assert::IsFalse(ground.has_value());
  }

  TEST_METHOD(PlacesAreReadLineByLine)
  {
    // As the export writes them, with the line ends of either system, and with lines that are not places.
    const std::vector<Game::GroundPlace> places = Game::ParsePlaces(
      "Hub 0.00 -185.00 0\r\nPad.003 -60.00 -45.00 1\n\nFabricator.001 -120.00 -27.00 6\nnot a place\nPad.004 85 x 0\nPad.9 1 2 3");
    Assert::IsTrue(places.size() == 4);
    Assert::IsTrue(places[0].kind == "Hub");
    Assert::AreEqual(-185.0f, places[0].zMeters, 1.0e-6f);
    Assert::IsTrue(places[1].kind == "Pad" && places[1].quarterTurns == 1);
    Assert::AreEqual(-60.0f, places[1].xMeters, 1.0e-6f);
    Assert::IsTrue(places[2].kind == "Fabricator" && places[2].quarterTurns == 2);
    Assert::IsTrue(places[3].kind == "Pad" && places[3].quarterTurns == 3);
    Assert::IsTrue(places[0].number == 0 && places[1].number == 3 && places[2].number == 1 && places[3].number == 9);
    // What follows the dot counts only when it is a number, and all of it is.
    const std::vector<Game::GroundPlace> odd = Game::ParsePlaces("Pad. 1 2 0\nPad.x 1 2 0\nPad.12b 1 2 0\n");
    Assert::IsTrue(odd.size() == 3);
    Assert::IsTrue(std::ranges::all_of(odd, [](const Game::GroundPlace& _place) { return _place.kind == "Pad" && _place.number == 0; }));
  }

  TEST_METHOD(ALandscapeHasItsHubASiteOnEveryPadAndItsFabricators)
  {
    const Game::Heightfield level = Game::Heightfield::Flat({.cellsX = 100, .cellsZ = 100, .spacingMeters = 2.0f}, 3.0f);
    const std::vector<Game::GroundPlace> places =
      Game::ParsePlaces("Hub 40 40 0\nPad.001 150 40 0\nPad.002 40 150 1\nFabricator.001 150 150 2\n");
    const Game::Arena arena = Game::MakeLandscapeArena(level, places);

    std::size_t printHalls = 0;
    std::size_t towers = 0;
    std::size_t fabricators = 0;
    for (const Game::SitePlacement& piece : arena.Pieces())
    {
      printHalls += piece.kind == Game::SitePieceKind::PrintHall ? 1 : 0;
      towers += piece.kind == Game::SitePieceKind::LightTower ? 1 : 0;
      fabricators += piece.kind == Game::SitePieceKind::Fabricator ? 1 : 0;
      Assert::IsTrue(piece.baseMeters >= 3.0f);
    }
    // One tower at each site and one in the hub.
    Assert::IsTrue(printHalls == 1 && towers == 3 && fabricators == 1);
    // The player starts in the middle of the hub, where nothing stands.
    Assert::AreEqual(40.0f, arena.Start().xMeters, 1.0e-6f);
    Assert::AreEqual(40.0f, arena.Start().zMeters, 1.0e-6f);
    const DirectX::XMVECTOR start = DirectX::XMVectorSet(40.0f, 3.0f, 40.0f, 0.0f);
    Assert::IsTrue(DirectX::XMVector3Equal(start, arena.KeepClear(start)));
  }

  TEST_METHOD(ALandscapeNamesItsSitesAndTheTerminalOfItsHub)
  {
    const Game::Heightfield level = Game::Heightfield::Flat({.cellsX = 100, .cellsZ = 100, .spacingMeters = 2.0f}, 3.0f);
    const std::vector<Game::GroundPlace> places =
      Game::ParsePlaces("Hub 40 40 0\nPad.001 150 40 0\nPad.002 40 150 1\nFabricator.001 150 150 2\n");
    const Game::Arena arena = Game::MakeLandscapeArena(level, places);

    // The sites are the pads, in the order of the file, and the kits take turns over them.
    Assert::IsTrue(arena.Sites().size() == 2);
    Assert::IsTrue(arena.Sites()[0].kit == Game::SiteKitKind::Relay && arena.Sites()[1].kit == Game::SiteKitKind::Depot);
    Assert::AreEqual(150.0f, arena.Sites()[0].xMeters, 1.0e-6f);
    Assert::AreEqual(40.0f, arena.Sites()[0].zMeters, 1.0e-6f);
    Assert::AreEqual(3.0f, arena.Sites()[1].padMeters, 1.0e-6f);

    // The hub is where its marker is, and its terminal is where the terminal's piece stands.
    const Game::Arena::HubDesc hub = arena.Hub();
    Assert::AreEqual(40.0f, hub.xMeters, 1.0e-6f);
    Assert::AreEqual(40.0f, hub.zMeters, 1.0e-6f);
    bool found = false;
    for (const Game::SitePlacement& piece : arena.Pieces())
    {
      if (piece.kind == Game::SitePieceKind::Terminal)
      {
        found = true;
        Assert::AreEqual(piece.xMeters, hub.terminalXMeters, 1.0e-6f);
        Assert::AreEqual(piece.zMeters, hub.terminalZMeters, 1.0e-6f);
      }
    }
    Assert::IsTrue(found);
    // The terminal can be walked up to from the middle of the hub: it is inside the hub and off its middle.
    const float fromMiddle = std::hypot(hub.terminalXMeters - 40.0f, hub.terminalZMeters - 40.0f);
    Assert::IsTrue(fromMiddle > Game::TERMINAL_REACH_METERS && fromMiddle < Game::HUB_RADIUS_METERS);
  }

  TEST_METHOD(ANestIsASiteOfNobodysAndSitesAreCountedByTheirNumbers)
  {
    // The export sorts by name, so the nests stand before every pad in the file.
    const Game::Heightfield level = Game::Heightfield::Flat({.cellsX = 100, .cellsZ = 100, .spacingMeters = 2.0f}, 3.0f);
    const std::vector<Game::GroundPlace> places =
      Game::ParsePlaces("Hub 40 40 0\nNest.002 150 150 0\nPad.001 150 40 0\nPad.003 40 150 0\n");
    const Game::Arena arena = Game::MakeLandscapeArena(level, places);
    Assert::IsTrue(arena.Sites().size() == 3);
    Assert::IsTrue(arena.Sites()[0].kit == Game::SiteKitKind::Relay);
    Assert::IsTrue(arena.Sites()[1].kit == Game::SiteKitKind::Nest);
    // The kits take turns over the pads alone.
    Assert::IsTrue(arena.Sites()[2].kit == Game::SiteKitKind::Depot);
    Assert::AreEqual(150.0f, arena.Sites()[1].xMeters, 1.0e-6f);
    Assert::AreEqual(150.0f, arena.Sites()[1].zMeters, 1.0e-6f);

    std::size_t atNest = 0;
    for (const Game::SitePlacement& piece : arena.Pieces())
    {
      if (std::hypot(piece.xMeters - 150.0f, piece.zMeters - 150.0f) > Game::SITE_PAD_RADIUS_METERS)
      {
        continue;
      }
      ++atNest;
      Assert::IsTrue(piece.holder == Game::SiteHolder::Nobody);
      Assert::IsTrue(piece.kind != Game::SitePieceKind::Emblem && piece.kind != Game::SitePieceKind::EmblemBroken);
    }
    // Its pieces and the case.
    Assert::IsTrue(atNest == Game::PiecesOf(Game::SiteKitKind::Nest).size() + 1);
  }

  TEST_METHOD(AGateAndItsFeedsBelongToTheNearestPrinter)
  {
    const Game::Heightfield ground = Game::Heightfield::Flat({.cellsX = 200, .cellsZ = 200, .spacingMeters = 2.0f}, 0.0f);
    const Game::Arena arena = Game::MakeLandscapeArena(
      ground, Game::ParsePlaces("Hub 60 60 0\nGate.002 300 270 1\nFeed.001 340 300 0\nFeed.002 270 320 0\nPrinter.002 300 300 0\n"
                                "Pad.001 300 60 0\n"));
    const std::vector<Game::Arena::SiteDesc>& sites = arena.Sites();
    Assert::IsTrue(sites.size() == 2);
    Assert::IsTrue(sites[0].kit != Game::SiteKitKind::Printer && !sites[0].gate.has_value() && sites[0].feeds.empty());
    Assert::IsTrue(sites[1].kit == Game::SiteKitKind::Printer && sites[1].feeds.size() == 2);
    const Game::Arena::GateDesc gate = sites[1].gate.value_or(Game::Arena::GateDesc{});
    Assert::AreEqual(270.0f, gate.zMeters, 1.0e-4f);
    Assert::IsTrue(gate.quarterTurns == 1);
    // The feeds are the island's, the gates the player's own side's.
    Assert::IsTrue(std::ranges::count(arena.Pieces(), Game::SitePieceKind::JumpGate, &Game::SitePlacement::kind) == 2);
    for (const Game::SitePlacement& piece : arena.Pieces())
    {
      Assert::IsTrue(piece.kind != Game::SitePieceKind::Fabricator || piece.holder == Game::SiteHolder::Nobody);
      Assert::IsTrue(piece.kind != Game::SitePieceKind::JumpGate || piece.holder == Game::SiteHolder::Canon);
      Assert::IsTrue(piece.xMeters < 330.0f || piece.kind != Game::SitePieceKind::Pylon || piece.holder == Game::SiteHolder::Nobody);
    }
  }

  TEST_METHOD(TheDeployedLandscapeHasTwentySitesFourOfThemNestsAndTwoIslands)
  {
    const std::optional<Game::Arena> arena = Game::LoadLandscapeArena(LandscapeDirectory());
    if (!arena.has_value())
    {
      Assert::Fail(L"The deployed landscape was refused.");
      return;
    }
    const std::vector<Game::Arena::SiteDesc>& sites = arena->Sites();
    Assert::IsTrue(sites.size() == 22);
    // The last two stand on islands with a gate each: the printer with three lines that feed it (ADR-094), and the
    // station with three generators (ADR-096).
    Assert::IsTrue(sites[20].kit == Game::SiteKitKind::Printer && sites[21].kit == Game::SiteKitKind::Station);
    for (std::size_t island = 20; island < sites.size(); ++island)
    {
      Assert::IsTrue(sites[island].gate.has_value() && sites[island].feeds.size() == 3);
    }
    Assert::IsTrue(arena->Hub().gate.has_value());
    // No Case goes through a gate (Design/00-foundation.md, section 6), so none stands on an island.
    Assert::IsTrue(std::ranges::none_of(arena->Pieces(),
                                        [&](const Game::SitePlacement& _piece)
                                        {
                                          return _piece.kind == Game::SitePieceKind::Case &&
                                                 std::hypot(_piece.xMeters - sites.back().xMeters, _piece.zMeters - sites.back().zMeters) <
                                                   100.0f;
                                        }));
    // Three to an arm beyond the heights: a site, a nest and a site (ADR-092). They are named by their numbers.
    for (std::size_t index = 0; index < sites.size(); ++index)
    {
      const bool isNest = index == 9 || index == 12 || index == 15 || index == 18;
      Assert::IsTrue((sites[index].kit == Game::SiteKitKind::Nest) == isNest);
      // Nobody fights at two sites at once: a soldier shoots at up to 60 meters.
      for (std::size_t other = 0; other < index; ++other)
      {
        Assert::IsTrue(std::hypot(sites[index].xMeters - sites[other].xMeters, sites[index].zMeters - sites[other].zMeters) > 80.0f);
      }
    }
  }

  TEST_METHOD(ALandscapeWithoutAGroundAHubOrAPadIsRefused)
  {
    const std::filesystem::path directory = std::filesystem::temp_directory_path() / "VectorDawnTests" / "Landscape";
    std::filesystem::create_directories(directory);
    const auto write = [&directory](const char* _file, std::span<const std::byte> _bytes)
    {
      std::ofstream out(directory / _file, std::ios::binary | std::ios::trunc);
      out.write(reinterpret_cast<const char*>(_bytes.data()), static_cast<std::streamsize>(_bytes.size()));
    };
    const auto loadsWith = [&](std::string_view _places)
    {
      write("Landscape.places", std::as_bytes(std::span(_places)));
      return Game::LoadLandscapeArena(directory).has_value();
    };

    write("Landscape.ground", SmallGround());
    Assert::IsTrue(loadsWith("Hub 0 0 0\nPad.001 1 1 0\n"));

    // The land says which files it was read from (ADR-063): the ground and then the places, byte for byte.
    const std::string_view places = "Hub 0 0 0\nPad.001 1 1 0\n";
    const std::optional<Game::Arena> read = Game::LoadLandscapeArena(directory);
    if (!read.has_value())
    {
      Assert::Fail(L"Land that loads was not read.");
      return;
    }
    const Game::WorldHash hash = read->Hash();
    Assert::IsTrue(hash == Game::HashFile(std::as_bytes(std::span(places)), Game::HashFile(SmallGround())));
    // A place moved by a meter is other land, and so is the same land with a blank at the end of a line.
    const auto hashWith = [&](std::string_view _places)
    {
      write("Landscape.places", std::as_bytes(std::span(_places)));
      const std::optional<Game::Arena> other = Game::LoadLandscapeArena(directory);
      return other.has_value() ? other->Hash() : hash;
    };
    Assert::IsTrue(hashWith("Hub 0 0 0\nPad.001 2 1 0\n") != hash);
    Assert::IsTrue(hashWith("Hub 0 0 0 \nPad.001 1 1 0\n") != hash);
    Assert::IsTrue(hashWith(places) == hash);
    // A pack beside them gives the ground its facets (ADR-074), and is one more file the land was read from.
    const Game::SolidTriangle facet{.first = {-10.0f, 3.0f, 40.0f}, .second = {-10.0f, 3.0f, 44.0f}, .third = {-4.0f, 3.0f, 40.0f}};
    Game::WorldPackParts parts;
    parts.facets = std::span(&facet, 1);
    write("Landscape.pack", Game::WritePack(parts));
    const std::optional<Game::Arena> faceted = Game::LoadLandscapeArena(directory);
    if (!faceted.has_value())
    {
      Assert::Fail(L"Land with a pack was not read.");
      return;
    }
    Assert::IsTrue(faceted->Facets().has_value());
    Assert::AreEqual(3.0f, faceted->GroundMeters(-9.0f, 40.5f), 1.0e-4f);
    Assert::AreEqual(3.0f, faceted->Ground().SampleMeters(0, 0), 1.0e-4f);
    Assert::IsTrue(faceted->Hash() != hash);
    // Its turned boxes stand on the land and stop a shot (ADR-105), and are part of what both sides must have the same.
    const Game::TurnedBox rock{.centerMeters = {-8.0f, 4.0f, 41.0f}, .halfMeters = {0.5f, 2.0f, 0.5f}};
    parts.turnedBoxes = std::span(&rock, 1);
    write("Landscape.pack", Game::WritePack(parts));
    const std::optional<Game::Arena> rocky = Game::LoadLandscapeArena(directory);
    Assert::IsTrue(rocky.has_value() && rocky->TurnedCover().size() == 1 && rocky->Hash() != faceted->Hash());
    if (rocky.has_value())
    {
      const DirectX::XMVECTOR above = DirectX::XMVectorSet(-8.0f, 10.0f, 41.0f, 0.0f);
      Assert::AreEqual(4.0f, rocky->RayMeters(above, DirectX::XMVectorSet(0.0f, -1.0f, 0.0f, 0.0f), 20.0f).value_or(0.0f), 1.0e-3f);
    }
    // A pack that is refused is no land, and one without facets leaves the land its grid.
    const std::string_view noPack = "VDPX";
    write("Landscape.pack", std::as_bytes(std::span(noPack)));
    Assert::IsFalse(Game::LoadLandscapeArena(directory).has_value());
    write("Landscape.pack", Game::WritePack({}));
    const std::optional<Game::Arena> plain = Game::LoadLandscapeArena(directory);
    Assert::IsTrue(plain.has_value() && !plain->Facets().has_value() && plain->Hash() == hash);
    std::filesystem::remove(directory / "Landscape.pack");
    Assert::IsFalse(loadsWith("Pad.001 1 1 0\n"));
    Assert::IsFalse(loadsWith("Hub 0 0 0\n"));
    Assert::IsFalse(loadsWith(""));
    std::filesystem::remove(directory / "Landscape.places");
    Assert::IsFalse(Game::LoadLandscapeArena(directory).has_value());

    std::vector<std::byte> cutShort = SmallGround();
    cutShort.resize(20);
    write("Landscape.ground", cutShort);
    Assert::IsFalse(loadsWith("Hub 0 0 0\nPad.001 1 1 0\n"));
    std::filesystem::remove(directory / "Landscape.ground");
    Assert::IsFalse(Game::LoadLandscapeArena(directory).has_value());
    Assert::IsFalse(Game::LoadLandscapeArena({}).has_value());

    std::error_code failed;
    std::filesystem::remove_all(directory, failed);
  }

  TEST_METHOD(AKitTurnsAboutTheMiddleOfItsPad)
  {
    // The relay house stands eight meters north of the middle. A quarter turn to the right puts it east.
    const std::vector<Game::SitePlacement> turned =
      Game::PlaceKit(Game::SiteKitKind::Relay, Game::SiteHolder::Apocrypha, 100.0f, 0.0f, 100.0f, 1);
    Assert::IsTrue(turned.front().kind == Game::SitePieceKind::RelayHouse);
    Assert::AreEqual(108.0f, turned.front().xMeters, 1.0e-5f);
    Assert::AreEqual(100.0f, turned.front().zMeters, 1.0e-5f);
    Assert::IsTrue(turned.front().quarterTurns == 3);
  }

  TEST_METHOD(TheHubIsTheCanonsAndEverySiteIsTheEnemys)
  {
    const Game::Heightfield ground = Game::Heightfield::Flat({.cellsX = 100, .cellsZ = 100, .spacingMeters = 2.0f}, 0.0f);
    const Game::GroundPlace places[] = {{.kind = "Hub", .xMeters = 40.0f, .zMeters = 40.0f},
                                        {.kind = "Pad", .xMeters = 150.0f, .zMeters = 150.0f},
                                        {.kind = "Fabricator", .xMeters = 40.0f, .zMeters = 150.0f}};
    const Game::Arena arena = Game::MakeLandscapeArena(ground, places);
    std::size_t held = 0;
    for (const Game::SitePlacement& piece : arena.Pieces())
    {
      const bool atTheHub = piece.xMeters < 100.0f && piece.zMeters < 100.0f;
      const bool fabricator = piece.kind == Game::SitePieceKind::Fabricator;
      const Game::SiteHolder holder = atTheHub     ? Game::SiteHolder::Canon
                                      : fabricator ? Game::SiteHolder::Nobody
                                                   : Game::SiteHolder::Apocrypha;
      Assert::IsTrue(piece.holder == holder);
      held += holder == Game::SiteHolder::Apocrypha ? 1 : 0;
    }
    Assert::IsTrue(held > 0);
  }

  TEST_METHOD(TheDeployedLandscapeLoadsAndEverySiteStandsOnLevelGround)
  {
    const std::filesystem::path directory = LandscapeDirectory();
    Assert::IsFalse(directory.empty(), L"Assets/Landscape was not found above the working directory.");
    const std::optional<Game::Arena> arena = Game::LoadLandscapeArena(directory);
    if (!arena.has_value())
    {
      Assert::Fail(L"The deployed landscape was refused.");
      return;
    }
    Assert::AreEqual(2000.0f, arena->Ground().MaxXMeters() - arena->Ground().MinXMeters(), 1.0e-3f);
    Assert::IsFalse(arena->Pieces().empty());

    // Under every corner of every block that stands on the ground, the ground is within the half meter
    // that a piece reaches into it and does not bury a doorstep.
    for (const Game::SitePlacement& piece : arena->Pieces())
    {
      std::vector<Game::Box> blocks;
      Game::AppendSolids(piece, blocks);
      if (blocks.empty())
      {
        continue;
      }
      const Game::Box& foot = blocks.front();
      for (const float xMeters : {foot.min.x, foot.max.x})
      {
        for (const float zMeters : {foot.min.z, foot.max.z})
        {
          Assert::AreEqual(piece.baseMeters, arena->Ground().HeightMeters(xMeters, zMeters), 0.45f);
        }
      }
    }
  }

  TEST_METHOD(ATrunkStopsShotsAndPeopleAndACrownAndGrassStopNothing)
  {
    const Game::Heightfield level =
      Game::Heightfield::Flat({.cellsX = 100, .cellsZ = 100, .originXMeters = -100.0f, .originZMeters = -100.0f}, 0.0f);
    const std::array<Game::GroundPlace, 2> places{
      {{.kind = "Hub", .xMeters = -60.0f, .zMeters = -60.0f}, {.kind = "Pad", .xMeters = 60.0f, .zMeters = 60.0f}}};
    const std::array<Game::PlacedPlant, 2> plants{
      {{.kind = Game::PlantKind::TreeTallB, .placeMeters = {10.0f, 0.0f, 20.0f}, .turnRadians = 0.8f, .scale = 1.2f},
       {.kind = Game::PlantKind::GrassA, .placeMeters = {10.0f, 0.0f, -20.0f}, .turnRadians = 0.0f, .scale = 1.0f}}};
    const Game::Arena arena = Game::MakeLandscapeArena(level, places, std::nullopt, plants);
    Assert::AreEqual(plants.size(), arena.Plants().size());

    const DirectX::XMVECTOR east = DirectX::XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f);
    // At chest height a shot from the west stops at the trunk's near side: half of 0.9 m, and a fifth more for its size.
    const std::optional<float> chest = arena.RayMeters(DirectX::XMVectorSet(0.0f, 1.4f, 20.0f, 0.0f), east, 50.0f);
    Assert::AreEqual(10.0f - Game::TRUNK_HALF_METERS * 1.2f, chest.value_or(-1.0f), 1.0e-3f);
    // Through the crown, above 3 m and a fifth more, it flies on.
    Assert::IsFalse(arena.RayMeters(DirectX::XMVectorSet(0.0f, 3.7f, 20.0f, 0.0f), east, 50.0f).has_value());
    // And beside the trunk, where the crown hangs over.
    Assert::IsFalse(arena.RayMeters(DirectX::XMVectorSet(0.0f, 1.4f, 21.0f, 0.0f), east, 50.0f).has_value());
    // Over a tuft of grass too.
    Assert::IsFalse(arena.RayMeters(DirectX::XMVectorSet(0.0f, 0.2f, -20.0f, 0.0f), east, 50.0f).has_value());

    // Somebody who stands in the trunk is put beside it, and on the grass stays where they are.
    const DirectX::XMVECTOR beside = arena.KeepClear(DirectX::XMVectorSet(10.1f, 0.0f, 20.0f, 0.0f));
    Assert::IsTrue(std::abs(DirectX::XMVectorGetX(beside) - 10.0f) >= Game::TRUNK_HALF_METERS * 1.2f);
    const DirectX::XMVECTOR onGrass = arena.KeepClear(DirectX::XMVectorSet(10.0f, 0.0f, -20.0f, 0.0f));
    Assert::AreEqual(10.0f, DirectX::XMVectorGetX(onGrass), 1.0e-5f);
    Assert::AreEqual(-20.0f, DirectX::XMVectorGetZ(onGrass), 1.0e-5f);
  }

  TEST_METHOD(OnTheDeployedLandscapeEveryPlantStandsOnTheGroundAndNoTreeOnASiteOrASteepSlope)
  {
    const std::optional<Game::Arena> arena = Game::LoadLandscapeArena(LandscapeDirectory());
    std::optional<Game::WorldPack> pack;
    Assert::IsTrue(Game::LoadPack(LandscapeDirectory() / L"Landscape.pack", pack) == Game::PackFault::None);
    if (!arena.has_value() || !pack.has_value())
    {
      Assert::Fail(L"The deployed landscape was refused.");
      return;
    }
    Assert::IsFalse(pack->plants.empty(), L"Nothing grows on the deployed landscape.");
    // Steeper than 24 degrees, the widest crown hides someone who stands uphill (style guide, section 9).
    constexpr float STEEPEST_UNDER_A_TREE = 0.4453f;
    constexpr float CLEAR_OF_A_PAD_METERS = 10.0f;
    constexpr float ON_THE_GROUND_METERS = 0.02f;
    constexpr float WALKED_METERS = 1000.0f;
    std::size_t trees = 0;
    std::size_t farTrees = 0;
    for (const Game::PlacedPlant& plant : pack->plants)
    {
      const float x = plant.placeMeters.x;
      const float z = plant.placeMeters.z;
      if (Game::IsFarTree(plant.kind))
      {
        // A tree of the far woods stands where nobody walks, over the sea, and is no smaller than modelled (ADR-088).
        ++farTrees;
        Assert::IsTrue(std::max(std::abs(x), std::abs(z)) > WALKED_METERS, L"A far tree stands on the land that is walked on.");
        Assert::IsTrue(plant.placeMeters.y > arena->SeaMeters().value_or(0.0f) + 1.0f, L"A far tree stands in the sea.");
        Assert::IsTrue(plant.scale >= 1.0f && plant.scale <= 1.5f);
        continue;
      }
      Assert::IsTrue(std::max(std::abs(x), std::abs(z)) < WALKED_METERS);
      Assert::AreEqual(arena->GroundMeters(x, z), plant.placeMeters.y, ON_THE_GROUND_METERS);
      if (!Game::IsTree(plant.kind))
      {
        continue;
      }
      ++trees;
      Assert::IsTrue(plant.scale >= 1.0f && plant.scale <= 1.2f, L"A tree is smaller or larger than it may be.");
      const DirectX::XMFLOAT2 slope = arena->GroundSlopeAt(x, z);
      Assert::IsTrue(slope.x * slope.x + slope.y * slope.y <= STEEPEST_UNDER_A_TREE * STEEPEST_UNDER_A_TREE * 1.01f,
                     L"A tree stands on a slope of more than 24 degrees.");
      for (const Game::Arena::SiteDesc& site : arena->Sites())
      {
        const float away = std::hypot(x - site.xMeters, z - site.zMeters);
        Assert::IsTrue(away > Game::SITE_PAD_RADIUS_METERS + CLEAR_OF_A_PAD_METERS, L"A tree stands at a site, where people fight.");
      }
    }
    Assert::IsTrue(trees > 0);
    Assert::IsTrue(farTrees > 1000);
  }

  TEST_METHOD(OnTheDeployedLandscapeEverySiteAndTheLandAroundThemIsWalkedToAndTheBankIsNot)
  {
    // From the hub over every square meter, with the rule a body is held off steep ground by: no step up
    // ground steeper than it may climb. The ground asked is the one bodies stand on, facets when it has them (ADR-074).
    const std::optional<Game::Arena> arena = Game::LoadLandscapeArena(LandscapeDirectory());
    if (!arena.has_value())
    {
      Assert::Fail(L"The deployed landscape was refused.");
      return;
    }
    Assert::IsTrue(arena->Facets().has_value(), L"The deployed landscape has no facets.");
    const Game::Heightfield& ground = arena->Ground();
    const auto across = static_cast<std::int32_t>(ground.MaxXMeters() - ground.MinXMeters());
    const auto along = static_cast<std::int32_t>(ground.MaxZMeters() - ground.MinZMeters());
    const auto cellOf = [&](float _xMeters, float _zMeters)
    {
      const auto x = std::clamp(static_cast<std::int32_t>(_xMeters - ground.MinXMeters()), 0, across - 1);
      const auto z = std::clamp(static_cast<std::int32_t>(_zMeters - ground.MinZMeters()), 0, along - 1);
      return static_cast<std::size_t>(z) * static_cast<std::size_t>(across) + static_cast<std::size_t>(x);
    };
    constexpr float STEEPEST_SQUARED = Game::STEEPEST_CLIMB_RISE_PER_METER * Game::STEEPEST_CLIMB_RISE_PER_METER;
    constexpr std::array<std::array<std::int32_t, 2>, 4> STEPS{{{1, 0}, {-1, 0}, {0, 1}, {0, -1}}};

    // Everywhere that is walked to from the hub, or once more from the gate of the island.
    std::vector<bool> reached(static_cast<std::size_t>(across) * static_cast<std::size_t>(along), false);
    std::vector<std::size_t> open;
    open.reserve(reached.size());
    const auto walkFrom = [&](float _xMeters, float _zMeters)
    {
      open.assign(1, cellOf(_xMeters, _zMeters));
      reached[open.front()] = true;
      for (std::size_t next = 0; next < open.size(); ++next)
      {
        const auto x = static_cast<std::int32_t>(open[next] % static_cast<std::size_t>(across));
        const auto z = static_cast<std::int32_t>(open[next] / static_cast<std::size_t>(across));
        for (const std::array<std::int32_t, 2>& step : STEPS)
        {
          const std::int32_t toX = x + step[0];
          const std::int32_t toZ = z + step[1];
          if (toX < 0 || toZ < 0 || toX >= across || toZ >= along)
          {
            continue;
          }
          const std::size_t to = static_cast<std::size_t>(toZ) * static_cast<std::size_t>(across) + static_cast<std::size_t>(toX);
          if (reached[to])
          {
            continue;
          }
          const DirectX::XMFLOAT2 slope = arena->GroundSlopeAt(ground.MinXMeters() + static_cast<float>(toX) + 0.5f,
                                                               ground.MinZMeters() + static_cast<float>(toZ) + 0.5f);
          const float climb = static_cast<float>(step[0]) * slope.x + static_cast<float>(step[1]) * slope.y;
          if (slope.x * slope.x + slope.y * slope.y > STEEPEST_SQUARED && climb > 0.0f)
          {
            continue;
          }
          // Nor into water too deep to wade (ADR-082).
          if (arena->IsTooDeep(ground.MinXMeters() + static_cast<float>(toX) + 0.5f, ground.MinZMeters() + static_cast<float>(toZ) + 0.5f))
          {
            continue;
          }
          reached[to] = true;
          open.push_back(to);
        }
      }
    };
    walkFrom(arena->Hub().xMeters, arena->Hub().zMeters);

    for (const Game::Arena::SiteDesc& site : arena->Sites())
    {
      if (Game::IsOnIsland(site.kit))
      {
        // Nobody wades to the island or off it: the gate is the one way (ADR-094).
        const Game::Arena::GateDesc gate = site.gate.value_or(Game::Arena::GateDesc{});
        Assert::IsFalse(reached[cellOf(gate.xMeters, gate.zMeters)] || reached[cellOf(site.xMeters, site.zMeters)],
                        L"The island is walked to.");
        const std::vector<bool> fromTheHub = reached;
        reached.assign(reached.size(), false);
        walkFrom(gate.xMeters, gate.zMeters);
        Assert::IsTrue(reached[cellOf(site.xMeters, site.zMeters)], L"The middle of an island cannot be walked to from its gate.");
        for (const Game::Arena::FeedDesc& feed : site.feeds)
        {
          Assert::IsTrue(reached[cellOf(feed.xMeters, feed.zMeters)], L"A feed cannot be walked to from the gate.");
        }
        Assert::IsFalse(reached[cellOf(arena->Hub().xMeters, arena->Hub().zMeters)]);
        Assert::IsTrue(std::ranges::count(reached, true) < 45000, L"The island is as large as it was drawn, and not the shore as well.");
        reached = fromTheHub;
        continue;
      }
      Assert::IsTrue(reached[cellOf(site.xMeters, site.zMeters)], L"A site cannot be walked to from the hub.");
    }
    // The land around the heights is walked on as well, a kilometer out from the middle (06-open-world.md,
    // section 6), and nothing but the sea closes any of it off: six tenths of the square are reached from the hub.
    Assert::AreEqual(2000, across);
    Assert::AreEqual(2000, along);
    const auto reachedInAll = static_cast<std::size_t>(std::ranges::count(reached, true));
    Assert::IsTrue(reachedInAll * 10 > reached.size() * 6);
    Assert::AreEqual(-24.0f, arena->SeaMeters().value_or(0.0f));
    // The land ends in a bank that stands 12 m before the edge (style guide, section 7). Behind it nobody is
    // to stand. Where the land ends in the sea there is none, and nobody comes around its end through the water.
    constexpr std::int32_t BEHIND_THE_BANK = 6;
    constexpr float SEA_LEVEL_METERS = -24.0f;
    std::size_t behindTheBank = 0;
    std::size_t dryBehindTheBank = 0;
    for (std::int32_t z = 0; z < along; ++z)
    {
      for (std::int32_t x = 0; x < across; ++x)
      {
        const bool behind = x < BEHIND_THE_BANK || z < BEHIND_THE_BANK || x >= across - BEHIND_THE_BANK || z >= along - BEHIND_THE_BANK;
        if (!behind)
        {
          continue;
        }
        ++behindTheBank;
        const bool dry = arena->GroundMeters(ground.MinXMeters() + static_cast<float>(x) + 0.5f,
                                             ground.MinZMeters() + static_cast<float>(z) + 0.5f) > SEA_LEVEL_METERS;
        dryBehindTheBank += dry ? 1 : 0;
        Assert::IsFalse(reached[static_cast<std::size_t>(z) * static_cast<std::size_t>(across) + static_cast<std::size_t>(x)],
                        L"The bank can be walked over.");
      }
    }
    // And most of the edge is land.
    Assert::IsTrue(dryBehindTheBank * 2 > behindTheBank);
  }

  TEST_METHOD(TheHubHidesOneTowerAtMost)
  {
    // The front line is visible from home (Design/04-first-outing.md, section 5): seen from the middle of the hub, its
    // buildings hide no tower but the one behind the workshop. The front line is the eight sites on the heights,
    // which reach this far from the origin. To the sites on the land around them the marker leads (ADR-092).
    constexpr float HEIGHTS_METERS = 256.0f;
    const std::optional<Game::Arena> arena = Game::LoadLandscapeArena(LandscapeDirectory());
    if (!arena.has_value())
    {
      Assert::Fail(L"The deployed landscape was refused.");
      return;
    }
    const Game::Arena::HubDesc hub = arena->Hub();
    const DirectX::XMVECTOR eye =
      DirectX::XMVectorSet(hub.xMeters, arena->Ground().HeightMeters(hub.xMeters, hub.zMeters) + 1.7f, hub.zMeters, 0.0f);
    std::vector<Game::Box> blocks;
    for (const Game::SitePlacement& piece : arena->Pieces())
    {
      if (std::hypot(piece.xMeters - hub.xMeters, piece.zMeters - hub.zMeters) <= Game::HUB_RADIUS_METERS)
      {
        Game::AppendSolids(piece, blocks);
      }
    }
    Assert::IsFalse(blocks.empty());
    // Only the hub stands on this ground, so that a site cannot hide its own tower.
    const Game::Arena onlyHub(arena->Ground(), blocks);
    const Game::Arena nothing(arena->Ground(), {});
    std::size_t seen = 0;
    std::size_t hidden = 0;
    for (const Game::SitePlacement& piece : arena->Pieces())
    {
      // The hub has a tower of its own.
      if (piece.kind != Game::SitePieceKind::LightTower || piece.holder != Game::SiteHolder::Apocrypha)
      {
        continue;
      }
      if (std::max(std::abs(piece.xMeters), std::abs(piece.zMeters)) > HEIGHTS_METERS)
      {
        continue;
      }
      // The middle of the lit head.
      const DirectX::XMVECTOR light = DirectX::XMVectorSet(piece.xMeters, piece.baseMeters + 18.85f, piece.zMeters, 0.0f);
      const DirectX::XMVECTOR toward = DirectX::XMVectorSubtract(light, eye);
      const float meters = DirectX::XMVectorGetX(DirectX::XMVector3Length(toward));
      const DirectX::XMVECTOR direction = DirectX::XMVector3Normalize(toward);
      if (nothing.RayMeters(eye, direction, meters).has_value())
      {
        continue; // the land hides it
      }
      ++(onlyHub.RayMeters(eye, direction, meters).has_value() ? hidden : seen);
    }
    Assert::IsTrue(seen >= 5);
    Assert::IsTrue(hidden <= 1);
  }
};

} // namespace GameCommonTests
