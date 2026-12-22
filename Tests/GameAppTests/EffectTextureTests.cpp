#include "pch.h"

#include "EffectTexture.h"
#include "TestRig.h"

#include <algorithm>
#include <filesystem>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

TEST_CLASS(EffectTextureTests)
{
public:
  TEST_METHOD(TheTexturesAreWhatTheDesignSaysTheyAre)
  {
    // The files themselves, read by the game's own reader: what Design/Art/Effect/README.md says of them.
    const std::vector<Neuron::DdsImage> textures =
      Game::LoadEffectTextures(Game::FindEffectTextureDirectory(FindGameAssetRoot()));
    Assert::IsTrue(textures.size() == Game::EFFECT_TEXTURE_COUNT);
    Assert::IsTrue(Neuron::SameShape(textures));
    for (const Neuron::DdsImage& texture : textures)
    {
      Assert::IsTrue(texture.widthTexels == 256);
      Assert::IsTrue(texture.heightTexels == 256);
      Assert::IsTrue(texture.mipCount == 9);
      Assert::IsTrue(texture.format == Neuron::TextureFormat::Bc4Unorm);
      // Not an empty picture: some block says something other than nothing.
      Assert::IsTrue(std::ranges::any_of(texture.blocks, [](std::byte _byte) { return _byte != std::byte{0}; }));
    }
  }

  TEST_METHOD(ATextureIsDarkAtItsRimUnlessTheMuzzleIsThere)
  {
    const std::vector<Neuron::DdsImage> textures =
      Game::LoadEffectTextures(Game::FindEffectTextureDirectory(FindGameAssetRoot()));
    Assert::IsTrue(textures.size() == Game::EFFECT_TEXTURE_COUNT);
    // The first two bytes of a BC4 block are the two values its texels lie between. The corner blocks of
    // the largest mip are the first and the last, and no texture has light in a corner.
    for (const Neuron::DdsImage& texture : textures)
    {
      const std::span<const std::byte> blocks = Neuron::MipOf(texture, 0);
      Assert::IsTrue(std::to_integer<int>(blocks[0]) < 16 && std::to_integer<int>(blocks[1]) < 16);
      Assert::IsTrue(std::to_integer<int>(blocks[blocks.size() - 8]) < 16 && std::to_integer<int>(blocks[blocks.size() - 7]) < 16);
    }
    // The side flash has its muzzle at the middle of the left edge: the first block of row 32 of 64 is lit.
    const std::span<const std::byte> side = Neuron::MipOf(textures[static_cast<std::size_t>(Game::EffectTexture::FlashSide)], 0);
    const std::size_t muzzleBlock = std::size_t{32} * 64 * 8;
    Assert::IsTrue(std::max(std::to_integer<int>(side[muzzleBlock]), std::to_integer<int>(side[muzzleBlock + 1])) > 128);
  }

  TEST_METHOD(EachTextureHasItsOwnLayerAndFile)
  {
    Assert::AreEqual(0.0f, Game::LayerOf(Game::EffectTexture::Glow), 0.0f);
    Assert::AreEqual(4.0f, Game::LayerOf(Game::EffectTexture::ShieldRipple), 0.0f);
    Assert::IsTrue(static_cast<std::size_t>(Game::EffectTexture::ShieldRipple) + 1 == Game::EFFECT_TEXTURE_COUNT);
    Assert::IsTrue(std::wstring_view(Game::FileOf(Game::EffectTexture::FlashSide)) == L"flash_side.dds");
    Assert::IsTrue(std::wstring_view(Game::FileOf(Game::EffectTexture::Sparks)) == L"sparks.dds");
  }

  TEST_METHOD(TheTexturesAreFoundFromBelowAndNotFromOutside)
  {
    const std::filesystem::path found = Game::FindEffectTextureDirectory(FindGameAssetRoot());
    Assert::IsFalse(found.empty());
    Assert::IsTrue(found.parent_path().filename() == L"Assets");
    Assert::IsTrue(Game::FindEffectTextureDirectory(found / "tools") == found);
    Assert::IsTrue(Game::FindEffectTextureDirectory(found.root_path()).empty());
  }

  TEST_METHOD(WithoutEveryTextureThereAreNone)
  {
    Assert::IsTrue(Game::LoadEffectTextures({}).empty());
    // The tools directory is there and holds no texture.
    const std::filesystem::path found = Game::FindEffectTextureDirectory(FindGameAssetRoot());
    Assert::IsTrue(Game::LoadEffectTextures(found / "tools").empty());
  }
};

} // namespace GameAppTests
