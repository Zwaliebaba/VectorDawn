#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>

namespace Neuron
{

// A DirectDraw Surface (.dds) texture file as the engine keeps it in memory (ADR-027). The file is
// somebody else's bytes, so reading it trusts nothing: every size is held against the bytes that are
// there before anything is kept. The reader is the engine's own, because the dependency list is closed
// (AGENTS.md R14), and it reads only what the game stores: one two-dimensional image in a block format
// named by the DX10 header, with its mips.

/// Why a .dds file was refused.
enum class DdsFault : std::uint8_t
{
  None,
  CannotOpen,        // the file could not be read from disk
  NotDds,            // the bytes do not start as a .dds file does
  UnsupportedLayout, // not one flat image: a cube, a volume, an array, or a header from before DX10
  UnsupportedFormat, // a format the engine does not draw with
  BadSize,           // a side of zero, one too long, one that is not whole blocks, or more mips than the size has
  Truncated,         // the bytes end before the last mip does
  TrailingBytes      // there are bytes after the last mip
};

/// How the texels are stored. Each one names the DXGI format of the same name.
enum class TextureFormat : std::uint8_t
{
  Bc4Unorm, // one channel from 0 to 1, in blocks of four by four texels, eight bytes a block
  Bc5Unorm  // two channels, each as BC4 has its one, sixteen bytes a block
};

/// The longest side a texture may have.
inline constexpr std::uint32_t MAX_TEXTURE_SIDE_TEXELS = 4096;
/// The most layers one texture may have, which is what Direct3D 12 allows.
inline constexpr std::size_t MAX_TEXTURE_LAYERS = 2048;
/// A side of a block of a block format.
inline constexpr std::uint32_t BLOCK_SIDE_TEXELS = 4;

struct DdsImage
{
  std::uint32_t widthTexels = 0; // of the largest mip; a whole number of blocks
  std::uint32_t heightTexels = 0;
  std::uint32_t mipCount = 0; // at least one for an image that was read
  TextureFormat format = TextureFormat::Bc4Unorm;
  std::vector<std::byte> blocks; // every mip, the largest first, each as rows of blocks from the top
};

/// How many bytes a block of this format takes.
[[nodiscard]] constexpr std::size_t BlockBytesOf(TextureFormat _format) noexcept
{
  switch (_format)
  {
  case TextureFormat::Bc4Unorm:
    return 8;
  case TextureFormat::Bc5Unorm:
    return 16;
  }
  return 0;
}

/// How many blocks cover `_sideTexels` texels at mip `_mip`. A mip is never less than one block.
[[nodiscard]] constexpr std::uint32_t MipBlocks(std::uint32_t _sideTexels, std::uint32_t _mip) noexcept
{
  const std::uint32_t texels = _mip < 32 ? _sideTexels >> _mip : 0;
  return texels <= BLOCK_SIDE_TEXELS ? 1 : (texels + BLOCK_SIDE_TEXELS - 1) / BLOCK_SIDE_TEXELS;
}

/// How many mips a texture of this size has when it goes all the way down to one texel.
[[nodiscard]] constexpr std::uint32_t FullMipCount(std::uint32_t _widthTexels, std::uint32_t _heightTexels) noexcept
{
  std::uint32_t side = _widthTexels > _heightTexels ? _widthTexels : _heightTexels;
  std::uint32_t count = 0;
  while (side > 0)
  {
    ++count;
    side >>= 1;
  }
  return count;
}

/// The bytes of one mip of an image that `ParseDds` made: rows of blocks from the top. Empty for a mip the image does not have.
[[nodiscard]] std::span<const std::byte> MipOf(const DdsImage& _image, std::uint32_t _mip) noexcept;

/// Whether every image has the size, the mips and the format of the first, so that they can be the layers of one texture.
[[nodiscard]] bool SameShape(std::span<const DdsImage> _images) noexcept;

/// Read an image from the bytes of a .dds file. On any fault `_outImage` is left empty.
[[nodiscard]] DdsFault ParseDds(std::span<const std::byte> _bytes, DdsImage& _outImage);

/// Read an image from a .dds file on disk.
[[nodiscard]] DdsFault LoadDds(const std::filesystem::path& _path, DdsImage& _outImage);

} // namespace Neuron
