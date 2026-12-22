#include "pch.h"

#include "BoneTransform.h"

using namespace DirectX;

namespace Neuron
{

namespace
{

constexpr float SMALLEST_SCALE = 1.0e-6f;

} // namespace

bool XM_CALLCONV FromMatrix(FXMMATRIX _matrix, BoneTransform& _outTransform) noexcept
{
  if (XMMatrixIsNaN(_matrix) || XMMatrixIsInfinite(_matrix))
  {
    return false;
  }

  // The three rows are the bone's axes, each as long as the scale along it.
  XMVECTOR scales = XMVectorSet(XMVectorGetX(XMVector3Length(_matrix.r[0])), XMVectorGetX(XMVector3Length(_matrix.r[1])),
                                XMVectorGetX(XMVector3Length(_matrix.r[2])), 0.0f);
  if (!XMVector3Greater(scales, XMVectorReplicate(SMALLEST_SCALE)))
  {
    return false;
  }
  XMMATRIX turn;
  turn.r[0] = XMVector3Normalize(XMVectorAndInt(_matrix.r[0], g_XMMask3));
  turn.r[1] = XMVector3Normalize(XMVectorAndInt(_matrix.r[1], g_XMMask3));
  turn.r[2] = XMVector3Normalize(XMVectorAndInt(_matrix.r[2], g_XMMask3));
  turn.r[3] = g_XMIdentityR3;
  // Axes that run the wrong way round are a mirror. It is folded into the scale along X, which leaves a turn.
  if (XMVectorGetX(XMVector3Dot(XMVector3Cross(turn.r[0], turn.r[1]), turn.r[2])) < 0.0f)
  {
    scales = XMVectorSetX(scales, -XMVectorGetX(scales));
    turn.r[0] = XMVectorNegate(turn.r[0]);
  }

  XMStoreFloat3(&_outTransform.translation, _matrix.r[3]);
  XMStoreFloat4(&_outTransform.rotation, XMQuaternionNormalize(XMQuaternionRotationMatrix(turn)));
  XMStoreFloat3(&_outTransform.scale, scales);
  return true;
}

} // namespace Neuron
