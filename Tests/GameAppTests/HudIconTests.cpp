#include "pch.h"

#include "HudIcon.h"
#include "TestRig.h"

#include <algorithm>
#include <string_view>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

TEST_CLASS(HudIconTests)
{
public:
  TEST_METHOD(TheIconsAreWhatTheDesignSaysTheyAre)
  {
    // The files themselves, read by the game's own reader: what Design/Art/Hud/README.md says of them.
    const std::vector<Neuron::DdsImage> icons = Game::LoadHudIcons(Game::FindHudIconDirectory(FindGameAssetRoot()));
    Assert::IsTrue(icons.size() == Game::HUD_ICON_COUNT);
    Assert::IsTrue(Neuron::SameShape(icons));
    for (const Neuron::DdsImage& icon : icons)
    {
      Assert::IsTrue(icon.widthTexels == 128);
      Assert::IsTrue(icon.heightTexels == 128);
      Assert::IsTrue(icon.mipCount == 8);
      Assert::IsTrue(icon.format == Neuron::TextureFormat::Bc4Unorm);
      // Not an empty picture: some block says something other than nothing.
      Assert::IsTrue(std::ranges::any_of(icon.blocks, [](std::byte _byte) { return _byte != std::byte{0}; }));
    }
  }

  TEST_METHOD(EachIconHasItsOwnLayerAndFile)
  {
    Assert::AreEqual(0.0f, Game::LayerOf(Game::HudIcon::PulseRifle), 0.0f);
    Assert::IsTrue(static_cast<std::size_t>(Game::HudIcon::PortraitVisor) + 1 == Game::HUD_ICON_COUNT);
    Assert::IsTrue(std::wstring_view(Game::FileOf(Game::HudIcon::Dash)) == L"dash.dds");
    Assert::IsTrue(std::wstring_view(Game::FileOf(Game::HudIcon::OrderClear)) == L"order_clear.dds");
    Assert::IsTrue(std::wstring_view(Game::FileOf(Game::HudIcon::PortraitVisor)) == L"portrait_visor.dds");
  }

  TEST_METHOD(WithoutTheFilesThereAreNoIcons)
  {
    Assert::IsTrue(Game::LoadHudIcons({}).empty());
    Assert::IsTrue(Game::LoadHudIcons("no-such-directory").empty());
  }
};

} // namespace GameAppTests
