#include "pch.h"

#include "SurfaceTile.h"
#include "TestRig.h"

#include <cstddef>
#include <cstdlib>
#include <span>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

TEST_CLASS(SurfaceTileTests)
{
public:
  TEST_METHOD(TheTilesAreWhatTheDesignSaysTheyAre)
  {
    // The files themselves, read by the game's own reader: what Design/Art/Surface/README.md says of them.
    const std::vector<Neuron::DdsImage> tiles = Game::LoadSurfaceTiles(Game::FindSurfaceTileDirectory(FindGameAssetRoot()));
    Assert::IsTrue(tiles.size() == Game::SURFACE_TILE_COUNT * 2);
    Assert::IsTrue(Neuron::SameShape(tiles));
    Assert::IsTrue(tiles.front().widthTexels == 1024);
    Assert::IsTrue(tiles.front().heightTexels == 1024);
    Assert::IsTrue(tiles.front().mipCount == 11);
    Assert::IsTrue(tiles.front().format == Neuron::TextureFormat::Bc5Unorm);
  }

  TEST_METHOD(ATileSeenFromFarLeavesAFaceAsItIs)
  {
    // The smallest mip is one texel, the mean of the whole tile. The shader stops looking at a tile at some distance, and a
    // face would change its color there if this were not the middle. A flat block says its value in its first byte.
    const std::vector<Neuron::DdsImage> tiles = Game::LoadSurfaceTiles(Game::FindSurfaceTileDirectory(FindGameAssetRoot()));
    Assert::IsTrue(tiles.size() == Game::SURFACE_TILE_COUNT * 2);
    for (std::size_t surface = 0; surface < Game::SURFACE_TILE_COUNT; ++surface)
    {
      const std::span<const std::byte> tone = Neuron::MipOf(tiles[surface * 2], 10);
      const std::span<const std::byte> relief = Neuron::MipOf(tiles[surface * 2 + 1], 10);
      Assert::IsTrue(std::abs(std::to_integer<int>(tone[0]) - 128) <= 1);
      Assert::IsTrue(std::abs(std::to_integer<int>(relief[0]) - 128) <= 1);
      Assert::IsTrue(std::abs(std::to_integer<int>(relief[8]) - 128) <= 1);
    }
  }

  TEST_METHOD(WithoutTheFilesThereAreNoTiles)
  {
    Assert::IsTrue(Game::LoadSurfaceTiles({}).empty());
    Assert::IsTrue(Game::LoadSurfaceTiles("no-such-directory").empty());
  }
};

} // namespace GameAppTests
