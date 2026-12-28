#include "pch.h"

#include "DdsImage.h"

#include <cstring>
#include <fstream>

namespace Neuron
{

namespace
{

// The layout of the file (Microsoft's "DDS file layout"): four bytes that spell "DDS ", a header of 124
// bytes, and, when the header's pixel format carries the FourCC "DX10", twenty bytes more that name the
// format by its DXGI number. Every field is a little-endian 32-bit number, at these offsets from the start.
constexpr std::uint32_t MAGIC = 0x20534444U;        // "DDS "
constexpr std::uint32_t FOUR_CC_DX10 = 0x30315844U; // "DX10"
constexpr std::uint32_t HEADER_BYTES = 124;
constexpr std::uint32_t PIXEL_FORMAT_BYTES = 32;
constexpr std::uint32_t PIXEL_FORMAT_FOUR_CC = 0x4U; // the pixel format's flag that says its FourCC counts

constexpr std::size_t MAGIC_AT = 0;
constexpr std::size_t HEADER_SIZE_AT = 4;
constexpr std::size_t HEIGHT_AT = 12;
constexpr std::size_t WIDTH_AT = 16;
constexpr std::size_t MIP_COUNT_AT = 28;
constexpr std::size_t PIXEL_FORMAT_SIZE_AT = 76;
constexpr std::size_t PIXEL_FORMAT_FLAGS_AT = 80;
constexpr std::size_t FOUR_CC_AT = 84;
constexpr std::size_t CAPS2_AT = 112;
constexpr std::size_t DXGI_FORMAT_AT = 128;
constexpr std::size_t DIMENSION_AT = 132;
constexpr std::size_t MISC_FLAGS_AT = 136;
constexpr std::size_t ARRAY_SIZE_AT = 140;
constexpr std::size_t BLOCKS_AT = 148;

constexpr std::uint32_t CAPS2_CUBE_OR_VOLUME = 0x200U | 0x200000U;
constexpr std::uint32_t DIMENSION_TEXTURE2D = 3;
constexpr std::uint32_t MISC_CUBE = 0x4U;
constexpr std::uint32_t DXGI_BC4_UNORM = 80;
constexpr std::uint32_t DXGI_BC5_UNORM = 83;

[[nodiscard]] std::uint32_t NumberAt(std::span<const std::byte> _bytes, std::size_t _at) noexcept
{
  return std::to_integer<std::uint32_t>(_bytes[_at]) | (std::to_integer<std::uint32_t>(_bytes[_at + 1]) << 8U) |
         (std::to_integer<std::uint32_t>(_bytes[_at + 2]) << 16U) | (std::to_integer<std::uint32_t>(_bytes[_at + 3]) << 24U);
}

[[nodiscard]] constexpr std::size_t MipBytes(const DdsImage& _image, std::uint32_t _mip) noexcept
{
  return static_cast<std::size_t>(MipBlocks(_image.widthTexels, _mip)) * MipBlocks(_image.heightTexels, _mip) * BlockBytesOf(_image.format);
}

[[nodiscard]] constexpr bool IsWholeBlocks(std::uint32_t _sideTexels) noexcept
{
  return _sideTexels > 0 && _sideTexels <= MAX_TEXTURE_SIDE_TEXELS && _sideTexels % BLOCK_SIDE_TEXELS == 0;
}

} // namespace

std::span<const std::byte> MipOf(const DdsImage& _image, std::uint32_t _mip) noexcept
{
  if (_mip >= _image.mipCount)
  {
    return {};
  }
  std::size_t before = 0;
  for (std::uint32_t mip = 0; mip < _mip; ++mip)
  {
    before += MipBytes(_image, mip);
  }
  const std::size_t bytes = MipBytes(_image, _mip);
  if (before + bytes > _image.blocks.size())
  {
    return {};
  }
  return std::span<const std::byte>(_image.blocks).subspan(before, bytes);
}

bool SameShape(std::span<const DdsImage> _images) noexcept
{
  for (const DdsImage& image : _images)
  {
    const DdsImage& first = _images.front();
    if (image.widthTexels != first.widthTexels || image.heightTexels != first.heightTexels || image.mipCount != first.mipCount ||
        image.format != first.format)
    {
      return false;
    }
  }
  return true;
}

DdsFault ParseDds(std::span<const std::byte> _bytes, DdsImage& _outImage)
{
  _outImage = DdsImage{};
  if (_bytes.size() < HEADER_SIZE_AT + HEADER_BYTES)
  {
    return _bytes.size() >= HEADER_SIZE_AT && NumberAt(_bytes, MAGIC_AT) == MAGIC ? DdsFault::Truncated : DdsFault::NotDds;
  }
  if (NumberAt(_bytes, MAGIC_AT) != MAGIC || NumberAt(_bytes, HEADER_SIZE_AT) != HEADER_BYTES ||
      NumberAt(_bytes, PIXEL_FORMAT_SIZE_AT) != PIXEL_FORMAT_BYTES)
  {
    return DdsFault::NotDds;
  }
  if ((NumberAt(_bytes, PIXEL_FORMAT_FLAGS_AT) & PIXEL_FORMAT_FOUR_CC) == 0 || NumberAt(_bytes, FOUR_CC_AT) != FOUR_CC_DX10 ||
      (NumberAt(_bytes, CAPS2_AT) & CAPS2_CUBE_OR_VOLUME) != 0)
  {
    return DdsFault::UnsupportedLayout;
  }
  if (_bytes.size() < BLOCKS_AT)
  {
    return DdsFault::Truncated;
  }
  if (NumberAt(_bytes, DIMENSION_AT) != DIMENSION_TEXTURE2D || (NumberAt(_bytes, MISC_FLAGS_AT) & MISC_CUBE) != 0 ||
      NumberAt(_bytes, ARRAY_SIZE_AT) != 1)
  {
    return DdsFault::UnsupportedLayout;
  }
  const std::uint32_t format = NumberAt(_bytes, DXGI_FORMAT_AT);
  if (format != DXGI_BC4_UNORM && format != DXGI_BC5_UNORM)
  {
    return DdsFault::UnsupportedFormat;
  }

  DdsImage image;
  image.widthTexels = NumberAt(_bytes, WIDTH_AT);
  image.heightTexels = NumberAt(_bytes, HEIGHT_AT);
  // A file with no mips below the image may say none at all.
  image.mipCount = NumberAt(_bytes, MIP_COUNT_AT) == 0 ? 1 : NumberAt(_bytes, MIP_COUNT_AT);
  image.format = format == DXGI_BC5_UNORM ? TextureFormat::Bc5Unorm : TextureFormat::Bc4Unorm;
  if (!IsWholeBlocks(image.widthTexels) || !IsWholeBlocks(image.heightTexels) ||
      image.mipCount > FullMipCount(image.widthTexels, image.heightTexels))
  {
    return DdsFault::BadSize;
  }

  std::size_t blockBytes = 0;
  for (std::uint32_t mip = 0; mip < image.mipCount; ++mip)
  {
    blockBytes += MipBytes(image, mip);
  }
  const std::size_t bytesLeft = _bytes.size() - BLOCKS_AT;
  if (bytesLeft < blockBytes)
  {
    return DdsFault::Truncated;
  }
  if (bytesLeft > blockBytes)
  {
    return DdsFault::TrailingBytes;
  }
  const std::span<const std::byte> blocks = _bytes.subspan(BLOCKS_AT);
  image.blocks.assign(blocks.begin(), blocks.end());
  _outImage = std::move(image);
  return DdsFault::None;
}

DdsFault LoadDds(const std::filesystem::path& _path, DdsImage& _outImage)
{
  _outImage = DdsImage{};
  std::ifstream file(_path, std::ios::binary | std::ios::ate);
  if (!file)
  {
    return DdsFault::CannotOpen;
  }
  const std::streamsize byteCount = file.tellg();
  if (byteCount < 0)
  {
    return DdsFault::CannotOpen;
  }
  std::vector<char> bytes(static_cast<std::size_t>(byteCount));
  file.seekg(0);
  if (byteCount > 0 && !file.read(bytes.data(), byteCount))
  {
    return DdsFault::CannotOpen;
  }
  return ParseDds(std::as_bytes(std::span<const char>(bytes)), _outImage);
}

} // namespace Neuron
