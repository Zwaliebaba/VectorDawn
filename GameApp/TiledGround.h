#pragma once

#include "FlatPipeline.h"
#include "GraphicsDevice.h"
#include "GroundTiles.h"
#include "Heightfield.h"
#include "ShadowMaps.h"
#include "TilePipeline.h"

#include <DirectXMath.h>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string_view>
#include <vector>

namespace Game
{

/// The name of the ground that is drawn in tiles and never walked on, beside the files of the landscape (ADR-056).
inline constexpr std::wstring_view WIDE_GROUND_FILE = L"WideGround.ground";

/// Ground on the GPU as tiles, each drawn in the version its distance allows, and not at all outside the picture (ADR-056).
class TiledGround
{
public:
  /// What a frame is drawn for.
  struct ViewDesc
  {
    DirectX::XMFLOAT4X4 viewProjection{};
    DirectX::XMFLOAT3 cameraPositionMeters{};
    float pixelsPerMeter = 0.0f; // from PixelsPerMeterAtOneMeter
    float pixelsAllowed = 1.0f;  // how far a version may be off on screen
  };

  /// What a frame drew.
  struct Drawn
  {
    std::uint32_t tiles = 0;
    std::uint32_t triangles = 0;
  };

  /// Not to be called between BeginFrame and EndFrame. Ground that is not whole tiles throws std::invalid_argument.
  TiledGround(Neuron::GraphicsDevice& _graphics, const Heightfield& _ground);

  /// The ground of a `.ground` file. Nothing when the file is not there, is refused, or is not whole tiles.
  [[nodiscard]] static std::optional<TiledGround> Load(Neuron::GraphicsDevice& _graphics, const std::filesystem::path& _path);

  [[nodiscard]] std::uint32_t TileCount() const noexcept
  {
    return static_cast<std::uint32_t>(m_tiles.size());
  }

  /// The ground the tiles were made of.
  [[nodiscard]] const Heightfield& Ground() const noexcept
  {
    return m_ground;
  }

  /// Draw the tiles that can be in the picture. `_light` must have begun this frame, and has to begin
  /// again before it draws more.
  Drawn Draw(ID3D12GraphicsCommandList* _commandList, std::uint32_t _frameIndex, const Neuron::FlatPipeline& _light,
             const Neuron::ShadowMaps& _shadows, const ViewDesc& _view) const;

private:
  Neuron::TilePipeline m_pipeline;
  Heightfield m_ground; // kept for whoever asks how high it is: a flight over it (ADR-056)
  // Each tile without its heights and records, which the GPU has, and with what says when to draw it.
  std::vector<GroundTile> m_tiles;
  std::vector<Neuron::TilePipeline::Tile> m_onGpu;
};

} // namespace Game
