#pragma once

#include <DirectXMath.h>

namespace Neuron
{

/// A corner of a river's surface, as RiverVS.hlsl reads it.
struct RiverCorner
{
  DirectX::XMFLOAT3 placeMeters{}; // at the height the water stands at
  float deepMeters = 0.0f;         // how deep it looks, and zero under the bank
  DirectX::XMFLOAT2 flowMetersPerSecond{};
  float foam = 0.0f; // none at zero; from about one it is closed
  float unused = 0.0f;
};

static_assert(sizeof(RiverCorner) == 8 * sizeof(float));

} // namespace Neuron
