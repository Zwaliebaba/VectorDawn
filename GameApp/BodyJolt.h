#pragma once

#include <DirectXMath.h>

#include "KickSpring.h"

namespace Game
{

// How a body gives to a blow (ADR-098). It is drawn only: the feet, and the boxes a shot is tested
// against, stay where they are, so a jolt is kept small enough that the armor stays near its boxes.
inline constexpr float JOLT_PEAK_SECONDS = 0.040f;
inline constexpr float JOLT_MOST_LEAN_RADIANS = 0.22f;
inline constexpr float JOLT_MOST_TWIST_RADIANS = 0.60f;

/// How far one blow turns a body, before what earlier blows left of theirs.
struct JoltSize
{
  float leanRadians = 0.0f;
  float twistRadians = 0.0f;
};

/// A body knocked by what hits it: it leans the way the blow was going and twists around the side that
/// was struck, and comes back. Blows are given in the world, and the body may turn under them.
class BodyJolt
{
public:
  /// A blow that lands at `_point` going along `_direction`, on a body whose feet are at `_feet`. One
  /// without a level direction does nothing.
  void XM_CALLCONV Strike(DirectX::FXMVECTOR _feet, DirectX::FXMVECTOR _point, DirectX::FXMVECTOR _direction,
                          const JoltSize& _size) noexcept;
  void Advance(float _deltaSeconds) noexcept;
  void Rest() noexcept;

  /// The turn to give the body in its own model, for a body that faces `_yawRadians`.
  [[nodiscard]] DirectX::XMVECTOR XM_CALLCONV Turn(float _yawRadians) const noexcept;

private:
  KickSpring m_leanX{JOLT_PEAK_SECONDS, JOLT_MOST_LEAN_RADIANS}; // toward +X of the world
  KickSpring m_leanZ{JOLT_PEAK_SECONDS, JOLT_MOST_LEAN_RADIANS};
  KickSpring m_twist{JOLT_PEAK_SECONDS, JOLT_MOST_TWIST_RADIANS};
};

} // namespace Game
