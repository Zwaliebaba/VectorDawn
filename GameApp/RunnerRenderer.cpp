#include "pch.h"

#include "RunnerRenderer.h"

#include "RunnerLook.h"
#include "SkinnedMeshData.h"

namespace Game
{

namespace
{

// The rig was made from a mesh that lays out, so this cannot come back empty.
[[nodiscard]] Neuron::SkinnedMeshData LayOut(const Neuron::CmoMesh& _mesh)
{
  Neuron::SkinnedMeshData data;
  (void)Neuron::MakeSkinnedMeshData(_mesh, data);
  return data;
}

} // namespace

RunnerRenderer::RunnerRenderer(Neuron::GraphicsDevice& _graphics, const RunnerRig& _rig)
  : m_runner(_graphics, LayOut(_rig.Mesh())),
    m_materials(TintedMaterials(_rig.Mesh(), m_runner.Parts(), RunnerTints()))
{
}

void RunnerRenderer::DrawShadows(ID3D12GraphicsCommandList* _commandList, Neuron::ShadowMaps& _shadows, const RunnerPack& _pack)
{
  for (const RunnerPack::Member& member : _pack.Members())
  {
    member.animator.Palette(DirectX::XMLoadFloat4x4(&member.modelToWorld), m_palette);
    // A body the frame has no draw left for goes without a shadow.
    (void)_shadows.Draw(_commandList, m_runner, m_palette);
  }
}

std::uint32_t RunnerRenderer::Draw(ID3D12GraphicsCommandList* _commandList, Neuron::SkinnedPipeline& _pipeline, const RunnerPack& _pack)
{
  std::uint32_t leftOut = 0;
  for (const RunnerPack::Member& member : _pack.Members())
  {
    member.animator.Palette(DirectX::XMLoadFloat4x4(&member.modelToWorld), m_palette);
    DimGlow(m_materials, member.glow, m_dimmed);
    if (!_pipeline.Draw(_commandList, m_runner, m_palette, m_dimmed))
    {
      ++leftOut;
    }
  }
  return leftOut;
}

} // namespace Game
