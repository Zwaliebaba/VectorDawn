#include "pch.h"

#include "GroundFile.h"

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <utility>

namespace Game
{

namespace
{

constexpr std::array<char, 4> MAGIC = {'V', 'D', 'G', 'R'};
constexpr std::uint32_t VERSION = 1;
constexpr std::size_t HEADER_BYTES = 36;
// A ground of one cell is the smallest there is. The largest is far more than a piece of land is drawn
// with, and keeps a wrong number in a header from asking for all the memory there is.
constexpr std::uint32_t FEWEST_SAMPLES = 2;
constexpr std::uint32_t MOST_SAMPLES = 4097;

static_assert(std::endian::native == std::endian::little, "The ground file is read as the bytes lie.");

template <typename T> [[nodiscard]] T ReadAt(std::span<const std::byte> _bytes, std::size_t _offset) noexcept
{
  T value{};
  std::memcpy(&value, _bytes.data() + _offset, sizeof(T));
  return value;
}

// The next run of characters that are not blanks, taken off the front of `_line`.
[[nodiscard]] std::string_view NextWord(std::string_view& _line) noexcept
{
  constexpr std::string_view BLANKS = " \t\r";
  const std::size_t first = _line.find_first_not_of(BLANKS);
  if (first == std::string_view::npos)
  {
    _line = {};
    return {};
  }
  const std::size_t end = std::min(_line.find_first_of(BLANKS, first), _line.size());
  const std::string_view word = _line.substr(first, end - first);
  _line.remove_prefix(end);
  return word;
}

template <typename T> [[nodiscard]] bool ReadNumber(std::string_view _word, T& _outNumber) noexcept
{
  if (_word.empty())
  {
    return false;
  }
  const char* const first = &_word.front();
  const char* const end = first + _word.size();
  const std::from_chars_result result = std::from_chars(first, end, _outNumber);
  return result.ec == std::errc{} && result.ptr == end;
}

} // namespace

GroundFault ParseGround(std::span<const std::byte> _bytes, std::optional<Heightfield>& _outGround)
{
  _outGround.reset();
  if (_bytes.size() < HEADER_BYTES || std::memcmp(_bytes.data(), MAGIC.data(), MAGIC.size()) != 0 ||
      ReadAt<std::uint32_t>(_bytes, 4) != VERSION)
  {
    return GroundFault::NotAGround;
  }
  const auto samplesX = ReadAt<std::uint32_t>(_bytes, 8);
  const auto samplesZ = ReadAt<std::uint32_t>(_bytes, 12);
  const auto spacingMeters = ReadAt<float>(_bytes, 16);
  const auto firstXMeters = ReadAt<float>(_bytes, 20);
  const auto firstZMeters = ReadAt<float>(_bytes, 24);
  const auto lowestMeters = ReadAt<float>(_bytes, 28);
  const auto stepMeters = ReadAt<float>(_bytes, 32);
  if (samplesX < FEWEST_SAMPLES || samplesX > MOST_SAMPLES || samplesZ < FEWEST_SAMPLES || samplesZ > MOST_SAMPLES ||
      !std::isfinite(spacingMeters) || spacingMeters <= 0.0f || !std::isfinite(firstXMeters) || !std::isfinite(firstZMeters))
  {
    return GroundFault::BadSize;
  }
  if (!std::isfinite(lowestMeters) || !std::isfinite(stepMeters))
  {
    return GroundFault::BadHeights;
  }
  const std::size_t sampleCount = static_cast<std::size_t>(samplesX) * static_cast<std::size_t>(samplesZ);
  if (_bytes.size() - HEADER_BYTES != sampleCount * sizeof(std::uint16_t))
  {
    return GroundFault::WrongLength;
  }

  std::vector<float> heightsMeters;
  heightsMeters.reserve(sampleCount);
  for (std::size_t sample = 0; sample < sampleCount; ++sample)
  {
    const auto steps = ReadAt<std::uint16_t>(_bytes, HEADER_BYTES + sample * sizeof(std::uint16_t));
    const float heightMeters = lowestMeters + static_cast<float>(steps) * stepMeters;
    if (!std::isfinite(heightMeters))
    {
      return GroundFault::BadHeights;
    }
    heightsMeters.push_back(heightMeters);
  }
  _outGround.emplace(Heightfield::Desc{.cellsX = samplesX - 1,
                                       .cellsZ = samplesZ - 1,
                                       .spacingMeters = spacingMeters,
                                       .originXMeters = firstXMeters,
                                       .originZMeters = firstZMeters},
                     std::move(heightsMeters));
  return GroundFault::None;
}

std::vector<GroundPlace> ParsePlaces(std::string_view _text)
{
  std::vector<GroundPlace> places;
  while (!_text.empty())
  {
    const std::size_t lineEnd = std::min(_text.find('\n'), _text.size());
    std::string_view line = _text.substr(0, lineEnd);
    _text.remove_prefix(std::min(lineEnd + 1, _text.size()));

    const std::string_view name = NextWord(line);
    GroundPlace place;
    std::uint32_t quarterTurns = 0;
    if (name.empty() || !ReadNumber(NextWord(line), place.xMeters) || !ReadNumber(NextWord(line), place.zMeters) ||
        !ReadNumber(NextWord(line), quarterTurns) || !NextWord(line).empty() || !std::isfinite(place.xMeters) ||
        !std::isfinite(place.zMeters))
    {
      continue;
    }
    const std::size_t dot = std::min(name.find('.'), name.size());
    place.kind = name.substr(0, dot);
    if (dot == name.size() || !ReadNumber(name.substr(dot + 1), place.number))
    {
      place.number = 0;
    }
    place.quarterTurns = static_cast<std::uint8_t>(quarterTurns % 4U);
    places.push_back(std::move(place));
  }
  return places;
}

namespace
{

// The whole of a file, or nothing when it cannot be read.
[[nodiscard]] std::optional<std::vector<char>> ReadFile(const std::filesystem::path& _path)
{
  std::ifstream file(_path, std::ios::binary | std::ios::ate);
  if (!file)
  {
    return std::nullopt;
  }
  const std::streamsize byteCount = file.tellg();
  if (byteCount < 0)
  {
    return std::nullopt;
  }
  std::vector<char> bytes(static_cast<std::size_t>(byteCount));
  file.seekg(0);
  if (byteCount > 0 && !file.read(bytes.data(), byteCount))
  {
    return std::nullopt;
  }
  return bytes;
}

} // namespace

GroundFault LoadGround(const std::filesystem::path& _path, std::optional<Heightfield>& _outGround)
{
  _outGround.reset();
  const std::optional<std::vector<char>> bytes = ReadFile(_path);
  if (!bytes.has_value())
  {
    return GroundFault::CannotOpen;
  }
  return ParseGround(std::as_bytes(std::span<const char>(*bytes)), _outGround);
}

std::vector<GroundPlace> LoadPlaces(const std::filesystem::path& _path)
{
  const std::optional<std::vector<char>> bytes = ReadFile(_path);
  if (!bytes.has_value())
  {
    return {};
  }
  return ParsePlaces(std::string_view(bytes->data(), bytes->size()));
}

} // namespace Game
