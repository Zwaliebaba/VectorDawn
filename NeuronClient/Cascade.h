#pragma once

#include <DirectXMath.h>

namespace Neuron
{

/// Water that falls over a level edge, as the cascade pipeline draws it (ADR-100). The shaders read it field for field.
struct Cascade
{
  DirectX::XMFLOAT3 lipMeters{}; // the middle of the line the water comes over
  float halfWidthMeters = 1.0f;
  DirectX::XMFLOAT2 along{1.0f, 0.0f};   // along that line, as X and Z, of length one
  DirectX::XMFLOAT2 outward{0.0f, 1.0f}; // across it, the way the water goes, of length one
  float runMeters = 0.0f;                // how far out from the lip it lands
  float footMeters = 0.0f;               // and how high that is
  float poolMeters = 0.0f;               // how high the water stands that it lands in
  float hasPool = 0.0f;                  // one, or zero when it lands on rock
  float scale = 1.0f;                    // how large its pieces are; one for a fall a dozen meters wide
};

static_assert(sizeof(Cascade) == 13 * sizeof(float));

} // namespace Neuron
