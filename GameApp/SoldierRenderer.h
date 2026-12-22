#pragma once

#include "FlatPipeline.h"
#include "GraphicsDevice.h"
#include "SkinnedMesh.h"
#include "ShadowMaps.h"
#include "SkinnedPipeline.h"
#include "SoldierCast.h"
#include "SoldierLook.h"
#include "SoldierRig.h"

#include <DirectXMath.h>

#include <cstdint>
#include <optional>
#include <vector>

namespace Game
{

/// Draws a cast of soldiers, each with its rifle in its hand (ADR-020). It owns the skinned pipeline and
/// the two meshes on the GPU; everything about how a body moves is the cast's. Each soldier is drawn in
/// the colors of its side (ADR-025).
class SoldierRenderer
{
public:
  SoldierRenderer(Neuron::GraphicsDevice& _graphics, const SoldierRig& _rig);

  /// Let every member of the cast shade the ground, themselves and each other: draw them into the moving
  /// shadow map, which has been begun, in the pose they are then drawn in.
  void DrawShadows(ID3D12GraphicsCommandList* _commandList, Neuron::ShadowMaps& _shadows, const SoldierCast& _cast);

  /// Draw every member of the cast under the frame's light. Once per frame, between the device's
  /// BeginFrame and EndFrame, before or after the flat pipeline's draws. It returns how many soldiers
  /// were left out because the frame ran out of draws: each soldier takes two.
  ///
  /// `_own` is the player's own soldier: it is drawn in the player's colors and everyone else as hostile.
  /// Without it nobody has a side, and everyone is drawn as the model was authored.
  std::uint32_t Draw(ID3D12GraphicsCommandList* _commandList, std::uint32_t _frameIndex, const Neuron::FlatPipeline::FrameDesc& _frame,
                     const Neuron::ShadowMaps& _shadows, const SoldierCast& _cast, std::optional<SoldierId> _own = std::nullopt);

  /// The pipeline the soldiers were drawn with, for whoever draws more skinned bodies in the same frame
  /// after `Draw`: a frame begins a skinned pipeline once, and counts its draws together.
  [[nodiscard]] Neuron::SkinnedPipeline& Pipeline() noexcept
  {
    return m_pipeline;
  }

private:
  Neuron::SkinnedPipeline m_pipeline;
  Neuron::SkinnedMesh m_soldier;
  Neuron::SkinnedMesh m_rifle;
  // What each side draws the two meshes' parts with.
  std::vector<Neuron::SkinnedMaterial> m_ownSoldier;
  std::vector<Neuron::SkinnedMaterial> m_ownRifle;
  std::vector<Neuron::SkinnedMaterial> m_hostileSoldier;
  std::vector<Neuron::SkinnedMaterial> m_hostileRifle;
  std::vector<DirectX::XMFLOAT4X4> m_palette;
};

} // namespace Game
