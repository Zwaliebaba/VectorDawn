#pragma once

#include <cstdint>

namespace Game
{

/// The server's dice: a pinned generator (PCG32), so that a fight replays from its seed on any build.
/// Nothing in the simulation draws from the standard library's engines or from the clock.
class Random
{
public:
  explicit constexpr Random(std::uint64_t _seed) noexcept
    : m_state(_seed + INCREMENT)
  {
    (void)Next();
  }

  [[nodiscard]] constexpr std::uint32_t Next() noexcept
  {
    const std::uint64_t old = m_state;
    m_state = old * MULTIPLIER + INCREMENT;
    const auto mixed = static_cast<std::uint32_t>(((old >> 18U) ^ old) >> 27U);
    const auto turn = static_cast<std::uint32_t>(old >> 59U);
    return (mixed >> turn) | (mixed << ((32U - turn) & 31U));
  }

  /// A value from zero up to, and not including, one.
  [[nodiscard]] constexpr float Unit() noexcept
  {
    return static_cast<float>(Next() >> 8U) * UNIT_STEP;
  }

  /// A value from minus one up to, and not including, one.
  [[nodiscard]] constexpr float Signed() noexcept
  {
    return Unit() * 2.0f - 1.0f;
  }

private:
  static constexpr std::uint64_t MULTIPLIER = 6364136223846793005ULL;
  static constexpr std::uint64_t INCREMENT = 1442695040888963407ULL;
  static constexpr float UNIT_STEP = 1.0f / 16777216.0f; // 2^-24: every result is exact in a float

  std::uint64_t m_state;
};

} // namespace Game
