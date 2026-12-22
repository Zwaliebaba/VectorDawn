#include "pch.h"

#include "PreciseTimer.h"

#include <algorithm>
#include <chrono>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace NeuronCoreTests
{

TEST_CLASS(PreciseTimerTests)
{
public:
  TEST_METHOD(ItNeverWakesEarlyAndNotMuchLate)
  {
    const Neuron::PreciseTimer timer;
    // Thirty steps of a thirtieth of a second, each slept to by its deadline as the server's thread does.
    constexpr std::chrono::microseconds STEP{33'333};
    const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    std::chrono::steady_clock::time_point next = start;
    std::chrono::steady_clock::duration latest{};
    for (int step = 0; step < 30; ++step)
    {
      next += STEP;
      timer.SleepUntil(next);
      const std::chrono::steady_clock::time_point woke = std::chrono::steady_clock::now();
      Assert::IsTrue(woke >= next);
      latest = std::max(latest, woke - next);
    }
    // Sleeping by deadline does not drift, however late a single wake is.
    Assert::IsTrue(std::chrono::steady_clock::now() - start < 30 * STEP + std::chrono::milliseconds(100));
    // A loaded machine can hold any thread back, so only a gross lateness fails here. What the timer
    // gives in a real run is in the run report (ADR-023).
    Assert::IsTrue(latest < std::chrono::milliseconds(100));
  }

  TEST_METHOD(AMomentThatHasPassedIsNotWaitedFor)
  {
    const Neuron::PreciseTimer timer;
    const std::chrono::steady_clock::time_point before = std::chrono::steady_clock::now();
    timer.SleepUntil(before - std::chrono::seconds(5));
    timer.SleepUntil(before);
    Assert::IsTrue(std::chrono::steady_clock::now() - before < std::chrono::milliseconds(50));
  }

  TEST_METHOD(WindowsGivesAPreciseTimer)
  {
    // Every Windows the game runs on has one (Windows 10 1803 and later). Without it the server's thread
    // would quietly go back to waking up to half a step late.
    Assert::IsTrue(Neuron::PreciseTimer().IsPrecise());
  }
};

} // namespace NeuronCoreTests
