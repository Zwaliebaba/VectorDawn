#include "pch.h"

#include "SoldierRenderer.h"

#include "SkinnedMeshData.h"

namespace Game
{

namespace
{

// The rig was made from meshes that lay out, so this cannot come back empty for one of its meshes.
[[nodiscard]] Neuron::SkinnedMeshData LayOut(const Neuron::CmoMesh& _mesh)
{
  Neuron::SkinnedMeshData data;
  (void)Neuron::MakeSkinnedMeshData(_mesh, data);
  return data;
}

} // namespace

SoldierRenderer::SoldierRenderer(Neuron::GraphicsDevice& _graphics, const SoldierRig& _rig)
  : m_pipeline(_graphics),
    m_soldier(_graphics, LayOut(_rig.Soldier())),
    m_rifle(_graphics, LayOut(_rig.Rifle()))
{
}

std::uint32_t SoldierRenderer::Draw(ID3D12GraphicsCommandList* _commandList, std::uint32_t _frameIndex,
                                    const Neuron::FlatPipeline::FrameDesc& _frame, const SoldierCast& _cast)
{
  m_pipeline.Begin(_commandList, _frameIndex, _frame);
  std::uint32_t leftOut = 0;
  for (const SoldierCast::Member& member : _cast.Members())
  {
    member.animator.SoldierPalette(member.modelToWorld, m_palette);
    if (!m_pipeline.Draw(_commandList, m_soldier, m_palette))
    {
      ++leftOut;
      continue;
    }
    member.animator.RiflePalette(member.modelToWorld, m_palette);
    (void)m_pipeline.Draw(_commandList, m_rifle, m_palette);
  }
  return leftOut;
}

} // namespace Game
