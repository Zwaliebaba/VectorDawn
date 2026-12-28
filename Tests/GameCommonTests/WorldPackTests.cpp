#include "pch.h"

#include "WorldPack.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <optional>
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

template <typename T> void PutAt(std::vector<std::byte>& _bytes, std::size_t _at, T _value)
{
  std::memcpy(_bytes.data() + _at, &_value, sizeof(T));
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

constexpr std::array<Game::Box, 2> BOXES{
  {{.min = {1.0f, 0.0f, 2.0f}, .max = {3.0f, 4.0f, 5.0f}}, {.min = {-9.0f, -1.0f, -8.0f}, .max = {-7.0f, 2.5f, -6.0f}}}};
constexpr std::array<Game::TurnedBox, 1> TURNED_BOXES{
  {{.centerMeters = {10.0f, 1.5f, 20.0f}, .halfMeters = {4.0f, 1.5f, 0.3f}, .yawRadians = 0.7f}}};
constexpr std::array<Game::SolidTriangle, 1> TRIANGLES{
  {{.first = {0.0f, 3.0f, 0.0f}, .second = {4.0f, 3.0f, 0.0f}, .third = {0.0f, 3.5f, 4.0f}}}};

// The same point, to the bit of every number.
[[nodiscard]] bool Same(const DirectX::XMFLOAT3& _one, const DirectX::XMFLOAT3& _other) noexcept
{
  return _one.x == _other.x && _one.y == _other.y && _one.z == _other.z;
}

constexpr std::array<Game::SolidTriangle, 2> FACETS{
  {{.first = {0.0f, 1.0f, 0.0f}, .second = {0.0f, 1.5f, 11.0f}, .third = {11.0f, 2.0f, 0.0f}},
   {.first = {11.0f, 2.0f, 0.0f}, .second = {0.0f, 1.5f, 11.0f}, .third = {11.0f, 2.5f, 11.0f}}}};

// A pack of everything above, in the square (3, -2).
[[nodiscard]] std::vector<std::byte> WholePack()
{
  const std::vector<std::byte> ground = SmallGround();
  return Game::WritePack(
    {.square = {.x = 3, .z = -2}, .groundBytes = ground, .boxes = BOXES, .turnedBoxes = TURNED_BOXES, .triangles = TRIANGLES});
}

[[nodiscard]] Game::PackFault FaultOf(const std::vector<std::byte>& _bytes)
{
  std::optional<Game::WorldPack> pack;
  const Game::PackFault fault = Game::ParsePack(_bytes, pack);
  Assert::AreEqual(fault == Game::PackFault::None, pack.has_value());
  return fault;
}

// Where things lie in a pack of four parts.
constexpr std::size_t PART_COUNT_AT = 16;
constexpr std::size_t FIRST_ENTRY_AT = 20;
constexpr std::size_t ENTRY_BYTES = 12;
constexpr std::size_t PARTS_AT = FIRST_ENTRY_AT + 4 * ENTRY_BYTES;

} // namespace

TEST_CLASS(WorldPackTests)
{
public:
  TEST_METHOD(WhatIsWrittenIsWhatIsRead)
  {
    std::optional<Game::WorldPack> read;
    Assert::IsTrue(Game::ParsePack(WholePack(), read) == Game::PackFault::None);
    Assert::IsTrue(read.has_value());
    const Game::WorldPack pack = read.value_or(Game::WorldPack{});
    Assert::AreEqual(3, pack.square.x);
    Assert::AreEqual(-2, pack.square.z);

    Assert::IsTrue(pack.ground.has_value());
    const Game::Heightfield ground = pack.ground.value_or(Game::Heightfield::Flat({}, 0.0f));
    Assert::AreEqual(2U, ground.Description().cellsX);
    Assert::AreEqual(1U, ground.Description().cellsZ);
    Assert::AreEqual(-5.0f + 5.0f * 0.5f, ground.HeightMeters(-6.0f, 42.0f));

    Assert::AreEqual(BOXES.size(), pack.boxes.size());
    for (std::size_t box = 0; box < pack.boxes.size(); ++box)
    {
      Assert::IsTrue(Same(BOXES.at(box).min, pack.boxes.at(box).min) && Same(BOXES.at(box).max, pack.boxes.at(box).max));
    }
    Assert::AreEqual(TURNED_BOXES.size(), pack.turnedBoxes.size());
    for (std::size_t box = 0; box < pack.turnedBoxes.size(); ++box)
    {
      Assert::IsTrue(Same(TURNED_BOXES.at(box).centerMeters, pack.turnedBoxes.at(box).centerMeters) &&
                     Same(TURNED_BOXES.at(box).halfMeters, pack.turnedBoxes.at(box).halfMeters));
      Assert::AreEqual(TURNED_BOXES.at(box).yawRadians, pack.turnedBoxes.at(box).yawRadians);
    }
    Assert::AreEqual(TRIANGLES.size(), pack.triangles.size());
    for (std::size_t triangle = 0; triangle < pack.triangles.size(); ++triangle)
    {
      Assert::IsTrue(Same(TRIANGLES.at(triangle).first, pack.triangles.at(triangle).first) &&
                     Same(TRIANGLES.at(triangle).second, pack.triangles.at(triangle).second) &&
                     Same(TRIANGLES.at(triangle).third, pack.triangles.at(triangle).third));
    }
  }

  TEST_METHOD(APackMayHoldSolidsOnlyOrNothing)
  {
    std::optional<Game::WorldPack> read;
    Assert::IsTrue(Game::ParsePack(Game::WritePack({.square = {.x = -1, .z = 7}, .boxes = BOXES}), read) == Game::PackFault::None);
    const Game::WorldPack pack = read.value_or(Game::WorldPack{});
    Assert::IsFalse(pack.ground.has_value());
    Assert::AreEqual(BOXES.size(), pack.boxes.size());
    Assert::AreEqual(std::size_t{0}, pack.triangles.size());
    Assert::AreEqual(std::size_t{0}, pack.facets.size());
    Assert::AreEqual(-1, pack.square.x);

    Assert::IsTrue(FaultOf(Game::WritePack({})) == Game::PackFault::None);
  }

  TEST_METHOD(TheSeaIsAPartOfItsOwnAndAHeightThatIsNoneIsRefused)
  {
    std::optional<Game::WorldPack> read;
    Assert::IsTrue(Game::ParsePack(Game::WritePack({.boxes = BOXES}), read) == Game::PackFault::None);
    Assert::IsFalse(read.value_or(Game::WorldPack{}).seaMeters.has_value());

    std::vector<std::byte> bytes = Game::WritePack({.boxes = BOXES, .seaMeters = -24.0f});
    Assert::IsTrue(Game::ParsePack(bytes, read) == Game::PackFault::None);
    const Game::WorldPack pack = read.value_or(Game::WorldPack{});
    Assert::AreEqual(BOXES.size(), pack.boxes.size());
    Assert::AreEqual(-24.0f, pack.seaMeters.value_or(0.0f));

    // The height is the file's last four bytes.
    PutAt(bytes, bytes.size() - 4, std::numeric_limits<float>::infinity());
    Assert::IsTrue(FaultOf(bytes) == Game::PackFault::BadSea);
  }

  TEST_METHOD(TheFallsAreAPartOfTheirOwnAndAFallThatIsNoneIsRefused)
  {
    const std::array<Game::Fall, 2> falls{{{.lipMeters = {-95.0f, 21.0f, 240.0f},
                                            .along = {1.0f, 0.0f},
                                            .outward = {0.0f, -1.0f},
                                            .halfWidthMeters = 6.0f,
                                            .runMeters = 4.7f,
                                            .footMeters = 2.8f},
                                           {.lipMeters = {-250.0f, 124.5f, 762.0f},
                                            .along = {0.6f, 0.8f},
                                            .outward = {0.8f, -0.6f},
                                            .halfWidthMeters = 17.0f,
                                            .runMeters = 16.0f,
                                            .footMeters = 18.0f}}};
    std::vector<std::byte> bytes = Game::WritePack({.boxes = BOXES, .falls = falls});
    std::optional<Game::WorldPack> read;
    Assert::IsTrue(Game::ParsePack(bytes, read) == Game::PackFault::None);
    const Game::WorldPack pack = read.value_or(Game::WorldPack{});
    Assert::AreEqual(BOXES.size(), pack.boxes.size());
    Assert::AreEqual(falls.size(), pack.falls.size());
    for (std::size_t fall = 0; fall < pack.falls.size(); ++fall)
    {
      Assert::IsTrue(Same(falls.at(fall).lipMeters, pack.falls.at(fall).lipMeters));
      Assert::AreEqual(falls.at(fall).along.y, pack.falls.at(fall).along.y);
      Assert::AreEqual(falls.at(fall).outward.x, pack.falls.at(fall).outward.x);
      Assert::AreEqual(falls.at(fall).halfWidthMeters, pack.falls.at(fall).halfWidthMeters);
      Assert::AreEqual(falls.at(fall).runMeters, pack.falls.at(fall).runMeters);
      Assert::AreEqual(falls.at(fall).footMeters, pack.falls.at(fall).footMeters);
    }

    // The last fall is the file's last 40 bytes: ten floats, of which the last is how high it lands.
    const std::size_t last = bytes.size() - 40;
    std::vector<std::byte> upward = bytes;
    PutAt(upward, last + 36, 200.0f);
    Assert::IsTrue(FaultOf(upward) == Game::PackFault::BadFalls);
    std::vector<std::byte> noWay = bytes;
    PutAt(noWay, last + 12, 3.0f);
    Assert::IsTrue(FaultOf(noWay) == Game::PackFault::BadFalls);
    std::vector<std::byte> noWidth = bytes;
    PutAt(noWidth, last + 28, 0.0f);
    Assert::IsTrue(FaultOf(noWidth) == Game::PackFault::BadFalls);
    bytes.pop_back();
    Assert::IsTrue(FaultOf(bytes) != Game::PackFault::None);
  }

  TEST_METHOD(TheRiverIsAPartOfItsOwnAndARiverThatClimbsIsRefused)
  {
    const std::array<Game::RiverPoint, 3> river{{{.xMeters = -95.0f, .zMeters = 232.0f, .halfWidthMeters = 8.0f, .waterMeters = 3.1f},
                                                 {.xMeters = -96.2f, .zMeters = 228.0f, .halfWidthMeters = 8.0f, .waterMeters = 3.1f},
                                                 {.xMeters = -99.0f, .zMeters = 225.0f, .halfWidthMeters = 8.5f, .waterMeters = 2.9f}}};
    std::vector<std::byte> bytes = Game::WritePack({.boxes = BOXES, .river = river});
    std::optional<Game::WorldPack> read;
    Assert::IsTrue(Game::ParsePack(bytes, read) == Game::PackFault::None);
    const Game::WorldPack pack = read.value_or(Game::WorldPack{});
    Assert::AreEqual(BOXES.size(), pack.boxes.size());
    Assert::AreEqual(river.size(), pack.river.size());
    for (std::size_t point = 0; point < pack.river.size(); ++point)
    {
      Assert::AreEqual(river.at(point).xMeters, pack.river.at(point).xMeters);
      Assert::AreEqual(river.at(point).zMeters, pack.river.at(point).zMeters);
      Assert::AreEqual(river.at(point).halfWidthMeters, pack.river.at(point).halfWidthMeters);
      Assert::AreEqual(river.at(point).waterMeters, pack.river.at(point).waterMeters);
    }

    // The last point is the file's last 16 bytes: x, z, half the width and the height of the water.
    const std::size_t last = bytes.size() - 16;
    std::vector<std::byte> climbs = bytes;
    PutAt(climbs, last + 12, 3.5f);
    Assert::IsTrue(FaultOf(climbs) == Game::PackFault::BadRiver);
    std::vector<std::byte> noWidth = bytes;
    PutAt(noWidth, last + 8, 0.0f);
    Assert::IsTrue(FaultOf(noWidth) == Game::PackFault::BadRiver);
    // One point is no river.
    const std::vector<std::byte> onePoint = Game::WritePack({.boxes = BOXES, .river = {river.data(), 1}});
    Assert::IsTrue(FaultOf(onePoint) == Game::PackFault::BadRiver);
    bytes.pop_back();
    Assert::IsTrue(FaultOf(bytes) != Game::PackFault::None);
  }

  TEST_METHOD(TheFacetsOfTheSeaAreAPartOfTheirOwnAndATriangleOfACornerThereIsNotIsRefused)
  {
    const Game::SeaFacets sea{.corners = {{.xMeters = -400.0f, .zMeters = 0.0f, .swellShare = 1.0f},
                                          {.xMeters = -400.0f, .zMeters = 100.0f, .swellShare = 0.5f},
                                          {.xMeters = 0.0f, .zMeters = 0.0f, .swellShare = 0.0f},
                                          {.xMeters = 0.0f, .zMeters = 100.0f, .swellShare = 0.0f}},
                              .triangles = {0, 1, 2, 2, 1, 3}};
    std::vector<std::byte> bytes = Game::WritePack({.boxes = BOXES, .seaFacets = &sea});
    std::optional<Game::WorldPack> read;
    Assert::IsTrue(Game::ParsePack(bytes, read) == Game::PackFault::None);
    const Game::WorldPack pack = read.value_or(Game::WorldPack{});
    Assert::AreEqual(BOXES.size(), pack.boxes.size());
    Assert::AreEqual(sea.corners.size(), pack.seaFacets.corners.size());
    Assert::IsTrue(sea.triangles == pack.seaFacets.triangles);
    for (std::size_t corner = 0; corner < pack.seaFacets.corners.size(); ++corner)
    {
      Assert::AreEqual(sea.corners.at(corner).xMeters, pack.seaFacets.corners.at(corner).xMeters);
      Assert::AreEqual(sea.corners.at(corner).zMeters, pack.seaFacets.corners.at(corner).zMeters);
      Assert::AreEqual(sea.corners.at(corner).swellShare, pack.seaFacets.corners.at(corner).swellShare);
    }
    // A pack without a sea has none, and writes no part for it.
    Assert::IsTrue(Game::ParsePack(Game::WritePack({.boxes = BOXES}), read) == Game::PackFault::None);
    Assert::IsTrue(read.value_or(Game::WorldPack{}).seaFacets.IsEmpty());

    // The last triangle is the file's last 12 bytes, and the last corner the 12 before the 24 of the triangles.
    std::vector<std::byte> noCorner = bytes;
    PutAt(noCorner, bytes.size() - 4, std::uint32_t{4});
    Assert::IsTrue(FaultOf(noCorner) == Game::PackFault::BadSeaFacets);
    std::vector<std::byte> tooMuch = bytes;
    PutAt(tooMuch, bytes.size() - 24 - 4, 1.5f);
    Assert::IsTrue(FaultOf(tooMuch) == Game::PackFault::BadSeaFacets);
    bytes.pop_back();
    Assert::IsTrue(FaultOf(bytes) != Game::PackFault::None);
  }

  TEST_METHOD(TheFacetsOfTheRiverAreAPartOfTheirOwnAndACornerThatIsNoneIsRefused)
  {
    const Game::RiverFacets river{
      .corners = {{.xMeters = -90.0f,
                   .zMeters = 220.0f,
                   .waterMeters = 2.0f,
                   .deepMeters = 0.35f,
                   .flowMetersPerSecond = {-1.5f, 0.5f},
                   .foam = 0.8f},
                  {.xMeters = -90.0f, .zMeters = 221.0f, .waterMeters = 2.0f, .deepMeters = 0.0f, .flowMetersPerSecond = {}, .foam = 0.2f},
                  {.xMeters = -89.0f,
                   .zMeters = 220.0f,
                   .waterMeters = 2.1f,
                   .deepMeters = 0.1f,
                   .flowMetersPerSecond = {-1.0f, 0.0f},
                   .foam = 0.0f}},
      .triangles = {0, 1, 2}};
    std::vector<std::byte> bytes = Game::WritePack({.boxes = BOXES, .riverFacets = &river});
    std::optional<Game::WorldPack> read;
    Assert::IsTrue(Game::ParsePack(bytes, read) == Game::PackFault::None);
    const Game::WorldPack pack = read.value_or(Game::WorldPack{});
    Assert::IsTrue(river.triangles == pack.riverFacets.triangles);
    Assert::AreEqual(river.corners.size(), pack.riverFacets.corners.size());
    const Game::RiverFacetCorner& first = pack.riverFacets.corners.front();
    Assert::AreEqual(-90.0f, first.xMeters);
    Assert::AreEqual(220.0f, first.zMeters);
    Assert::AreEqual(2.0f, first.waterMeters);
    Assert::AreEqual(0.35f, first.deepMeters);
    Assert::AreEqual(-1.5f, first.flowMetersPerSecond.x);
    Assert::AreEqual(0.5f, first.flowMetersPerSecond.y);
    Assert::AreEqual(0.8f, first.foam);

    // The triangle is the file's last 12 bytes, and before it lies the last corner: its foam last, and its depth 12 before that.
    std::vector<std::byte> noCorner = bytes;
    PutAt(noCorner, bytes.size() - 4, std::uint32_t{3});
    Assert::IsTrue(FaultOf(noCorner) == Game::PackFault::BadRiverFacets);
    std::vector<std::byte> noFoam = bytes;
    PutAt(noFoam, bytes.size() - 12 - 4, -0.5f);
    Assert::IsTrue(FaultOf(noFoam) == Game::PackFault::BadRiverFacets);
    std::vector<std::byte> noDepth = bytes;
    PutAt(noDepth, bytes.size() - 12 - 16, -0.5f);
    Assert::IsTrue(FaultOf(noDepth) == Game::PackFault::BadRiverFacets);
    bytes.pop_back();
    Assert::IsTrue(FaultOf(bytes) != Game::PackFault::None);
  }

  TEST_METHOD(WhatGrowsIsAPartOfItsOwnAndAPlantThatIsNoneIsRefused)
  {
    const std::array<Game::PlacedPlant, 2> plants{
      {{.kind = Game::PlantKind::TreeWideB, .placeMeters = {-120.0f, 3.5f, 210.0f}, .turnRadians = 2.5f, .scale = 1.15f},
       {.kind = Game::PlantKind::GrassB, .placeMeters = {64.0f, -1.0f, 90.0f}, .turnRadians = 0.25f, .scale = 1.0f}}};
    // After the parts the other tests count on, so that where those lie stays as it was.
    std::vector<std::byte> bytes = Game::WritePack({.boxes = BOXES, .plants = plants});
    std::optional<Game::WorldPack> read;
    Assert::IsTrue(Game::ParsePack(bytes, read) == Game::PackFault::None);
    const Game::WorldPack pack = read.value_or(Game::WorldPack{});
    Assert::AreEqual(BOXES.size(), pack.boxes.size());
    Assert::AreEqual(plants.size(), pack.plants.size());
    for (std::size_t plant = 0; plant < pack.plants.size(); ++plant)
    {
      Assert::IsTrue(plants.at(plant).kind == pack.plants.at(plant).kind);
      Assert::IsTrue(Same(plants.at(plant).placeMeters, pack.plants.at(plant).placeMeters));
      Assert::AreEqual(plants.at(plant).turnRadians, pack.plants.at(plant).turnRadians);
      Assert::AreEqual(plants.at(plant).scale, pack.plants.at(plant).scale);
    }
    Assert::IsTrue(Game::IsTree(pack.plants.at(0).kind));
    Assert::IsFalse(Game::IsTree(pack.plants.at(1).kind));

    // The last plant is the file's last 24 bytes: its kind, three floats of place, its turn and its size.
    const std::size_t last = bytes.size() - 24;
    std::vector<std::byte> noSize = bytes;
    PutAt(noSize, last + 20, 0.0f);
    Assert::IsTrue(FaultOf(noSize) == Game::PackFault::BadPlants);
    std::vector<std::byte> nowhere = bytes;
    PutAt(nowhere, last + 8, std::numeric_limits<float>::quiet_NaN());
    Assert::IsTrue(FaultOf(nowhere) == Game::PackFault::BadPlants);
    std::vector<std::byte> unknown = bytes;
    PutAt(unknown, last, static_cast<std::uint32_t>(Game::PLANT_KIND_COUNT));
    Assert::IsTrue(FaultOf(unknown) == Game::PackFault::BadPlants);
  }

  TEST_METHOD(TheFacetsOfTheGroundAreAPartOfTheirOwn)
  {
    // After the four parts the other tests count on, so that where those lie stays as it was.
    const std::vector<std::byte> ground = SmallGround();
    std::vector<std::byte> bytes = Game::WritePack({.groundBytes = ground, .facets = FACETS, .triangles = TRIANGLES});
    std::optional<Game::WorldPack> read;
    Assert::IsTrue(Game::ParsePack(bytes, read) == Game::PackFault::None);
    const Game::WorldPack pack = read.value_or(Game::WorldPack{});
    Assert::IsTrue(pack.ground.has_value());
    Assert::AreEqual(TRIANGLES.size(), pack.triangles.size());
    Assert::AreEqual(FACETS.size(), pack.facets.size());
    for (std::size_t facet = 0; facet < pack.facets.size(); ++facet)
    {
      Assert::IsTrue(Same(FACETS.at(facet).first, pack.facets.at(facet).first) &&
                     Same(FACETS.at(facet).second, pack.facets.at(facet).second) &&
                     Same(FACETS.at(facet).third, pack.facets.at(facet).third));
    }

    // A corner that is nowhere is refused in a facet as in any triangle: the last float of the file.
    PutAt(bytes, bytes.size() - sizeof(float), std::numeric_limits<float>::infinity());
    Assert::IsTrue(FaultOf(bytes) == Game::PackFault::BadSolids);
  }

  TEST_METHOD(WhatDoesNotStartAsAPackIsRefused)
  {
    Assert::IsTrue(FaultOf({}) == Game::PackFault::NotAPack);

    std::vector<std::byte> otherLetters = WholePack();
    PutAt(otherLetters, 3, 'R');
    Assert::IsTrue(FaultOf(otherLetters) == Game::PackFault::NotAPack);

    std::vector<std::byte> laterVersion = WholePack();
    PutAt(laterVersion, 4, std::uint32_t{2});
    Assert::IsTrue(FaultOf(laterVersion) == Game::PackFault::NotAPack);

    std::vector<std::byte> cutInTheHeader = WholePack();
    cutInTheHeader.resize(19);
    Assert::IsTrue(FaultOf(cutInTheHeader) == Game::PackFault::NotAPack);
  }

  TEST_METHOD(AListOfPartsThatIsNotTheBytesIsRefused)
  {
    std::vector<std::byte> tooManyParts = WholePack();
    PutAt(tooManyParts, PART_COUNT_AT, std::numeric_limits<std::uint32_t>::max());
    Assert::IsTrue(FaultOf(tooManyParts) == Game::PackFault::BadParts);

    std::vector<std::byte> cutInTheList = WholePack();
    cutInTheList.resize(PARTS_AT - 1);
    Assert::IsTrue(FaultOf(cutInTheList) == Game::PackFault::BadParts);

    std::vector<std::byte> oneByteShort = WholePack();
    oneByteShort.pop_back();
    Assert::IsTrue(FaultOf(oneByteShort) == Game::PackFault::BadParts);

    std::vector<std::byte> oneByteMore = WholePack();
    oneByteMore.push_back(std::byte{0});
    Assert::IsTrue(FaultOf(oneByteMore) == Game::PackFault::BadParts);

    std::vector<std::byte> startsElsewhere = WholePack();
    PutAt(startsElsewhere, FIRST_ENTRY_AT + 4, static_cast<std::uint32_t>(PARTS_AT + 1));
    Assert::IsTrue(FaultOf(startsElsewhere) == Game::PackFault::BadParts);

    std::vector<std::byte> lengthPastTheEnd = WholePack();
    PutAt(lengthPastTheEnd, FIRST_ENTRY_AT + 3 * ENTRY_BYTES + 8, std::numeric_limits<std::uint32_t>::max());
    Assert::IsTrue(FaultOf(lengthPastTheEnd) == Game::PackFault::BadParts);

    // The second part says it is boxes, as the third is.
    std::vector<std::byte> aKindTwice = WholePack();
    PutAt(aKindTwice, FIRST_ENTRY_AT + 2 * ENTRY_BYTES, std::uint32_t{2});
    Assert::IsTrue(FaultOf(aKindTwice) == Game::PackFault::BadParts);
  }

  TEST_METHOD(AGroundThatIsNoGroundIsRefused)
  {
    std::vector<std::byte> pack = WholePack();
    PutAt(pack, PARTS_AT + 8, std::uint32_t{1}); // one sample along X
    Assert::IsTrue(FaultOf(pack) == Game::PackFault::BadGround);
  }

  TEST_METHOD(ASolidThatIsNoSolidIsRefused)
  {
    const std::size_t boxesAt = PARTS_AT + SmallGround().size();

    std::vector<std::byte> notANumber = WholePack();
    PutAt(notANumber, boxesAt, std::numeric_limits<float>::quiet_NaN());
    Assert::IsTrue(FaultOf(notANumber) == Game::PackFault::BadSolids);

    std::vector<std::byte> insideOut = WholePack();
    PutAt(insideOut, boxesAt, 100.0f); // the first box's least X, past its greatest
    Assert::IsTrue(FaultOf(insideOut) == Game::PackFault::BadSolids);

    const std::size_t turnedAt = boxesAt + BOXES.size() * 6 * sizeof(float);
    std::vector<std::byte> lessThanNothingWide = WholePack();
    PutAt(lessThanNothingWide, turnedAt + 3 * sizeof(float), -4.0f);
    Assert::IsTrue(FaultOf(lessThanNothingWide) == Game::PackFault::BadSolids);

    const std::size_t trianglesAt = turnedAt + TURNED_BOXES.size() * 7 * sizeof(float);
    std::vector<std::byte> cornerNowhere = WholePack();
    PutAt(cornerNowhere, trianglesAt + 8 * sizeof(float), std::numeric_limits<float>::infinity());
    Assert::IsTrue(FaultOf(cornerNowhere) == Game::PackFault::BadSolids);

    // A part of boxes that is not a whole number of them: the boxes are said to be the turned box too.
    const std::vector<std::byte> ground = SmallGround();
    std::vector<std::byte> notWhole = Game::WritePack({.groundBytes = ground, .boxes = BOXES, .turnedBoxes = TURNED_BOXES});
    const std::size_t entriesEnd = FIRST_ENTRY_AT + 3 * ENTRY_BYTES;
    PutAt(notWhole, PART_COUNT_AT, std::uint32_t{2});
    notWhole.erase(notWhole.begin() + static_cast<std::ptrdiff_t>(entriesEnd - ENTRY_BYTES),
                   notWhole.begin() + static_cast<std::ptrdiff_t>(entriesEnd));
    PutAt(notWhole, FIRST_ENTRY_AT + 4, static_cast<std::uint32_t>(entriesEnd - ENTRY_BYTES));
    PutAt(notWhole, FIRST_ENTRY_AT + ENTRY_BYTES + 4, static_cast<std::uint32_t>(entriesEnd - ENTRY_BYTES + ground.size()));
    PutAt(notWhole, FIRST_ENTRY_AT + ENTRY_BYTES + 8, static_cast<std::uint32_t>((BOXES.size() * 6 + 7) * sizeof(float)));
    Assert::IsTrue(FaultOf(notWhole) == Game::PackFault::BadSolids);
  }

  TEST_METHOD(APartOfAKindNobodyKnowsIsPassedOver)
  {
    // A pack of boxes, and after them eight bytes of textures and three of a kind from some later writer.
    std::vector<std::byte> pack;
    for (const char letter : {'V', 'D', 'P', 'K'})
    {
      Put(pack, letter);
    }
    Put(pack, std::uint32_t{1});
    Put(pack, std::int32_t{0});
    Put(pack, std::int32_t{0});
    Put(pack, std::uint32_t{3});
    const std::uint32_t partsAt = 20 + 3 * 12;
    const auto boxBytes = static_cast<std::uint32_t>(BOXES.size() * sizeof(Game::Box));
    Put(pack, std::uint32_t{2});
    Put(pack, partsAt);
    Put(pack, boxBytes);
    Put(pack, std::uint32_t{5});
    Put(pack, partsAt + boxBytes);
    Put(pack, std::uint32_t{8});
    Put(pack, std::uint32_t{4242});
    Put(pack, partsAt + boxBytes + 8);
    Put(pack, std::uint32_t{3});
    for (const Game::Box& box : BOXES)
    {
      Put(pack, box);
    }
    pack.resize(pack.size() + 11);

    std::optional<Game::WorldPack> read;
    Assert::IsTrue(Game::ParsePack(pack, read) == Game::PackFault::None);
    Assert::AreEqual(BOXES.size(), read.value_or(Game::WorldPack{}).boxes.size());
  }

  TEST_METHOD(AFileThatIsNotThereCannotBeOpened)
  {
    std::optional<Game::WorldPack> pack;
    Assert::IsTrue(Game::LoadPack("NoSuchSquare.pack", pack) == Game::PackFault::CannotOpen);
    Assert::IsFalse(pack.has_value());
  }
};

} // namespace GameCommonTests
