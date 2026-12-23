#include "pch.h"

#include "TiledGround.h"

#include "GroundFile.h"

#include <cstddef>
#include <span>
#include <stdexcept>
#include <utility>

namespace Game
{

static_assert(sizeof(TileFace) == Neuron::TilePipeline::FACE_BYTES);

TiledGround::TiledGround(Neuron::GraphicsDevice& _graphics, const Heightfield& _ground)
  : m_pipeline(_graphics, MakeTilePlaces(_ground.Description().spacingMeters), MakeTileIndices()),
    m_ground(_ground),
    m_tiles(MakeGroundTiles(_ground))
{
  m_onGpu.reserve(m_tiles.size());
  for (GroundTile& tile : m_tiles)
  {
    m_onGpu.push_back(m_pipeline.MakeTile(_graphics, tile.heightsMeters, std::as_bytes(std::span(tile.faces))));
    // The GPU has them now, and nothing here reads them again.
    tile.heightsMeters = {};
    tile.faces = {};
  }
}

std::optional<TiledGround> TiledGround::Load(Neuron::GraphicsDevice& _graphics, const std::filesystem::path& _path)
{
  std::optional<Heightfield> ground;
  if (LoadGround(_path, ground) != GroundFault::None || !ground.has_value())
  {
    return std::nullopt;
  }
  try
  {
    return std::optional<TiledGround>(std::in_place, _graphics, *ground);
  }
  catch (const std::invalid_argument&)
  {
    return std::nullopt;
  }
}

TiledGround::Drawn TiledGround::Draw(ID3D12GraphicsCommandList* _commandList, std::uint32_t _frameIndex, const Neuron::FlatPipeline& _light,
                                     const Neuron::ShadowMaps& _shadows, const ViewDesc& _view) const
{
  m_pipeline.Begin(_commandList, _frameIndex, _light, _shadows);
  Drawn drawn;
  for (std::size_t index = 0; index < m_tiles.size(); ++index)
  {
    const GroundTile& tile = m_tiles[index];
    if (!IsTileInView(tile, _view.viewProjection))
    {
      continue;
    }
    const std::uint32_t version =
      PickTileVersion(tile.errorMeters, DistanceToTileMeters(tile, _view.cameraPositionMeters), _view.pixelsPerMeter, _view.pixelsAllowed);
    m_pipeline.Draw(_commandList, m_onGpu[index],
                    {.firstMeters = {tile.firstXMeters, tile.firstZMeters},
                     .firstTriangle = FirstTileTriangleOf(version),
                     .triangleCount = TileTrianglesOf(version)});
    ++drawn.tiles;
    drawn.triangles += TileTrianglesOf(version);
  }
  return drawn;
}

} // namespace Game
