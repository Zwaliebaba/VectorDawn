#include "pch.h"

#include "SplashPicture.h"

#include <cstdint>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace NeuronClientTests
{

namespace
{

constexpr std::uint32_t PICTURE_WIDTH_PIXELS = 1240;
constexpr std::uint32_t PICTURE_HEIGHT_PIXELS = 600;

} // namespace

TEST_CLASS(SplashPictureTests)
{
public:
  TEST_METHOD(APictureIsLimitedByTheWidthOfAnOrdinaryWindow)
  {
    const Neuron::SplashPlacement placement = Neuron::PlaceSplash(1920, 1080, PICTURE_WIDTH_PIXELS, PICTURE_HEIGHT_PIXELS);

    Assert::AreEqual(1280U, placement.widthPixels);
    Assert::AreEqual(619U, placement.heightPixels);
    Assert::AreEqual(320, placement.leftPixels);
    Assert::AreEqual(230, placement.topPixels);
  }

  TEST_METHOD(APictureIsLimitedByTheHeightOfAVeryWideWindow)
  {
    const Neuron::SplashPlacement placement = Neuron::PlaceSplash(3440, 1440, PICTURE_WIDTH_PIXELS, PICTURE_HEIGHT_PIXELS);

    Assert::AreEqual(1785U, placement.widthPixels);
    Assert::AreEqual(863U, placement.heightPixels);
  }

  TEST_METHOD(NothingIsPlacedWithoutAPictureOrAWindow)
  {
    Assert::AreEqual(0U, Neuron::PlaceSplash(0, 0, PICTURE_WIDTH_PIXELS, PICTURE_HEIGHT_PIXELS).widthPixels);
    Assert::AreEqual(0U, Neuron::PlaceSplash(1, 1, PICTURE_WIDTH_PIXELS, PICTURE_HEIGHT_PIXELS).widthPixels);
    Assert::AreEqual(0U, Neuron::PlaceSplash(1920, 1080, 0, 0).widthPixels);
  }

  TEST_METHOD(AMissingFileLeavesThePictureEmpty)
  {
    Neuron::SplashPicture picture{.widthPixels = 1, .heightPixels = 1, .pixels = {0U}};

    Assert::IsFalse(Neuron::LoadSplash("NoSuchPicture.png", 1920, 1080, picture));
    Assert::IsTrue(picture.pixels.empty());
    Assert::AreEqual(0U, picture.widthPixels);
  }
};

} // namespace NeuronClientTests
