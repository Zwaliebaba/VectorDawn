#include "pch.h"

#include "TextureFiles.h"

#include <system_error>

namespace Game
{

std::filesystem::path FindTextureDirectory(const std::filesystem::path& _start, std::wstring_view _directory, const wchar_t* _file)
{
  std::error_code ignored;
  std::filesystem::path at = std::filesystem::absolute(_start, ignored);
  while (!at.empty())
  {
    const std::filesystem::path candidate = at / _directory;
    if (std::filesystem::is_regular_file(candidate / _file, ignored))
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

std::vector<Neuron::DdsImage> LoadTextureFiles(const std::filesystem::path& _directory, std::span<const wchar_t* const> _files)
{
  std::vector<Neuron::DdsImage> textures;
  if (_directory.empty())
  {
    return textures;
  }
  textures.reserve(_files.size());
  for (const wchar_t* const file : _files)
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
