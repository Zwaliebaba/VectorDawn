#pragma once

#include "GraphicsDevice.h"
#include "RunnerPack.h"
#include "RunnerRig.h"
#include "SkinnedMesh.h"
#include "ShadowMaps.h"
#include "SkinnedPipeline.h"

#include <DirectXMath.h>

#include <cstdint>
#include <vector>

namespace Game
{

/// Draws a pack of runners (ADR-036). It owns the runner's mesh on the GPU and the colors it is drawn
/// in; how a body moves and how brightly its lights burn is the pack's.
class RunnerRenderer
{
public:
  RunnerRenderer(Neuron::GraphicsDevice& _graphics, const RunnerRig& _rig);

  /// Let every member of the pack cast: draw them into the moving shadow map, which has been begun.
  void DrawShadows(ID3D12GraphicsCommandList* _commandList, Neuron::ShadowMaps& _shadows, const RunnerPack& _pack);

  /// Draw every member of the pack with a pipeline that this frame has begun already: the soldiers'
  /// (`SoldierRenderer::Pipeline`, after its `Draw`), because a frame begins a skinned pipeline once and
  /// its draws are counted together. It returns how many runners the frame had no draw left for.
  std::uint32_t Draw(ID3D12GraphicsCommandList* _commandList, Neuron::SkinnedPipeline& _pipeline, const RunnerPack& _pack);

private:
  Neuron::SkinnedMesh m_runner;
  std::vector<Neuron::SkinnedMaterial> m_materials; // with the lights at full
  std::vector<Neuron::SkinnedMaterial> m_dimmed;
  std::vector<DirectX::XMFLOAT4X4> m_palette;
};

} // namespace Game
