#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <iosfwd>

namespace Game
{

/// How long the server's steps took: the record that the MVP's third test asks for (Design/03-mvp.md,
/// section 8). It keeps a count for each tenth of a millisecond, so that a run of any length costs the
/// same memory and a slow step in a million still shows.
class StepRecord
{
public:
  /// One step took this long.
  void Add(std::chrono::nanoseconds _duration) noexcept;

  [[nodiscard]] std::uint64_t Steps() const noexcept
  {
    return m_steps;
  }
  [[nodiscard]] double MeanMilliseconds() const noexcept;
  [[nodiscard]] double LongestMilliseconds() const noexcept;
  /// The time that this part of the steps stayed within, from 0 to 1, to a tenth of a millisecond. Zero with no steps.
  [[nodiscard]] double QuantileMilliseconds(double _part) const noexcept;
  /// How many steps took longer than a tick lasts, so that the next one started late.
  [[nodiscard]] std::uint64_t StepsOverATick() const noexcept
  {
    return m_stepsOverATick;
  }

  /// The record as a few lines of text.
  void Write(std::ostream& _out) const;

private:
  // Tenths of a millisecond up to 50 milliseconds, and one count for everything longer.
  static constexpr std::size_t BUCKET_COUNT = 501;

  std::array<std::uint64_t, BUCKET_COUNT> m_buckets{};
  std::uint64_t m_steps = 0;
  std::uint64_t m_stepsOverATick = 0;
  std::chrono::nanoseconds m_total{0};
  std::chrono::nanoseconds m_longest{0};
};

} // namespace Game
