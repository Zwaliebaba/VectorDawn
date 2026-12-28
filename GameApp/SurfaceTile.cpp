#include "pch.h"

#include "SurfaceTile.h"

#include "TextureFiles.h"

#include <array>
#include <string_view>

namespace Game
{

namespace
{

constexpr std::wstring_view TILE_DIRECTORY = L"Assets/Surfaces";

constexpr std::array<const wchar_t*, SURFACE_TILE_COUNT * 2> FILES = {L"paving_tone.dds",  L"paving_relief.dds", L"plate_tone.dds",
                                                                      L"plate_relief.dds", L"rock_tone.dds",     L"rock_relief.dds"};

} // namespace

std::filesystem::path FindSurfaceTileDirectory(const std::filesystem::path& _start)
{
  return FindTextureDirectory(_start, TILE_DIRECTORY, FILES.front());
}

std::vector<Neuron::DdsImage> LoadSurfaceTiles(const std::filesystem::path& _directory)
{
  return LoadTextureFiles(_directory, FILES);
}

} // namespace Game
