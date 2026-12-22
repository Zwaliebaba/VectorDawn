#include "pch.h"

#include "BoneTransform.h"

namespace Neuron
{

namespace
{

constexpr float SMALLEST_SCALE = 1.0e-6f;

} // namespace

bool XM_CALLCONV FromMatrix(DirectX::FXMMATRIX _matrix, BoneTransform& _outTransform) noexcept
{
  if (DirectX::XMMatrixIsNaN(_matrix) || DirectX::XMMatrixIsInfinite(_matrix))
  {
    return false;
  }

  // The three rows are the bone's axes, each as long as the scale along it.
  DirectX::XMVECTOR scales = DirectX::XMVectorSet(DirectX::XMVectorGetX(DirectX::XMVector3Length(_matrix.r[0])),
                                                  DirectX::XMVectorGetX(DirectX::XMVector3Length(_matrix.r[1])),
                                                  DirectX::XMVectorGetX(DirectX::XMVector3Length(_matrix.r[2])), 0.0f);
  if (!DirectX::XMVector3Greater(scales, DirectX::XMVectorReplicate(SMALLEST_SCALE)))
  {
    return false;
  }
  DirectX::XMMATRIX turn;
  turn.r[0] = DirectX::XMVector3Normalize(DirectX::XMVectorAndInt(_matrix.r[0], DirectX::g_XMMask3));
  turn.r[1] = DirectX::XMVector3Normalize(DirectX::XMVectorAndInt(_matrix.r[1], DirectX::g_XMMask3));
  turn.r[2] = DirectX::XMVector3Normalize(DirectX::XMVectorAndInt(_matrix.r[2], DirectX::g_XMMask3));
  turn.r[3] = DirectX::g_XMIdentityR3;
  // Axes that run the wrong way round are a mirror. It is folded into the scale along X, which leaves a turn.
  if (DirectX::XMVectorGetX(DirectX::XMVector3Dot(DirectX::XMVector3Cross(turn.r[0], turn.r[1]), turn.r[2])) < 0.0f)
  {
    scales = DirectX::XMVectorSetX(scales, -DirectX::XMVectorGetX(scales));
    turn.r[0] = DirectX::XMVectorNegate(turn.r[0]);
  }

  DirectX::XMStoreFloat3(&_outTransform.translation, _matrix.r[3]);
  DirectX::XMStoreFloat4(&_outTransform.rotation, DirectX::XMQuaternionNormalize(DirectX::XMQuaternionRotationMatrix(turn)));
  DirectX::XMStoreFloat3(&_outTransform.scale, scales);
  return true;
}

} // namespace Neuron
