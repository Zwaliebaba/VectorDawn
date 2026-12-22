#pragma once

#include "DdsImage.h"

#include <filesystem>
#include <span>
#include <string_view>
#include <vector>

namespace Game
{

/// The deployed directory `_directory`, such as Assets/Hud, looked for under `_start` and every directory above
/// it. It is the one that holds `_file`. Empty when there is none.
[[nodiscard]] std::filesystem::path FindTextureDirectory(const std::filesystem::path& _start, std::wstring_view _directory,
                                                         const wchar_t* _file);

/// Every one of `_files`, in their order, read from `_directory` as the layers of one texture. All of them or
/// none: empty when one cannot be read or they do not have one shape.
[[nodiscard]] std::vector<Neuron::DdsImage> LoadTextureFiles(const std::filesystem::path& _directory,
                                                             std::span<const wchar_t* const> _files);

} // namespace Game
