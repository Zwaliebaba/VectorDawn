#pragma once

#include "CaseHarness.h"
#include "CmoModel.h"
#include "GraphicsDevice.h"
#include "ShadowMaps.h"
#include "SkinnedMesh.h"
#include "SkinnedPipeline.h"
#include "SoldierRig.h"

#include <vector>

namespace Game
{

/// Draws the case of a Recover order and the harness it is carried in (ADR-108). It owns the two meshes on the GPU; where
/// they are is the harness's. Both go through the skinned pipeline, because a palette of matrices is what lets the case
/// lean with the back it hangs on: a copy of a mesh (ADR-078) turns around the vertical axis only.
class CaseHarnessRenderer
{
public:
  /// `_case` is the case's model as `SiteModels` holds it, already turned into the world's axes.
  CaseHarnessRenderer(Neuron::GraphicsDevice& _graphics, const SoldierRig& _rig, const Neuron::CmoMesh& _case);

  /// Let the case and the harness cast: draw them into the moving shadow map, which has been begun.
  void DrawShadows(ID3D12GraphicsCommandList* _commandList, Neuron::ShadowMaps& _shadows, const CaseHarness& _harness);

  /// Draw both with a pipeline that this frame has begun already: the soldiers' (`SoldierRenderer::Pipeline`, after its
  /// `Draw`). What the frame has no draw left for is left out.
  void Draw(ID3D12GraphicsCommandList* _commandList, Neuron::SkinnedPipeline& _pipeline, const CaseHarness& _harness);

private:
  Neuron::SkinnedMesh m_harness;
  Neuron::SkinnedMesh m_case;
  std::vector<Neuron::SkinnedMaterial> m_lit;  // while the latch holds
  std::vector<Neuron::SkinnedMaterial> m_dark; // and while it does not
};

} // namespace Game
