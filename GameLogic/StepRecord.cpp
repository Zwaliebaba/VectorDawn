#include "pch.h"

#include "StepRecord.h"

#include "Tuning.h"

#include <algorithm>
#include <ostream>

namespace Game
{

namespace
{

constexpr std::chrono::nanoseconds BUCKET_WIDTH{100'000};
constexpr std::chrono::nanoseconds TICK_DURATION{1'000'000'000LL / TICKS_PER_SECOND};
constexpr double NANOSECONDS_PER_MILLISECOND = 1.0e6;
constexpr double BUCKET_MILLISECONDS = 0.1;

} // namespace

void StepRecord::Add(std::chrono::nanoseconds _duration) noexcept
{
  const std::chrono::nanoseconds duration = std::max(_duration, std::chrono::nanoseconds{0});
  const auto bucket = static_cast<std::size_t>(duration / BUCKET_WIDTH);
  ++m_buckets[std::min(bucket, BUCKET_COUNT - 1)];
  ++m_steps;
  m_total += duration;
  m_longest = std::max(m_longest, duration);
  if (duration > TICK_DURATION)
  {
    ++m_stepsOverATick;
  }
}

double StepRecord::MeanMilliseconds() const noexcept
{
  return m_steps == 0 ? 0.0 : static_cast<double>(m_total.count()) / static_cast<double>(m_steps) / NANOSECONDS_PER_MILLISECOND;
}

double StepRecord::LongestMilliseconds() const noexcept
{
  return static_cast<double>(m_longest.count()) / NANOSECONDS_PER_MILLISECOND;
}

double StepRecord::QuantileMilliseconds(double _part) const noexcept
{
  if (m_steps == 0)
  {
    return 0.0;
  }
  // The number of steps that must lie at or below the answer.
  const double wanted = std::clamp(_part, 0.0, 1.0) * static_cast<double>(m_steps);
  std::uint64_t seen = 0;
  for (std::size_t bucket = 0; bucket < BUCKET_COUNT - 1; ++bucket)
  {
    seen += m_buckets[bucket];
    if (static_cast<double>(seen) >= wanted)
    {
      return static_cast<double>(bucket + 1) * BUCKET_MILLISECONDS;
    }
  }
  // It lies among the steps too long for a bucket of their own; the longest is all that is known of them.
  return LongestMilliseconds();
}

void StepRecord::Write(std::ostream& _out) const
{
  _out << "server steps: " << m_steps << '\n';
  _out << "step time, milliseconds: mean " << MeanMilliseconds() << ", half within " << QuantileMilliseconds(0.5) << ", 99% within "
       << QuantileMilliseconds(0.99) << ", longest " << LongestMilliseconds() << '\n';
  _out << "steps longer than a tick (" << static_cast<double>(TICK_DURATION.count()) / NANOSECONDS_PER_MILLISECOND
       << " milliseconds): " << m_stepsOverATick << '\n';
}

} // namespace Game
