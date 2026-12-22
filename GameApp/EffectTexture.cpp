#include "pch.h"

#include "EffectTexture.h"

#include "TextureFiles.h"

#include <array>
#include <string_view>

namespace Game
{

namespace
{

constexpr std::wstring_view TEXTURE_DIRECTORY = L"Assets/Effects";

// In the order of `EffectTexture`.
constexpr std::array<const wchar_t*, EFFECT_TEXTURE_COUNT> FILES = {L"glow.dds", L"flash_front.dds", L"flash_side.dds", L"sparks.dds",
                                                                    L"shield_ripple.dds"};

} // namespace

const wchar_t* FileOf(EffectTexture _texture) noexcept
{
  const auto index = static_cast<std::size_t>(_texture);
  return index < FILES.size() ? FILES[index] : L"";
}

std::filesystem::path FindEffectTextureDirectory(const std::filesystem::path& _start)
{
  return FindTextureDirectory(_start, TEXTURE_DIRECTORY, FILES.front());
}

std::vector<Neuron::DdsImage> LoadEffectTextures(const std::filesystem::path& _directory)
{
  return LoadTextureFiles(_directory, FILES);
}

} // namespace Game
