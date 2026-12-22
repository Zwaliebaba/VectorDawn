#include "pch.h"

#include "SoldierLook.h"

#include <algorithm>
#include <array>
#include <cstddef>

namespace Game
{

namespace
{

// Cold is the player's and hot is everyone else's, as with the lights of their shots (CombatEffects.cpp).
constexpr std::array<MaterialTint, 1> OWN_TINTS{{
  {.name = L"Glow", .diffuse = {0.10f, 0.70f, 0.95f}, .emissive = {0.15f, 0.85f, 1.0f}},
}};

constexpr std::array<MaterialTint, 3> HOSTILE_TINTS{{
  {.name = L"Glow", .diffuse = {0.95f, 0.25f, 0.06f}, .emissive = {1.0f, 0.32f, 0.08f}},
  {.name = L"ArmorGreen", .diffuse = {0.46f, 0.15f, 0.10f}, .emissive = {0.0f, 0.0f, 0.0f}},
  {.name = L"ArmorDark", .diffuse = {0.14f, 0.05f, 0.04f}, .emissive = {0.0f, 0.0f, 0.0f}},
}};

} // namespace

std::span<const MaterialTint> TintsOf(SoldierSide _side) noexcept
{
  if (_side == SoldierSide::Own)
  {
    return OWN_TINTS;
  }
  return HOSTILE_TINTS;
}

std::vector<Neuron::SkinnedMaterial> TintedMaterials(const Neuron::CmoMesh& _mesh, std::span<const Neuron::SkinnedPart> _parts,
                                                     std::span<const MaterialTint> _tints)
{
  std::vector<Neuron::SkinnedMaterial> materials;
  materials.reserve(_parts.size());
  for (const Neuron::SkinnedPart& part : _parts)
  {
    materials.push_back(part.material);
  }
  // A part is a sub-mesh of the file, in the file's order, and the sub-mesh says which material it is.
  if (_parts.size() != _mesh.subMeshes.size())
  {
    return materials;
  }
  for (std::size_t part = 0; part < materials.size(); ++part)
  {
    const std::size_t material = _mesh.subMeshes[part].materialIndex;
    if (material >= _mesh.materials.size())
    {
      continue;
    }
    const auto tint = std::ranges::find(_tints, std::wstring_view(_mesh.materials[material].name), &MaterialTint::name);
    if (tint != _tints.end())
    {
      materials[part].diffuse = tint->diffuse;
      materials[part].emissive = tint->emissive;
    }
  }
  return materials;
}

} // namespace Game
