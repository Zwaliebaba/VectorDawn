#include "pch.h"

#include "PreciseTimer.h"

#include "WindowsHeaders.h"

#include <thread>

namespace Neuron
{

namespace
{

// A waitable timer counts in steps of a hundred nanoseconds.
using TimerTicks = std::chrono::duration<long long, std::ratio<1, 10'000'000>>;

} // namespace

PreciseTimer::PreciseTimer() noexcept
  : m_timer(CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS))
{
}

PreciseTimer::~PreciseTimer()
{
  if (m_timer != nullptr)
  {
    CloseHandle(m_timer);
  }
}

void PreciseTimer::SleepUntil(std::chrono::steady_clock::time_point _moment) const
{
  const TimerTicks left = std::chrono::duration_cast<TimerTicks>(_moment - std::chrono::steady_clock::now());
  if (left.count() <= 0)
  {
    return;
  }
  // A negative time is one counted from now.
  LARGE_INTEGER due;
  due.QuadPart = -left.count();
  if (m_timer == nullptr || SetWaitableTimer(m_timer, &due, 0, nullptr, nullptr, FALSE) == FALSE ||
      WaitForSingleObject(m_timer, INFINITE) != WAIT_OBJECT_0)
  {
    std::this_thread::sleep_until(_moment);
  }
}

} // namespace Neuron
