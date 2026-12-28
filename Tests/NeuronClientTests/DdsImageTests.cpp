#include "pch.h"

#include "DdsImage.h"

#include <cstddef>
#include <cstdint>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace NeuronClientTests
{

namespace
{

constexpr std::size_t HEADERS_BYTES = 148;
constexpr std::size_t HEIGHT_AT = 12;
constexpr std::size_t WIDTH_AT = 16;
constexpr std::size_t MIP_COUNT_AT = 28;
constexpr std::size_t FOUR_CC_AT = 84;
constexpr std::size_t CAPS2_AT = 112;
constexpr std::size_t DXGI_FORMAT_AT = 128;
constexpr std::size_t DIMENSION_AT = 132;
constexpr std::size_t MISC_FLAGS_AT = 136;
constexpr std::size_t ARRAY_SIZE_AT = 140;
constexpr std::uint32_t BC4_UNORM = 80;
constexpr std::uint32_t BC5_UNORM = 83;
constexpr std::uint32_t BC7_UNORM = 98;

void Put(std::vector<std::byte>& _bytes, std::size_t _at, std::uint32_t _number)
{
  for (std::size_t byte = 0; byte < 4; ++byte)
  {
    _bytes[_at + byte] = static_cast<std::byte>((_number >> (8 * byte)) & 0xFFU);
  }
}

// The bytes of a BC4 .dds file of this size, as the generator in Design/Art/Effect writes one. Each mip's
// bytes carry the number of the mip, so that one can be told from another.
[[nodiscard]] std::vector<std::byte> MakeDds(std::uint32_t _widthTexels, std::uint32_t _heightTexels, std::uint32_t _mipCount)
{
  std::vector<std::byte> bytes(HEADERS_BYTES, std::byte{0});
  Put(bytes, 0, 0x20534444U);
  Put(bytes, 4, 124);
  Put(bytes, HEIGHT_AT, _heightTexels);
  Put(bytes, WIDTH_AT, _widthTexels);
  Put(bytes, MIP_COUNT_AT, _mipCount);
  Put(bytes, 76, 32);
  Put(bytes, 80, 0x4U);
  Put(bytes, FOUR_CC_AT, 0x30315844U);
  Put(bytes, DXGI_FORMAT_AT, BC4_UNORM);
  Put(bytes, DIMENSION_AT, 3);
  Put(bytes, ARRAY_SIZE_AT, 1);
  for (std::uint32_t mip = 0; mip < _mipCount; ++mip)
  {
    const std::size_t mipBytes = static_cast<std::size_t>(Neuron::MipBlocks(_widthTexels, mip)) * Neuron::MipBlocks(_heightTexels, mip) * 8;
    bytes.insert(bytes.end(), mipBytes, static_cast<std::byte>(mip + 1));
  }
  return bytes;
}

[[nodiscard]] Neuron::DdsFault FaultOf(const std::vector<std::byte>& _bytes)
{
  Neuron::DdsImage image;
  const Neuron::DdsFault fault = Neuron::ParseDds(_bytes, image);
  if (fault != Neuron::DdsFault::None)
  {
    // A refused file leaves nothing behind.
    Assert::IsTrue(image.blocks.empty());
    Assert::IsTrue(image.mipCount == 0);
  }
  return fault;
}

[[nodiscard]] Neuron::DdsFault FaultWith(std::size_t _at, std::uint32_t _number)
{
  std::vector<std::byte> bytes = MakeDds(16, 8, 3);
  Put(bytes, _at, _number);
  return FaultOf(bytes);
}

} // namespace

TEST_CLASS(DdsImageTests)
{
public:
  TEST_METHOD(AFileIsReadWithEveryMip)
  {
    Neuron::DdsImage image;
    Assert::IsTrue(Neuron::ParseDds(MakeDds(16, 8, 5), image) == Neuron::DdsFault::None);
    Assert::IsTrue(image.widthTexels == 16);
    Assert::IsTrue(image.heightTexels == 8);
    Assert::IsTrue(image.mipCount == 5);
    Assert::IsTrue(image.format == Neuron::TextureFormat::Bc4Unorm);

    // Four blocks by two, two by one, and then one block for every mip smaller than a block.
    const std::size_t blockCounts[] = {8, 2, 1, 1, 1};
    for (std::uint32_t mip = 0; mip < 5; ++mip)
    {
      const std::span<const std::byte> blocks = Neuron::MipOf(image, mip);
      Assert::IsTrue(blocks.size() == blockCounts[mip] * 8);
      Assert::IsTrue(blocks.front() == static_cast<std::byte>(mip + 1));
      Assert::IsTrue(blocks.back() == static_cast<std::byte>(mip + 1));
    }
    Assert::IsTrue(Neuron::MipOf(image, 5).empty());
  }

  TEST_METHOD(TwoChannelsTakeTwiceTheBytes)
  {
    // One block of one channel is half a block of two, so this file ends too early, and with as much again it does not.
    std::vector<std::byte> bytes = MakeDds(4, 4, 1);
    Put(bytes, DXGI_FORMAT_AT, BC5_UNORM);
    Assert::IsTrue(FaultOf(bytes) == Neuron::DdsFault::Truncated);
    bytes.insert(bytes.end(), 8, std::byte{7});
    Neuron::DdsImage image;
    Assert::IsTrue(Neuron::ParseDds(bytes, image) == Neuron::DdsFault::None);
    Assert::IsTrue(image.format == Neuron::TextureFormat::Bc5Unorm);
    Assert::IsTrue(Neuron::MipOf(image, 0).size() == 16);
  }

  TEST_METHOD(AFileThatNamesNoMipsHasOne)
  {
    std::vector<std::byte> bytes = MakeDds(8, 8, 1);
    Put(bytes, MIP_COUNT_AT, 0);
    Neuron::DdsImage image;
    Assert::IsTrue(Neuron::ParseDds(bytes, image) == Neuron::DdsFault::None);
    Assert::IsTrue(image.mipCount == 1);
    Assert::IsTrue(Neuron::MipOf(image, 0).size() == 32);
  }

  TEST_METHOD(BlocksAndMipsAreCountedAsDirect3DCountsThem)
  {
    Assert::IsTrue(Neuron::MipBlocks(256, 0) == 64);
    Assert::IsTrue(Neuron::MipBlocks(256, 6) == 1);
    Assert::IsTrue(Neuron::MipBlocks(256, 8) == 1);
    Assert::IsTrue(Neuron::MipBlocks(256, 40) == 1);
    Assert::IsTrue(Neuron::MipBlocks(12, 1) == 2); // six texels are two blocks
    Assert::IsTrue(Neuron::FullMipCount(256, 256) == 9);
    Assert::IsTrue(Neuron::FullMipCount(16, 4) == 5);
    Assert::IsTrue(Neuron::FullMipCount(4, 4) == 3);
  }

  TEST_METHOD(WhatIsNotADdsFileIsRefused)
  {
    Assert::IsTrue(FaultOf({}) == Neuron::DdsFault::NotDds);
    Assert::IsTrue(FaultOf(std::vector<std::byte>(200, std::byte{0x41})) == Neuron::DdsFault::NotDds);
    Assert::IsTrue(FaultWith(4, 120) == Neuron::DdsFault::NotDds);
    Assert::IsTrue(FaultWith(76, 24) == Neuron::DdsFault::NotDds);
  }

  TEST_METHOD(AnythingButOneFlatImageIsRefused)
  {
    Assert::IsTrue(FaultWith(FOUR_CC_AT, 0x31545844U) == Neuron::DdsFault::UnsupportedLayout); // "DXT1": a header from before DX10
    Assert::IsTrue(FaultWith(80, 0x40U) == Neuron::DdsFault::UnsupportedLayout);               // plain colors, no FourCC
    Assert::IsTrue(FaultWith(CAPS2_AT, 0x200U) == Neuron::DdsFault::UnsupportedLayout);        // a cube
    Assert::IsTrue(FaultWith(CAPS2_AT, 0x200000U) == Neuron::DdsFault::UnsupportedLayout);     // a volume
    Assert::IsTrue(FaultWith(DIMENSION_AT, 4) == Neuron::DdsFault::UnsupportedLayout);
    Assert::IsTrue(FaultWith(MISC_FLAGS_AT, 0x4U) == Neuron::DdsFault::UnsupportedLayout);
    Assert::IsTrue(FaultWith(ARRAY_SIZE_AT, 2) == Neuron::DdsFault::UnsupportedLayout);
    Assert::IsTrue(FaultWith(ARRAY_SIZE_AT, 0) == Neuron::DdsFault::UnsupportedLayout);
  }

  TEST_METHOD(AFormatTheEngineDoesNotDrawWithIsRefused)
  {
    Assert::IsTrue(FaultWith(DXGI_FORMAT_AT, BC7_UNORM) == Neuron::DdsFault::UnsupportedFormat);
    Assert::IsTrue(FaultWith(DXGI_FORMAT_AT, 0) == Neuron::DdsFault::UnsupportedFormat);
  }

  TEST_METHOD(ASizeThatCannotBeIsRefused)
  {
    Assert::IsTrue(FaultWith(WIDTH_AT, 0) == Neuron::DdsFault::BadSize);
    Assert::IsTrue(FaultWith(HEIGHT_AT, 0) == Neuron::DdsFault::BadSize);
    Assert::IsTrue(FaultWith(WIDTH_AT, 18) == Neuron::DdsFault::BadSize); // not whole blocks
    Assert::IsTrue(FaultWith(WIDTH_AT, Neuron::MAX_TEXTURE_SIDE_TEXELS + 4) == Neuron::DdsFault::BadSize);
    Assert::IsTrue(FaultWith(HEIGHT_AT, 0xFFFFFFFCU) == Neuron::DdsFault::BadSize);
    Assert::IsTrue(FaultWith(MIP_COUNT_AT, 6) == Neuron::DdsFault::BadSize); // sixteen texels have five mips
    Assert::IsTrue(FaultWith(MIP_COUNT_AT, 0xFFFFFFFFU) == Neuron::DdsFault::BadSize);
  }

  TEST_METHOD(AFileOfTheWrongLengthIsRefused)
  {
    const std::vector<std::byte> whole = MakeDds(16, 8, 3);
    for (const std::size_t kept : {std::size_t{4}, std::size_t{100}, std::size_t{130}, HEADERS_BYTES, whole.size() - 1})
    {
      Assert::IsTrue(FaultOf(std::vector<std::byte>(whole.begin(), whole.begin() + static_cast<std::ptrdiff_t>(kept))) ==
                     Neuron::DdsFault::Truncated);
    }
    std::vector<std::byte> longer = whole;
    longer.push_back(std::byte{0});
    Assert::IsTrue(FaultOf(longer) == Neuron::DdsFault::TrailingBytes);
    Assert::IsTrue(FaultWith(MIP_COUNT_AT, 2) == Neuron::DdsFault::TrailingBytes);
  }

  TEST_METHOD(AFileThatIsNotThereCannotBeOpened)
  {
    Neuron::DdsImage image;
    Assert::IsTrue(Neuron::LoadDds("no-such-directory/no-such-file.dds", image) == Neuron::DdsFault::CannotOpen);
    Assert::IsTrue(image.blocks.empty());
  }

  TEST_METHOD(ImagesOfOneShapeCanBeLayersOfOneTexture)
  {
    std::vector<Neuron::DdsImage> images(3);
    Assert::IsTrue(Neuron::ParseDds(MakeDds(16, 8, 3), images[0]) == Neuron::DdsFault::None);
    Assert::IsTrue(Neuron::ParseDds(MakeDds(16, 8, 3), images[1]) == Neuron::DdsFault::None);
    Assert::IsTrue(Neuron::ParseDds(MakeDds(16, 8, 2), images[2]) == Neuron::DdsFault::None);
    Assert::IsTrue(Neuron::SameShape(std::span<const Neuron::DdsImage>(images).first(2)));
    Assert::IsFalse(Neuron::SameShape(images));
    Assert::IsTrue(Neuron::ParseDds(MakeDds(8, 16, 3), images[2]) == Neuron::DdsFault::None);
    Assert::IsFalse(Neuron::SameShape(images));
    Assert::IsTrue(Neuron::SameShape({}));
  }
};

} // namespace NeuronClientTests
