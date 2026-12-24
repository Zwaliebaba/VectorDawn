#include "pch.h"

#include "Save.h"

#include <charconv>
#include <fstream>
#include <iterator>
#include <optional>
#include <system_error>

namespace Game
{

namespace
{

constexpr std::string_view FIRST_LINE = "VectorDawn save 1";
constexpr std::string_view MONEY_WORD = "money ";
constexpr std::string_view MODULE_WORD = "module ";
constexpr std::string_view TRIPS_WORD = "gatetrips ";
constexpr std::string_view ISLAND_WORD = "nextisland ";

// A module by the name it has in a save. The names are part of the format: they do not change.
[[nodiscard]] constexpr std::string_view NameOf(ModuleKind _kind) noexcept
{
  return _kind == ModuleKind::Overcharge ? "overcharge" : "jumpjet";
}
// A save is a few lines. A file larger than this is not one, and is not read.
constexpr std::uintmax_t LARGEST_SAVE_BYTES = 4096;

// The next line of `_text`, without its end, and `_text` without that line.
[[nodiscard]] std::string_view TakeLine(std::string_view& _text) noexcept
{
  const std::size_t end = _text.find('\n');
  std::string_view line = _text.substr(0, end);
  _text.remove_prefix(end == std::string_view::npos ? _text.size() : end + 1);
  if (!line.empty() && line.back() == '\r')
  {
    line.remove_suffix(1);
  }
  return line;
}

// A whole number up to 255 and nothing after it.
[[nodiscard]] std::optional<std::uint8_t> SmallNumberOf(std::string_view _text) noexcept
{
  std::uint8_t number = 0;
  const std::from_chars_result result = std::from_chars(_text.data(), _text.data() + _text.size(), number);
  return result.ec == std::errc() && result.ptr == _text.data() + _text.size() ? std::optional(number) : std::nullopt;
}

} // namespace

std::string WriteSaveText(const Save& _save)
{
  std::string text(FIRST_LINE);
  text += '\n';
  text += MONEY_WORD;
  text += std::to_string(_save.money);
  text += '\n';
  for (const ModuleKind kind : MODULES_FOR_SALE)
  {
    if (Owns(_save.modules, kind))
    {
      text += MODULE_WORD;
      text += NameOf(kind);
      text += '\n';
    }
  }
  // Both or neither: trips without an island are from when there was one island (see `ParseSave`).
  if (_save.gateTrips != FIRST_GATE_TRIPS || _save.nextIsland != 0)
  {
    text += TRIPS_WORD;
    text += std::to_string(_save.gateTrips);
    text += '\n';
    text += ISLAND_WORD;
    text += std::to_string(_save.nextIsland);
    text += '\n';
  }
  return text;
}

Save ParseSave(std::string_view _text) noexcept
{
  Save save;
  bool hasTrips = false;
  bool hasIsland = false;
  if (TakeLine(_text) != FIRST_LINE)
  {
    return save;
  }
  while (!_text.empty())
  {
    const std::string_view line = TakeLine(_text);
    if (line.starts_with(MONEY_WORD))
    {
      const std::string_view number = line.substr(MONEY_WORD.size());
      std::uint32_t money = 0;
      const std::from_chars_result result = std::from_chars(number.data(), number.data() + number.size(), money);
      if (result.ec == std::errc() && result.ptr == number.data() + number.size())
      {
        save.money = money;
      }
    }
    else if (line.starts_with(TRIPS_WORD))
    {
      if (const std::optional<std::uint8_t> trips = SmallNumberOf(line.substr(TRIPS_WORD.size()));
          trips.has_value() && *trips <= MOST_GATE_TRIPS)
      {
        save.gateTrips = *trips;
        hasTrips = true;
      }
    }
    else if (line.starts_with(ISLAND_WORD))
    {
      if (const std::optional<std::uint8_t> island = SmallNumberOf(line.substr(ISLAND_WORD.size())); island.has_value())
      {
        save.nextIsland = *island;
        hasIsland = true;
      }
    }
    else if (line.starts_with(MODULE_WORD))
    {
      // A module this build does not know is passed over, as an unknown line is.
      for (const ModuleKind kind : MODULES_FOR_SALE)
      {
        if (line.substr(MODULE_WORD.size()) == NameOf(kind))
        {
          save.modules = static_cast<ModuleSet>(save.modules | ModuleBit(kind));
        }
      }
    }
  }
  // Trips are only written once some were spent or earned. Before there were two islands they went to the first.
  if (hasTrips && !hasIsland)
  {
    save.nextIsland = 1;
  }
  return save;
}

Save ReadSave(const std::filesystem::path& _path)
{
  std::error_code failed;
  const std::uintmax_t bytes = std::filesystem::file_size(_path, failed);
  if (failed || bytes > LARGEST_SAVE_BYTES)
  {
    return {};
  }
  std::ifstream file(_path, std::ios::binary);
  if (!file)
  {
    return {};
  }
  const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
  return ParseSave(text);
}

bool WriteSave(const std::filesystem::path& _path, const Save& _save)
{
  std::error_code failed;
  if (_path.has_parent_path())
  {
    std::filesystem::create_directories(_path.parent_path(), failed);
  }
  std::filesystem::path beside = _path;
  beside += ".new";
  {
    std::ofstream file(beside, std::ios::binary | std::ios::trunc);
    const std::string text = WriteSaveText(_save);
    file.write(text.data(), static_cast<std::streamsize>(text.size()));
    file.flush();
    if (!file)
    {
      return false;
    }
  }
  std::filesystem::rename(beside, _path, failed);
  return !failed;
}

} // namespace Game
