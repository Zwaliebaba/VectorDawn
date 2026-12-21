#pragma once

#include "FlatPipeline.h"
#include "GraphicsDevice.h"
#include "SkinnedMesh.h"
#include "SkinnedPipeline.h"
#include "SoldierCast.h"
#include "SoldierRig.h"

#include <DirectXMath.h>

#include <cstdint>
#include <vector>

namespace Game
{

/// Draws a cast of soldiers, each with its rifle in its hand (ADR-020). It owns the skinned pipeline and
/// the two meshes on the GPU; everything about how a body moves is the cast's.
class SoldierRenderer
{
public:
  SoldierRenderer(Neuron::GraphicsDevice& _graphics, const SoldierRig& _rig);

  /// Draw every member of the cast under the frame's light. Once per frame, between the device's
  /// BeginFrame and EndFrame, before or after the flat pipeline's draws. It returns how many soldiers
  /// were left out because the frame ran out of draws: each soldier takes two.
  std::uint32_t Draw(ID3D12GraphicsCommandList* _commandList, std::uint32_t _frameIndex, const Neuron::FlatPipeline::FrameDesc& _frame,
                     const SoldierCast& _cast);

private:
  Neuron::SkinnedPipeline m_pipeline;
  Neuron::SkinnedMesh m_soldier;
  Neuron::SkinnedMesh m_rifle;
  std::vector<DirectX::XMFLOAT4X4> m_palette;
};

} // namespace Game
