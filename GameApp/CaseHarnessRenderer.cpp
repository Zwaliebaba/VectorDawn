#include "pch.h"

#include "CaseHarnessRenderer.h"

#include "SkinnedMeshData.h"

namespace Game
{

namespace
{

// A mesh that does not lay out comes back empty, and an empty one draws nothing.
[[nodiscard]] Neuron::SkinnedMeshData LayOut(const Neuron::CmoMesh& _mesh)
{
  Neuron::SkinnedMeshData data;
  (void)Neuron::MakeSkinnedMeshData(_mesh, data);
  return data;
}

} // namespace

CaseHarnessRenderer::CaseHarnessRenderer(Neuron::GraphicsDevice& _graphics, const SoldierRig& _rig, const Neuron::CmoMesh& _case)
  : m_harness(_graphics, MakeCaseHarnessMesh(_rig)),
    m_case(_graphics, LayOut(_case)),
    m_lit(HarnessMaterials(m_harness.Parts(), true)),
    m_dark(HarnessMaterials(m_harness.Parts(), false))
{
}

void CaseHarnessRenderer::DrawShadows(ID3D12GraphicsCommandList* _commandList, Neuron::ShadowMaps& _shadows, const CaseHarness& _harness)
{
  if (_harness.IsShown())
  {
    (void)_shadows.Draw(_commandList, m_harness, _harness.Palette());
    (void)_shadows.Draw(_commandList, m_case, {&_harness.CaseToWorld(), 1});
  }
}

void CaseHarnessRenderer::Draw(ID3D12GraphicsCommandList* _commandList, Neuron::SkinnedPipeline& _pipeline, const CaseHarness& _harness)
{
  if (_harness.IsShown())
  {
    (void)_pipeline.Draw(_commandList, m_harness, _harness.Palette(), _harness.IsHeld() ? m_lit : m_dark);
    (void)_pipeline.Draw(_commandList, m_case, {&_harness.CaseToWorld(), 1});
  }
}

} // namespace Game
