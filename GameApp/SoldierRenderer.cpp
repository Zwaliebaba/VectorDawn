#include "pch.h"

#include "SoldierRenderer.h"

#include "SkinnedMeshData.h"

#include <span>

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
    m_rifle(_graphics, LayOut(_rig.Rifle())),
    m_ownSoldier(TintedMaterials(_rig.Soldier(), m_soldier.Parts(), TintsOf(SoldierSide::Own))),
    m_ownRifle(TintedMaterials(_rig.Rifle(), m_rifle.Parts(), TintsOf(SoldierSide::Own))),
    m_hostileSoldier(TintedMaterials(_rig.Soldier(), m_soldier.Parts(), TintsOf(SoldierSide::Hostile))),
    m_hostileRifle(TintedMaterials(_rig.Rifle(), m_rifle.Parts(), TintsOf(SoldierSide::Hostile)))
{
}

void SoldierRenderer::DrawShadows(ID3D12GraphicsCommandList* _commandList, Neuron::ShadowMaps& _shadows, const SoldierCast& _cast)
{
  for (const SoldierCast::Member& member : _cast.Members())
  {
    if (member.animator.Broken() > BREAKING_CASTS_BELOW)
    {
      continue;
    }
    const DirectX::XMMATRIX modelToWorld = DirectX::XMLoadFloat4x4(&member.modelToWorld);
    member.animator.SoldierPalette(modelToWorld, m_palette);
    // A body the frame has no draw left for goes without a shadow.
    (void)_shadows.Draw(_commandList, m_soldier, m_palette);
    member.animator.RiflePalette(modelToWorld, m_palette);
    (void)_shadows.Draw(_commandList, m_rifle, m_palette);
  }
}

std::uint32_t SoldierRenderer::Draw(ID3D12GraphicsCommandList* _commandList, std::uint32_t _frameIndex,
                                    const Neuron::FlatPipeline::FrameDesc& _frame, const Neuron::ShadowMaps& _shadows,
                                    const SoldierCast& _cast, std::optional<SoldierId> _own)
{
  m_pipeline.Begin(_commandList, _frameIndex, _frame, _shadows);
  std::uint32_t leftOut = 0;
  for (const SoldierCast::Member& member : _cast.Members())
  {
    const float broken = member.animator.Broken();
    if (broken >= 1.0f)
    {
      continue;
    }
    const DirectX::XMMATRIX modelToWorld = DirectX::XMLoadFloat4x4(&member.modelToWorld);
    // No materials at all draws a mesh with its own.
    std::span<const Neuron::SkinnedMaterial> soldierMaterials;
    std::span<const Neuron::SkinnedMaterial> rifleMaterials;
    const bool own = !_own.has_value() || member.id == *_own;
    if (_own.has_value())
    {
      soldierMaterials = own ? m_ownSoldier : m_hostileSoldier;
      rifleMaterials = own ? m_ownRifle : m_hostileRifle;
    }
    member.animator.SoldierPalette(modelToWorld, m_palette);
    const Neuron::SkinnedBreak facets{.light = BreakLightOf(own ? SoldierSide::Own : SoldierSide::Hostile), .amount = broken};
    const auto draw = [&](const Neuron::SkinnedMesh& _mesh, std::span<const Neuron::SkinnedMaterial> _materials)
    {
      return broken > 0.0f ? m_pipeline.DrawBreaking(_commandList, _mesh, m_palette, facets, _materials)
                           : m_pipeline.Draw(_commandList, _mesh, m_palette, _materials);
    };
    if (!draw(m_soldier, soldierMaterials))
    {
      ++leftOut;
      continue;
    }
    member.animator.RiflePalette(modelToWorld, m_palette);
    (void)draw(m_rifle, rifleMaterials);
  }
  return leftOut;
}

} // namespace Game
