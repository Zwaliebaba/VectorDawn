#include "pch.h"

#include "WorldPack.h"

#include "ByteReader.h"
#include "ByteWriter.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <utility>

namespace Game
{

namespace
{

constexpr std::array<char, 4> MAGIC = {'V', 'D', 'P', 'K'};
constexpr std::uint32_t VERSION = 1;
constexpr std::size_t HEADER_BYTES = 20;
constexpr std::size_t PART_ENTRY_BYTES = 12;
// Far more parts than there are kinds, and few enough that a wrong number in a header asks for nothing.
constexpr std::uint32_t MOST_PARTS = 64;

constexpr std::size_t BOX_BYTES = 6 * sizeof(float);
constexpr std::size_t TURNED_BOX_BYTES = 7 * sizeof(float);
constexpr std::size_t TRIANGLE_BYTES = 9 * sizeof(float);
constexpr std::size_t PLANT_BYTES = sizeof(std::uint32_t) + 5 * sizeof(float);
constexpr std::size_t FALL_BYTES = 10 * sizeof(float);
constexpr std::size_t RIVER_POINT_BYTES = 4 * sizeof(float);
constexpr std::size_t SEA_CORNER_BYTES = 3 * sizeof(float);
constexpr std::size_t RIVER_CORNER_BYTES = 7 * sizeof(float);
// More than any river has, so that a wrong number is noticed.
constexpr float DEEPEST_RIVER_METERS = 100.0f;
constexpr float MOST_RIVER_FOAM = 10.0f;

static_assert(std::endian::native == std::endian::little, "The pack is read as the bytes lie.");

struct PartEntry
{
  std::uint32_t kind = 0;
  std::uint32_t offset = 0;
  std::uint32_t bytes = 0;
};

[[nodiscard]] DirectX::XMFLOAT3 ReadPoint(Neuron::ByteReader& _reader) noexcept
{
  const float x = _reader.ReadFloat();
  const float y = _reader.ReadFloat();
  const float z = _reader.ReadFloat();
  return {x, y, z};
}

[[nodiscard]] bool IsAPoint(const DirectX::XMFLOAT3& _point) noexcept
{
  return std::isfinite(_point.x) && std::isfinite(_point.y) && std::isfinite(_point.z);
}

void WritePoint(Neuron::ByteWriter& _writer, const DirectX::XMFLOAT3& _point)
{
  _writer.WriteFloat(_point.x);
  _writer.WriteFloat(_point.y);
  _writer.WriteFloat(_point.z);
}

[[nodiscard]] bool ReadBoxes(std::span<const std::byte> _bytes, std::vector<Box>& _outBoxes)
{
  if (_bytes.size() % BOX_BYTES != 0)
  {
    return false;
  }
  Neuron::ByteReader reader(_bytes);
  _outBoxes.reserve(_bytes.size() / BOX_BYTES);
  for (std::size_t at = 0; at < _bytes.size(); at += BOX_BYTES)
  {
    const Box box{.min = ReadPoint(reader), .max = ReadPoint(reader)};
    if (!IsAPoint(box.min) || !IsAPoint(box.max) || box.min.x > box.max.x || box.min.y > box.max.y || box.min.z > box.max.z)
    {
      return false;
    }
    _outBoxes.push_back(box);
  }
  return reader.OkAndDone();
}

[[nodiscard]] bool ReadTurnedBoxes(std::span<const std::byte> _bytes, std::vector<TurnedBox>& _outBoxes)
{
  if (_bytes.size() % TURNED_BOX_BYTES != 0)
  {
    return false;
  }
  Neuron::ByteReader reader(_bytes);
  _outBoxes.reserve(_bytes.size() / TURNED_BOX_BYTES);
  for (std::size_t at = 0; at < _bytes.size(); at += TURNED_BOX_BYTES)
  {
    TurnedBox box;
    box.centerMeters = ReadPoint(reader);
    box.halfMeters = ReadPoint(reader);
    box.yawRadians = reader.ReadFloat();
    if (!IsAPoint(box.centerMeters) || !IsAPoint(box.halfMeters) || !std::isfinite(box.yawRadians) || box.halfMeters.x < 0.0f ||
        box.halfMeters.y < 0.0f || box.halfMeters.z < 0.0f)
    {
      return false;
    }
    _outBoxes.push_back(box);
  }
  return reader.OkAndDone();
}

[[nodiscard]] bool ReadTriangles(std::span<const std::byte> _bytes, std::vector<SolidTriangle>& _outTriangles)
{
  if (_bytes.size() % TRIANGLE_BYTES != 0)
  {
    return false;
  }
  Neuron::ByteReader reader(_bytes);
  _outTriangles.reserve(_bytes.size() / TRIANGLE_BYTES);
  for (std::size_t at = 0; at < _bytes.size(); at += TRIANGLE_BYTES)
  {
    SolidTriangle triangle;
    triangle.first = ReadPoint(reader);
    triangle.second = ReadPoint(reader);
    triangle.third = ReadPoint(reader);
    if (!IsAPoint(triangle.first) || !IsAPoint(triangle.second) || !IsAPoint(triangle.third))
    {
      return false;
    }
    _outTriangles.push_back(triangle);
  }
  return reader.OkAndDone();
}

[[nodiscard]] bool ReadPlants(std::span<const std::byte> _bytes, std::vector<PlacedPlant>& _outPlants)
{
  if (_bytes.size() % PLANT_BYTES != 0)
  {
    return false;
  }
  Neuron::ByteReader reader(_bytes);
  _outPlants.reserve(_bytes.size() / PLANT_BYTES);
  for (std::size_t at = 0; at < _bytes.size(); at += PLANT_BYTES)
  {
    const std::uint32_t kind = reader.ReadU32();
    PlacedPlant plant;
    plant.placeMeters = ReadPoint(reader);
    plant.turnRadians = reader.ReadFloat();
    plant.scale = reader.ReadFloat();
    // A kind this game has no model for, a place that is nowhere, and a size of nothing or less are not plants.
    if (kind >= PLANT_KIND_COUNT || !IsAPoint(plant.placeMeters) || !std::isfinite(plant.turnRadians) || !std::isfinite(plant.scale) ||
        plant.scale <= 0.0f)
    {
      return false;
    }
    plant.kind = static_cast<PlantKind>(kind);
    _outPlants.push_back(plant);
  }
  return reader.OkAndDone();
}

[[nodiscard]] bool ReadFalls(std::span<const std::byte> _bytes, std::vector<Fall>& _outFalls)
{
  if (_bytes.size() % FALL_BYTES != 0)
  {
    return false;
  }
  Neuron::ByteReader reader(_bytes);
  _outFalls.reserve(_bytes.size() / FALL_BYTES);
  for (std::size_t at = 0; at < _bytes.size(); at += FALL_BYTES)
  {
    Fall fall;
    fall.lipMeters = ReadPoint(reader);
    fall.along = {reader.ReadFloat(), reader.ReadFloat()};
    fall.outward = {reader.ReadFloat(), reader.ReadFloat()};
    fall.halfWidthMeters = reader.ReadFloat();
    fall.runMeters = reader.ReadFloat();
    fall.footMeters = reader.ReadFloat();
    // A fall is somewhere, has a width, comes down, and its two directions are directions.
    const auto isDirection = [](const DirectX::XMFLOAT2& _way)
    { return std::isfinite(_way.x) && std::isfinite(_way.y) && std::abs(std::hypot(_way.x, _way.y) - 1.0f) < 1.0e-3f; };
    if (!IsAPoint(fall.lipMeters) || !isDirection(fall.along) || !isDirection(fall.outward) || !std::isfinite(fall.halfWidthMeters) ||
        fall.halfWidthMeters <= 0.0f || !std::isfinite(fall.runMeters) || fall.runMeters < 0.0f || !std::isfinite(fall.footMeters) ||
        fall.footMeters >= fall.lipMeters.y)
    {
      return false;
    }
    _outFalls.push_back(fall);
  }
  return reader.OkAndDone();
}

[[nodiscard]] bool ReadRiver(std::span<const std::byte> _bytes, std::vector<RiverPoint>& _outRiver)
{
  if (_bytes.size() % RIVER_POINT_BYTES != 0)
  {
    return false;
  }
  Neuron::ByteReader reader(_bytes);
  _outRiver.reserve(_bytes.size() / RIVER_POINT_BYTES);
  for (std::size_t at = 0; at < _bytes.size(); at += RIVER_POINT_BYTES)
  {
    RiverPoint point;
    point.xMeters = reader.ReadFloat();
    point.zMeters = reader.ReadFloat();
    point.halfWidthMeters = reader.ReadFloat();
    point.waterMeters = reader.ReadFloat();
    // A point is somewhere, the river has a width there, and water never climbs.
    if (!std::isfinite(point.xMeters) || !std::isfinite(point.zMeters) || !std::isfinite(point.halfWidthMeters) ||
        point.halfWidthMeters <= 0.0f || !std::isfinite(point.waterMeters) ||
        (!_outRiver.empty() && point.waterMeters > _outRiver.back().waterMeters))
    {
      return false;
    }
    _outRiver.push_back(point);
  }
  // One point is no river.
  return reader.OkAndDone() && _outRiver.size() >= 2;
}

[[nodiscard]] bool ReadSeaFacets(std::span<const std::byte> _bytes, SeaFacets& _outSea)
{
  Neuron::ByteReader reader(_bytes);
  const std::uint32_t cornerCount = reader.ReadU32();
  const std::size_t cornerBytes = std::size_t{cornerCount} * SEA_CORNER_BYTES;
  if (_bytes.size() < sizeof(std::uint32_t) + cornerBytes)
  {
    return false;
  }
  const std::size_t triangleBytes = _bytes.size() - sizeof(std::uint32_t) - cornerBytes;
  if (triangleBytes == 0 || triangleBytes % (3 * sizeof(std::uint32_t)) != 0)
  {
    return false;
  }
  _outSea.corners.reserve(cornerCount);
  for (std::uint32_t corner = 0; corner < cornerCount; ++corner)
  {
    SeaCorner read;
    read.xMeters = reader.ReadFloat();
    read.zMeters = reader.ReadFloat();
    read.swellShare = reader.ReadFloat();
    if (!std::isfinite(read.xMeters) || !std::isfinite(read.zMeters) || !(read.swellShare >= 0.0f && read.swellShare <= 1.0f))
    {
      return false;
    }
    _outSea.corners.push_back(read);
  }
  const std::size_t numbers = triangleBytes / sizeof(std::uint32_t);
  _outSea.triangles.reserve(numbers);
  for (std::size_t number = 0; number < numbers; ++number)
  {
    const std::uint32_t corner = reader.ReadU32();
    if (corner >= cornerCount)
    {
      return false;
    }
    _outSea.triangles.push_back(corner);
  }
  return reader.OkAndDone();
}

[[nodiscard]] bool ReadRiverFacets(std::span<const std::byte> _bytes, RiverFacets& _outRiver)
{
  Neuron::ByteReader reader(_bytes);
  const std::uint32_t cornerCount = reader.ReadU32();
  const std::size_t cornerBytes = std::size_t{cornerCount} * RIVER_CORNER_BYTES;
  if (_bytes.size() < sizeof(std::uint32_t) + cornerBytes)
  {
    return false;
  }
  const std::size_t triangleBytes = _bytes.size() - sizeof(std::uint32_t) - cornerBytes;
  if (triangleBytes == 0 || triangleBytes % (3 * sizeof(std::uint32_t)) != 0)
  {
    return false;
  }
  _outRiver.corners.reserve(cornerCount);
  for (std::uint32_t corner = 0; corner < cornerCount; ++corner)
  {
    RiverFacetCorner read;
    read.xMeters = reader.ReadFloat();
    read.zMeters = reader.ReadFloat();
    read.waterMeters = reader.ReadFloat();
    read.deepMeters = reader.ReadFloat();
    read.flowMetersPerSecond.x = reader.ReadFloat();
    read.flowMetersPerSecond.y = reader.ReadFloat();
    read.foam = reader.ReadFloat();
    if (!IsAPoint({read.xMeters, read.waterMeters, read.zMeters}) || !std::isfinite(read.flowMetersPerSecond.x) ||
        !std::isfinite(read.flowMetersPerSecond.y) || !(read.deepMeters >= 0.0f && read.deepMeters <= DEEPEST_RIVER_METERS) ||
        !(read.foam >= 0.0f && read.foam <= MOST_RIVER_FOAM))
    {
      return false;
    }
    _outRiver.corners.push_back(read);
  }
  const std::size_t numbers = triangleBytes / sizeof(std::uint32_t);
  _outRiver.triangles.reserve(numbers);
  for (std::size_t number = 0; number < numbers; ++number)
  {
    const std::uint32_t corner = reader.ReadU32();
    if (corner >= cornerCount)
    {
      return false;
    }
    _outRiver.triangles.push_back(corner);
  }
  return reader.OkAndDone();
}

} // namespace

std::vector<std::byte> WritePack(const WorldPackParts& _parts)
{
  std::vector<std::byte> boxes;
  std::vector<std::byte> turnedBoxes;
  std::vector<std::byte> triangles;
  std::vector<std::byte> facets;
  std::vector<std::byte> plants;
  {
    plants.reserve(_parts.plants.size() * PLANT_BYTES);
    Neuron::ByteWriter writer(plants);
    for (const PlacedPlant& plant : _parts.plants)
    {
      writer.WriteU32(std::uint32_t{std::to_underlying(plant.kind)});
      WritePoint(writer, plant.placeMeters);
      writer.WriteFloat(plant.turnRadians);
      writer.WriteFloat(plant.scale);
    }
  }
  {
    facets.reserve(_parts.facets.size() * TRIANGLE_BYTES);
    Neuron::ByteWriter writer(facets);
    for (const SolidTriangle& facet : _parts.facets)
    {
      WritePoint(writer, facet.first);
      WritePoint(writer, facet.second);
      WritePoint(writer, facet.third);
    }
  }
  {
    boxes.reserve(_parts.boxes.size() * BOX_BYTES);
    Neuron::ByteWriter writer(boxes);
    for (const Box& box : _parts.boxes)
    {
      WritePoint(writer, box.min);
      WritePoint(writer, box.max);
    }
  }
  {
    turnedBoxes.reserve(_parts.turnedBoxes.size() * TURNED_BOX_BYTES);
    Neuron::ByteWriter writer(turnedBoxes);
    for (const TurnedBox& box : _parts.turnedBoxes)
    {
      WritePoint(writer, box.centerMeters);
      WritePoint(writer, box.halfMeters);
      writer.WriteFloat(box.yawRadians);
    }
  }
  {
    triangles.reserve(_parts.triangles.size() * TRIANGLE_BYTES);
    Neuron::ByteWriter writer(triangles);
    for (const SolidTriangle& triangle : _parts.triangles)
    {
      WritePoint(writer, triangle.first);
      WritePoint(writer, triangle.second);
      WritePoint(writer, triangle.third);
    }
  }

  struct Part
  {
    PackPart kind = PackPart::Ground;
    std::span<const std::byte> bytes;
  };
  std::vector<std::byte> sea;
  if (_parts.seaMeters.has_value())
  {
    Neuron::ByteWriter writer(sea);
    writer.WriteFloat(*_parts.seaMeters);
  }
  std::vector<std::byte> falls;
  {
    falls.reserve(_parts.falls.size() * FALL_BYTES);
    Neuron::ByteWriter writer(falls);
    for (const Fall& fall : _parts.falls)
    {
      for (const float value : {fall.lipMeters.x, fall.lipMeters.y, fall.lipMeters.z, fall.along.x, fall.along.y, fall.outward.x,
                                fall.outward.y, fall.halfWidthMeters, fall.runMeters, fall.footMeters})
      {
        writer.WriteFloat(value);
      }
    }
  }
  std::vector<std::byte> river;
  {
    river.reserve(_parts.river.size() * RIVER_POINT_BYTES);
    Neuron::ByteWriter writer(river);
    for (const RiverPoint& point : _parts.river)
    {
      writer.WriteFloat(point.xMeters);
      writer.WriteFloat(point.zMeters);
      writer.WriteFloat(point.halfWidthMeters);
      writer.WriteFloat(point.waterMeters);
    }
  }
  std::vector<std::byte> seaFacets;
  if (_parts.seaFacets != nullptr && !_parts.seaFacets->IsEmpty())
  {
    seaFacets.reserve(sizeof(std::uint32_t) + _parts.seaFacets->corners.size() * SEA_CORNER_BYTES +
                      _parts.seaFacets->triangles.size() * sizeof(std::uint32_t));
    Neuron::ByteWriter writer(seaFacets);
    writer.WriteU32(static_cast<std::uint32_t>(_parts.seaFacets->corners.size()));
    for (const SeaCorner& corner : _parts.seaFacets->corners)
    {
      writer.WriteFloat(corner.xMeters);
      writer.WriteFloat(corner.zMeters);
      writer.WriteFloat(corner.swellShare);
    }
    for (const std::uint32_t corner : _parts.seaFacets->triangles)
    {
      writer.WriteU32(corner);
    }
  }
  std::vector<std::byte> riverFacets;
  if (_parts.riverFacets != nullptr && !_parts.riverFacets->IsEmpty())
  {
    riverFacets.reserve(sizeof(std::uint32_t) + _parts.riverFacets->corners.size() * RIVER_CORNER_BYTES +
                        _parts.riverFacets->triangles.size() * sizeof(std::uint32_t));
    Neuron::ByteWriter writer(riverFacets);
    writer.WriteU32(static_cast<std::uint32_t>(_parts.riverFacets->corners.size()));
    for (const RiverFacetCorner& corner : _parts.riverFacets->corners)
    {
      writer.WriteFloat(corner.xMeters);
      writer.WriteFloat(corner.zMeters);
      writer.WriteFloat(corner.waterMeters);
      writer.WriteFloat(corner.deepMeters);
      writer.WriteFloat(corner.flowMetersPerSecond.x);
      writer.WriteFloat(corner.flowMetersPerSecond.y);
      writer.WriteFloat(corner.foam);
    }
    for (const std::uint32_t corner : _parts.riverFacets->triangles)
    {
      writer.WriteU32(corner);
    }
  }
  const std::array<Part, 11> all{{{.kind = PackPart::Ground, .bytes = _parts.groundBytes},
                                  {.kind = PackPart::Boxes, .bytes = boxes},
                                  {.kind = PackPart::TurnedBoxes, .bytes = turnedBoxes},
                                  {.kind = PackPart::Triangles, .bytes = triangles},
                                  {.kind = PackPart::Facets, .bytes = facets},
                                  {.kind = PackPart::Plants, .bytes = plants},
                                  {.kind = PackPart::Sea, .bytes = sea},
                                  {.kind = PackPart::Falls, .bytes = falls},
                                  {.kind = PackPart::River, .bytes = river},
                                  {.kind = PackPart::SeaFacets, .bytes = seaFacets},
                                  {.kind = PackPart::RiverFacets, .bytes = riverFacets}}};
  const auto count = static_cast<std::uint32_t>(std::ranges::count_if(all, [](const Part& _part) { return !_part.bytes.empty(); }));

  std::vector<std::byte> bytes;
  Neuron::ByteWriter writer(bytes);
  for (const char letter : MAGIC)
  {
    writer.WriteU8(static_cast<std::uint8_t>(letter));
  }
  writer.WriteU32(VERSION);
  writer.WriteU32(std::bit_cast<std::uint32_t>(_parts.square.x));
  writer.WriteU32(std::bit_cast<std::uint32_t>(_parts.square.z));
  writer.WriteU32(count);
  std::size_t offset = HEADER_BYTES + std::size_t{count} * PART_ENTRY_BYTES;
  for (const Part& part : all)
  {
    if (!part.bytes.empty())
    {
      writer.WriteU32(std::to_underlying(part.kind));
      writer.WriteU32(static_cast<std::uint32_t>(offset));
      writer.WriteU32(static_cast<std::uint32_t>(part.bytes.size()));
      offset += part.bytes.size();
    }
  }
  for (const Part& part : all)
  {
    bytes.insert(bytes.end(), part.bytes.begin(), part.bytes.end());
  }
  return bytes;
}

PackFault ParsePack(std::span<const std::byte> _bytes, std::optional<WorldPack>& _outPack)
{
  _outPack.reset();
  if (_bytes.size() < HEADER_BYTES || std::memcmp(_bytes.data(), MAGIC.data(), MAGIC.size()) != 0)
  {
    return PackFault::NotAPack;
  }
  Neuron::ByteReader header(_bytes.subspan(MAGIC.size()));
  if (header.ReadU32() != VERSION)
  {
    return PackFault::NotAPack;
  }
  WorldPack pack;
  pack.square.x = std::bit_cast<std::int32_t>(header.ReadU32());
  pack.square.z = std::bit_cast<std::int32_t>(header.ReadU32());
  const std::uint32_t count = header.ReadU32();
  if (count > MOST_PARTS || _bytes.size() - HEADER_BYTES < std::size_t{count} * PART_ENTRY_BYTES)
  {
    return PackFault::BadParts;
  }

  // The parts lie one after another from the end of the list to the end of the file, and no kind comes twice.
  std::vector<PartEntry> entries;
  entries.reserve(count);
  std::size_t expected = HEADER_BYTES + std::size_t{count} * PART_ENTRY_BYTES;
  for (std::uint32_t part = 0; part < count; ++part)
  {
    const PartEntry entry{.kind = header.ReadU32(), .offset = header.ReadU32(), .bytes = header.ReadU32()};
    const bool twice = std::ranges::any_of(entries, [&entry](const PartEntry& _other) { return _other.kind == entry.kind; });
    if (twice || entry.bytes == 0 || entry.offset != expected || _bytes.size() - expected < entry.bytes)
    {
      return PackFault::BadParts;
    }
    expected += entry.bytes;
    entries.push_back(entry);
  }
  if (!header.Ok() || expected != _bytes.size())
  {
    return PackFault::BadParts;
  }

  for (const PartEntry& entry : entries)
  {
    const std::span<const std::byte> part = _bytes.subspan(entry.offset, entry.bytes);
    switch (entry.kind)
    {
    case std::to_underlying(PackPart::Ground):
      if (ParseGround(part, pack.ground) != GroundFault::None)
      {
        return PackFault::BadGround;
      }
      break;
    case std::to_underlying(PackPart::Boxes):
      if (!ReadBoxes(part, pack.boxes))
      {
        return PackFault::BadSolids;
      }
      break;
    case std::to_underlying(PackPart::TurnedBoxes):
      if (!ReadTurnedBoxes(part, pack.turnedBoxes))
      {
        return PackFault::BadSolids;
      }
      break;
    case std::to_underlying(PackPart::Triangles):
      if (!ReadTriangles(part, pack.triangles))
      {
        return PackFault::BadSolids;
      }
      break;
    case std::to_underlying(PackPart::Facets):
      if (!ReadTriangles(part, pack.facets))
      {
        return PackFault::BadSolids;
      }
      break;
    case std::to_underlying(PackPart::Plants):
      if (!ReadPlants(part, pack.plants))
      {
        return PackFault::BadPlants;
      }
      break;
    case std::to_underlying(PackPart::Sea):
    {
      Neuron::ByteReader reader(part);
      const float seaMeters = reader.ReadFloat();
      if (!reader.OkAndDone() || !std::isfinite(seaMeters))
      {
        return PackFault::BadSea;
      }
      pack.seaMeters = seaMeters;
      break;
    }
    case std::to_underlying(PackPart::Falls):
      if (!ReadFalls(part, pack.falls))
      {
        return PackFault::BadFalls;
      }
      break;
    case std::to_underlying(PackPart::River):
      if (!ReadRiver(part, pack.river))
      {
        return PackFault::BadRiver;
      }
      break;
    case std::to_underlying(PackPart::SeaFacets):
      if (!ReadSeaFacets(part, pack.seaFacets))
      {
        return PackFault::BadSeaFacets;
      }
      break;
    case std::to_underlying(PackPart::RiverFacets):
      if (!ReadRiverFacets(part, pack.riverFacets))
      {
        return PackFault::BadRiverFacets;
      }
      break;
    default:
      break; // textures, kept for later, or a kind from a later writer: passed over
    }
  }
  _outPack.emplace(std::move(pack));
  return PackFault::None;
}

PackFault LoadPack(const std::filesystem::path& _path, std::optional<WorldPack>& _outPack)
{
  _outPack.reset();
  std::ifstream file(_path, std::ios::binary);
  if (!file)
  {
    return PackFault::CannotOpen;
  }
  const std::vector<char> characters{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
  return ParsePack(std::as_bytes(std::span(characters)), _outPack);
}

} // namespace Game
