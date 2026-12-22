#include "pch.h"

#include "HudIcon.h"

#include "TextureFiles.h"

#include <array>
#include <string_view>

namespace Game
{

namespace
{

constexpr std::wstring_view ICON_DIRECTORY = L"Assets/Hud";

// In the order of `HudIcon`.
constexpr std::array<const wchar_t*, HUD_ICON_COUNT> FILES = {
  L"pulse_rifle.dds", L"autorifle.dds", L"dash.dds",        L"overcharge.dds", L"jump_jet.dds",       L"shield.dds",        L"plating.dds",
  L"energy.dds",      L"credits.dds",   L"order_clear.dds", L"hub.dds",        L"portrait_armor.dds", L"portrait_visor.dds"};

} // namespace

const wchar_t* FileOf(HudIcon _icon) noexcept
{
  const auto index = static_cast<std::size_t>(_icon);
  return index < FILES.size() ? FILES[index] : L"";
}

std::filesystem::path FindHudIconDirectory(const std::filesystem::path& _start)
{
  return FindTextureDirectory(_start, ICON_DIRECTORY, FILES.front());
}

std::vector<Neuron::DdsImage> LoadHudIcons(const std::filesystem::path& _directory)
{
  return LoadTextureFiles(_directory, FILES);
}

} // namespace Game
