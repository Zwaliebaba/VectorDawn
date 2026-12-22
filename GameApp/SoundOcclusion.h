#pragma once

#include <DirectXMath.h>

#include "Arena.h"

namespace Game
{

// What stands between a sound and the ears (ADR-028). The sound device applies it; this measures it.

/// The second ray goes to a point this far above the sound, so that the edge of cover is a step and not a flicker.
inline constexpr float OCCLUSION_SECOND_RAY_RISE_METERS = 0.5f;
/// A ray stops this short of the sound: a hit lands on the face of cover, and that face is not in its way.
inline constexpr float OCCLUSION_SHORT_METERS = 0.3f;

/// How much of the way from `_ears` to `_place` is blocked by the ground or by cover: 0 when both rays are
/// clear, a half when one is blocked, 1 when both are.
[[nodiscard]] float XM_CALLCONV OcclusionBetween(const Arena& _arena, DirectX::FXMVECTOR _ears, DirectX::FXMVECTOR _place) noexcept;

} // namespace Game
