#pragma once

#include "Protocol.h"
#include "SkinnedMeshData.h"
#include "SoldierLook.h"

#include <span>
#include <vector>

namespace Game
{

/// What the game changes of the runner as it was authored: its lights, the material named Glow, hold
/// the soldier's green in the file and are white here, the color of no side (Design/04-first-outing.md section 3).
[[nodiscard]] std::span<const MaterialTint> RunnerTints() noexcept;

/// How brightly a runner's lights burn at a moment, from 0 to 1: weak and flickering, each runner to
/// its own rhythm, and rising to full as a blow is wound up, which is how a blow is seen coming.
[[nodiscard]] float RunnerGlow(SoldierId _id, float _seconds, float _windUp) noexcept;

/// What a runner glows in as it comes apart (ADR-099), in linear light, and how thick the slices are.
inline constexpr DirectX::XMFLOAT3 RUNNER_BREAK_LIGHT{0.90f, 0.95f, 1.0f};
inline constexpr float RUNNER_SLICE_METERS = 0.09f;

/// Materials with their own light turned down to `_glow` of what it was, and everything else as it is.
void DimGlow(std::span<const Neuron::SkinnedMaterial> _materials, float _glow, std::vector<Neuron::SkinnedMaterial>& _outMaterials);

} // namespace Game
