#include "pch.h"

#include "EffectTexture.h"

#include <array>
#include <string_view>
#include <system_error>

namespace Game
{

namespace
{

constexpr std::wstring_view TEXTURE_DIRECTORY = L"Design/Art/Effect";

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
  std::error_code ignored;
  std::filesystem::path at = std::filesystem::absolute(_start, ignored);
  while (!at.empty())
  {
    const std::filesystem::path candidate = at / TEXTURE_DIRECTORY;
    if (std::filesystem::is_regular_file(candidate / FILES.front(), ignored))
    {
      return candidate;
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

std::vector<Neuron::DdsImage> LoadEffectTextures(const std::filesystem::path& _directory)
{
  std::vector<Neuron::DdsImage> textures;
  if (_directory.empty())
  {
    return textures;
  }
  textures.reserve(FILES.size());
  for (const wchar_t* const file : FILES)
  {
    if (Neuron::LoadDds(_directory / file, textures.emplace_back()) != Neuron::DdsFault::None)
    {
      return {};
    }
  }
  if (!Neuron::SameShape(textures))
  {
    return {};
  }
  return textures;
}

} // namespace Game
