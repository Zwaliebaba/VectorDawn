#pragma once

#include <chrono>

namespace Neuron
{

/// Sleeps a thread until a moment, to well within a millisecond. `std::this_thread::sleep_until` wakes on
/// the system's timer, which on Windows ticks every 15.6 milliseconds unless some program has asked for
/// more: half a step of a simulation that takes thirty a second. This asks Windows for a timer of its own
/// that does not depend on that tick, and sleeps the coarse way where Windows has none to give.
///
/// It belongs to the one thread that sleeps on it.
class PreciseTimer
{
public:
  PreciseTimer() noexcept;
  ~PreciseTimer();
  PreciseTimer(const PreciseTimer&) = delete;
  PreciseTimer& operator=(const PreciseTimer&) = delete;
  PreciseTimer(PreciseTimer&&) = delete;
  PreciseTimer& operator=(PreciseTimer&&) = delete;

  /// Return at `_moment` or a little after, and at once when it has passed.
  void SleepUntil(std::chrono::steady_clock::time_point _moment) const;

  /// False when Windows gave no timer and `SleepUntil` sleeps the coarse way.
  [[nodiscard]] bool IsPrecise() const noexcept
  {
    return m_timer != nullptr;
  }

private:
  void* m_timer = nullptr; // a waitable timer's handle
};

} // namespace Neuron
