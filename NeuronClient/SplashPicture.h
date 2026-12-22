#pragma once

#include "WindowsHeaders.h"

#include <cstdint>
#include <filesystem>
#include <vector>

namespace Neuron
{

// The picture a window shows while the game loads (ADR-032). It is drawn once by GDI, straight into the
// window, and stays until the swap chain presents its first frame over it.

/// Where in a window's client area the picture goes, in pixels from the top left corner.
struct SplashPlacement
{
  std::int32_t leftPixels = 0;
  std::int32_t topPixels = 0;
  std::uint32_t widthPixels = 0;
  std::uint32_t heightPixels = 0;
};

struct SplashPicture
{
  std::uint32_t widthPixels = 0;
  std::uint32_t heightPixels = 0;
  std::vector<std::uint32_t> pixels; // rows from the top, each pixel 0x00RRGGBB
};

/// The middle of the client area, as large as fits in two thirds of its width and three fifths of its height,
/// in the picture's own proportions. Empty when the client area or the picture is.
[[nodiscard]] SplashPlacement PlaceSplash(std::uint32_t _clientWidthPixels, std::uint32_t _clientHeightPixels,
                                          std::uint32_t _pictureWidthPixels, std::uint32_t _pictureHeightPixels) noexcept;

/// Read an image file, in any format Windows itself reads, scaled to the size it will have in this client area.
/// False when there is no such file or it is not an image, and then `_outPicture` is left empty.
[[nodiscard]] bool LoadSplash(const std::filesystem::path& _path, std::uint32_t _clientWidthPixels, std::uint32_t _clientHeightPixels,
                              SplashPicture& _outPicture);

/// Draw the picture in the middle of the window, and fill what is around it with the color of its top left corner.
void DrawSplash(HWND _window, const SplashPicture& _picture) noexcept;

} // namespace Neuron
