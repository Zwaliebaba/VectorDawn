#pragma once

#include <DirectXMath.h>

#include "CmoModel.h"
#include "SkinnedMeshData.h"

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace Game
{

/// Whose a soldier is, which is what it is colored by (ADR-025).
enum class SoldierSide : std::uint8_t
{
  Own,    // the player's own soldier
  Hostile // everyone the player fights
};

/// Other colors for one material of a model, found by the name the model file gives it. Colors are sRGB, as a material's are.
struct MaterialTint
{
  std::wstring_view name;
  DirectX::XMFLOAT3 diffuse{};
  DirectX::XMFLOAT3 emissive{};
};

/// What a side changes of the soldier and its rifle as they were authored. The player's own side changes
/// nothing: the model is authored in its green. A hostile soldier's lights, the material named Glow, are
/// the red of its side's bolts, and its armor is recolored too, because the lights are a few centimeters
/// across and the armor is what is seen at forty meters.
[[nodiscard]] std::span<const MaterialTint> TintsOf(SoldierSide _side) noexcept;

/// What a body of a side glows in as it comes apart (ADR-099), in linear light: the color of its lights.
[[nodiscard]] DirectX::XMFLOAT3 BreakLightOf(SoldierSide _side) noexcept;

// A body that comes apart throws its shadow until this much of it is gone.
inline constexpr float BREAKING_CASTS_BELOW = 0.45f;

/// The materials to draw a mesh's parts with, one for each part in order: the part's own, or a tint's
/// colors where the part's material carries the tint's name. The highlight is the material's own either
/// way. `_parts` are the parts `Neuron::MakeSkinnedMeshData` made of `_mesh`; for any others the parts'
/// own materials come back untouched.
[[nodiscard]] std::vector<Neuron::SkinnedMaterial>
TintedMaterials(const Neuron::CmoMesh& _mesh, std::span<const Neuron::SkinnedPart> _parts, std::span<const MaterialTint> _tints);

} // namespace Game
