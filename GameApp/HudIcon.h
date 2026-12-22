#pragma once

#include "DdsImage.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace Game
{

/// The icons of the HUD (ADR-050), in the order the overlay pipeline holds them as layers. Each is one channel: how
/// much of a color there is at a point. The files are in Assets/Hud; Design/Art/Hud has a note on how each was made.
enum class HudIcon : std::uint8_t
{
  PulseRifle,    // the weapon against shields
  Autorifle,     // the weapon against plating
  Dash,          // the module on Q
  Overcharge,    // the module that brings the shield back
  JumpJet,       // the module that jumps
  Shield,        // the shield, and what is good against one
  Plating,       // the plating, and what is good against it
  Energy,        // what the modules use
  Credits,       // money
  OrderClear,    // an order to clear a site, and the site itself
  Hub,           // the Canon's emblem, for the way home
  PortraitArmor, // the soldier's head without its visor
  PortraitVisor  // the visor, which lies over the armor in a color of its own
};

inline constexpr std::size_t HUD_ICON_COUNT = 13;

/// The layer of the overlay pipeline that holds an icon, as a vertex names it.
[[nodiscard]] constexpr float LayerOf(HudIcon _icon) noexcept
{
  return static_cast<float>(_icon);
}

/// The name of an icon's file.
[[nodiscard]] const wchar_t* FileOf(HudIcon _icon) noexcept;

/// The deployed directory that holds the icons, looked for under `_start` and every directory above it. Empty when
/// no Assets/Hud directory is found.
[[nodiscard]] std::filesystem::path FindHudIconDirectory(const std::filesystem::path& _start);

/// Every icon, in the order of `HudIcon`, read from `_directory`. All of them or none: empty when one cannot be read
/// or they do not have one shape, and the HUD is then to be drawn without icons.
[[nodiscard]] std::vector<Neuron::DdsImage> LoadHudIcons(const std::filesystem::path& _directory);

} // namespace Game
