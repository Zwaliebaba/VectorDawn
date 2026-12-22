#include "pch.h"

#include "SplashPicture.h"

#include <objbase.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstddef>
#include <utility>

#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "windowscodecs.lib")

namespace Neuron
{

namespace
{

using Microsoft::WRL::ComPtr;

constexpr std::uint32_t BYTES_PER_PIXEL = sizeof(std::uint32_t);

// The image reader is a COM object, and the thread that starts the game has not entered COM yet.
class ComScope
{
public:
  ComScope() noexcept
    : m_entered(SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)))
  {
  }
  ~ComScope()
  {
    if (m_entered)
    {
      CoUninitialize();
    }
  }

  ComScope(const ComScope&) = delete;
  ComScope& operator=(const ComScope&) = delete;
  ComScope(ComScope&&) = delete;
  ComScope& operator=(ComScope&&) = delete;

private:
  bool m_entered = false;
};

} // namespace

SplashPlacement PlaceSplash(std::uint32_t _clientWidthPixels, std::uint32_t _clientHeightPixels, std::uint32_t _pictureWidthPixels,
                            std::uint32_t _pictureHeightPixels) noexcept
{
  if (_pictureWidthPixels == 0 || _pictureHeightPixels == 0)
  {
    return {};
  }
  // Whole numbers throughout, and 64 bits wide so that no product of two sides overflows.
  const std::uint64_t pictureWidth = _pictureWidthPixels;
  const std::uint64_t pictureHeight = _pictureHeightPixels;
  const std::uint64_t widestPixels = std::uint64_t{_clientWidthPixels} * 2 / 3;
  const std::uint64_t highestPixels = std::uint64_t{_clientHeightPixels} * 3 / 5;
  const std::uint64_t width = std::min(widestPixels, highestPixels * pictureWidth / pictureHeight);
  const std::uint64_t height = width * pictureHeight / pictureWidth;
  if (width == 0 || height == 0)
  {
    return {};
  }
  return {.leftPixels = static_cast<std::int32_t>((_clientWidthPixels - width) / 2),
          .topPixels = static_cast<std::int32_t>((_clientHeightPixels - height) / 2),
          .widthPixels = static_cast<std::uint32_t>(width),
          .heightPixels = static_cast<std::uint32_t>(height)};
}

bool LoadSplash(const std::filesystem::path& _path, std::uint32_t _clientWidthPixels, std::uint32_t _clientHeightPixels,
                SplashPicture& _outPicture)
{
  _outPicture = {};
  const ComScope com; // outlives every object below

  ComPtr<IWICImagingFactory> factory;
  ComPtr<IWICBitmapDecoder> decoder;
  ComPtr<IWICBitmapFrameDecode> frame;
  ComPtr<IWICBitmapScaler> scaler;
  ComPtr<IWICFormatConverter> converter;
  if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) ||
      FAILED(factory->CreateDecoderFromFilename(_path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder)) ||
      FAILED(decoder->GetFrame(0, &frame)))
  {
    return false;
  }

  UINT fileWidth = 0;
  UINT fileHeight = 0;
  if (FAILED(frame->GetSize(&fileWidth, &fileHeight)))
  {
    return false;
  }
  const SplashPlacement placement = PlaceSplash(_clientWidthPixels, _clientHeightPixels, fileWidth, fileHeight);
  if (placement.widthPixels == 0)
  {
    return false;
  }

  if (FAILED(factory->CreateBitmapScaler(&scaler)) ||
      FAILED(scaler->Initialize(frame.Get(), placement.widthPixels, placement.heightPixels, WICBitmapInterpolationModeFant)) ||
      FAILED(factory->CreateFormatConverter(&converter)) ||
      FAILED(converter->Initialize(scaler.Get(), GUID_WICPixelFormat32bppBGR, WICBitmapDitherTypeNone, nullptr, 0.0,
                                   WICBitmapPaletteTypeCustom)))
  {
    return false;
  }

  std::vector<std::uint32_t> pixels(std::size_t{placement.widthPixels} * placement.heightPixels);
  const auto byteCount = static_cast<UINT>(pixels.size() * BYTES_PER_PIXEL);
  if (FAILED(converter->CopyPixels(nullptr, placement.widthPixels * BYTES_PER_PIXEL, byteCount, reinterpret_cast<BYTE*>(pixels.data()))))
  {
    return false;
  }
  _outPicture = {.widthPixels = placement.widthPixels, .heightPixels = placement.heightPixels, .pixels = std::move(pixels)};
  return true;
}

void DrawSplash(HWND _window, const SplashPicture& _picture) noexcept
{
  if (_picture.pixels.empty())
  {
    return;
  }
  HDC const context = GetDC(_window);
  if (context == nullptr)
  {
    return;
  }

  RECT client{};
  GetClientRect(_window, &client);
  const std::uint32_t corner = _picture.pixels.front();
  if (HBRUSH const around = CreateSolidBrush(RGB((corner >> 16U) & 0xFFU, (corner >> 8U) & 0xFFU, corner & 0xFFU)); around != nullptr)
  {
    FillRect(context, &client, around);
    DeleteObject(around);
  }

  const auto width = static_cast<LONG>(_picture.widthPixels);
  const auto height = static_cast<LONG>(_picture.heightPixels);
  BITMAPINFO description{};
  description.bmiHeader.biSize = sizeof(description.bmiHeader);
  description.bmiHeader.biWidth = width;
  description.bmiHeader.biHeight = -height; // negative: the first row is the top one
  description.bmiHeader.biPlanes = 1;
  description.bmiHeader.biBitCount = 32;
  description.bmiHeader.biCompression = BI_RGB;
  SetDIBitsToDevice(context, (client.right - width) / 2, (client.bottom - height) / 2, _picture.widthPixels, _picture.heightPixels, 0, 0, 0,
                    _picture.heightPixels, _picture.pixels.data(), &description, DIB_RGB_COLORS);

  ReleaseDC(_window, context);
  GdiFlush(); // GDI gathers its calls, and nothing after this one would send them
}

} // namespace Neuron
