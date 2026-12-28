#include "pch.h"

#include "BodyJolt.h"

#include "Motion.h"

#include <algorithm>
#include <cmath>

using namespace DirectX;

namespace Game
{

namespace
{

constexpr float LEAST_LEVEL = 1.0e-3f;
// A shot this far beside the middle of a body twists it as much as any shot does, and one through the middle half of that.
constexpr float FULL_TWIST_METERS = 0.2f;
constexpr float LEAST_TWIST = 0.5f;

} // namespace

void XM_CALLCONV BodyJolt::Strike(FXMVECTOR _feet, FXMVECTOR _point, FXMVECTOR _direction, const JoltSize& _size) noexcept
{
  const XMVECTOR level = XMVectorSetY(_direction, 0.0f);
  if (!(XMVectorGetX(XMVector3Length(level)) > LEAST_LEVEL))
  {
    return;
  }
  XMFLOAT3 along{};
  XMStoreFloat3(&along, XMVector3Normalize(level));
  m_leanX.Kick(_size.leanRadians * along.x);
  m_leanZ.Kick(_size.leanRadians * along.z);

  // Which way a push at that point turns the body around its upright, and by how long a lever.
  XMFLOAT3 lever{};
  XMStoreFloat3(&lever, XMVectorSubtract(_point, _feet));
  const float turnMeters = lever.z * along.x - lever.x * along.z;
  const float part = std::clamp(std::abs(turnMeters) / FULL_TWIST_METERS, LEAST_TWIST, 1.0f);
  m_twist.Kick(std::copysign(_size.twistRadians * part, turnMeters));
}

void BodyJolt::Advance(float _deltaSeconds) noexcept
{
  m_leanX.Advance(_deltaSeconds);
  m_leanZ.Advance(_deltaSeconds);
  m_twist.Advance(_deltaSeconds);
}

void BodyJolt::Rest() noexcept
{
  m_leanX.Rest();
  m_leanZ.Rest();
  m_twist.Rest();
}

XMVECTOR XM_CALLCONV BodyJolt::Turn(float _yawRadians) const noexcept
{
  const XMVECTOR twist = XMQuaternionRotationNormal(g_XMIdentityR1, m_twist.Offset());
  const XMVECTOR lean = XMVectorSet(m_leanX.Offset(), 0.0f, m_leanZ.Offset(), 0.0f);
  const float leanRadians = std::min(XMVectorGetX(XMVector3Length(lean)), JOLT_MOST_LEAN_RADIANS);
  if (!(leanRadians > 0.0f))
  {
    return twist;
  }
  // The lean along the body's own right and forward, and the axis that takes up toward it.
  const XMVECTOR facing = FacingOf(_yawRadians);
  const XMVECTOR inModel =
    XMVectorSet(XMVectorGetX(XMVector3Dot(lean, AcrossOf(facing))), 0.0f, XMVectorGetX(XMVector3Dot(lean, facing)), 0.0f);
  const XMVECTOR axis = XMVector3Normalize(XMVector3Cross(g_XMIdentityR1, inModel));
  return XMQuaternionMultiply(twist, XMQuaternionRotationNormal(axis, leanRadians));
}

} // namespace Game
