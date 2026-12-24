#pragma once

#include "Module.h"
#include "Order.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace Game
{

/// What a player keeps from one run of the server to the next (ADR-042; Design/04-first-outing.md,
/// section 6): money, and the modules it has bought (ADR-045).
struct Save
{
  std::uint32_t money = 0;
  ModuleSet modules = 0;
  std::uint8_t gateTrips = FIRST_GATE_TRIPS; // through the jump gate (ADR-094): a save from before there were any has the first
  std::uint8_t nextIsland = 0;               // which of the islands that gate leads to next, counted from the first (ADR-096)

  [[nodiscard]] friend bool operator==(const Save&, const Save&) = default;
};

/// The save as the text of its file: a line that names the format, then a line for each thing kept.
[[nodiscard]] std::string WriteSaveText(const Save& _save);
/// Read that text. A text that is not a save, or is of a format this build does not know, gives
/// nothing kept; a line it does not know is passed over, so that an older build reads a newer save.
[[nodiscard]] Save ParseSave(std::string_view _text) noexcept;

/// Read the save at `_path`. No file, or one that cannot be read, is a player who has kept nothing.
[[nodiscard]] Save ReadSave(const std::filesystem::path& _path);
/// Write the save to `_path`, making its folder if there is none. It is written beside the old file
/// and then put in its place, so that a run that ends in the middle leaves the old one whole. False
/// when it could not be written.
[[nodiscard]] bool WriteSave(const std::filesystem::path& _path, const Save& _save);

} // namespace Game
