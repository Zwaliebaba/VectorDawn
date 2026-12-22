#include "pch.h"

#include "SoundOcclusion.h"

using namespace DirectX;

namespace Game
{

namespace
{

[[nodiscard]] bool XM_CALLCONV IsBlocked(const Arena& _arena, FXMVECTOR _from, FXMVECTOR _to) noexcept
{
  const XMVECTOR apart = XMVectorSubtract(_to, _from);
  const float meters = XMVectorGetX(XMVector3Length(apart));
  // Also false for a distance that is not a number.
  if (!(meters > OCCLUSION_SHORT_METERS))
  {
    return false;
  }
  return _arena.RayMeters(_from, XMVectorScale(apart, 1.0f / meters), meters - OCCLUSION_SHORT_METERS).has_value();
}

} // namespace

float XM_CALLCONV OcclusionBetween(const Arena& _arena, FXMVECTOR _ears, FXMVECTOR _place) noexcept
{
  const XMVECTOR above = XMVectorAdd(_place, XMVectorSet(0.0f, OCCLUSION_SECOND_RAY_RISE_METERS, 0.0f, 0.0f));
  return (IsBlocked(_arena, _ears, _place) ? 0.5f : 0.0f) + (IsBlocked(_arena, _ears, above) ? 0.5f : 0.0f);
}

} // namespace Game
