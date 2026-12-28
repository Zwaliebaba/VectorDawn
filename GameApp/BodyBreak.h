#pragma once

#include <algorithm>

namespace Game
{

// A fallen body lies whole until this long after the shot, when its fall has ended, and is then gone in
// pieces after this much longer (ADR-099). The server lets the player lie for three seconds.
inline constexpr float BODY_BREAKS_AFTER_SECONDS = 1.6f;
inline constexpr float BODY_BREAKS_FOR_SECONDS = 1.3f;

/// How far a body that fell so long ago has come apart, from 0, whole, to 1, gone.
[[nodiscard]] constexpr float BreakAmount(float _sinceDeathSeconds) noexcept
{
  return std::clamp((_sinceDeathSeconds - BODY_BREAKS_AFTER_SECONDS) / BODY_BREAKS_FOR_SECONDS, 0.0f, 1.0f);
}

} // namespace Game
