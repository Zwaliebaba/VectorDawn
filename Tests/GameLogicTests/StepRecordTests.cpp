#include "pch.h"

#include "StepRecord.h"

#include <chrono>
#include <cmath>
#include <sstream>
#include <string>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameLogicTests
{

TEST_CLASS(StepRecordTests)
{
public:
  TEST_METHOD(AnEmptyRecordIsAllZero)
  {
    const Game::StepRecord record;
    Assert::IsTrue(record.Steps() == 0U && record.StepsOverATick() == 0U);
    Assert::IsTrue(record.MeanMilliseconds() == 0.0 && record.LongestMilliseconds() == 0.0 && record.QuantileMilliseconds(0.99) == 0.0);
  }

  TEST_METHOD(ItKeepsTheMeanTheLongestAndWhereMostStepsLie)
  {
    Game::StepRecord record;
    // Ninety-nine quick steps and one slow one.
    for (int step = 0; step < 99; ++step)
    {
      record.Add(std::chrono::microseconds(250));
    }
    record.Add(std::chrono::milliseconds(40));
    Assert::IsTrue(record.Steps() == 100U);
    Assert::IsTrue(std::abs(record.MeanMilliseconds() - 0.6475) < 1.0e-9);
    Assert::IsTrue(std::abs(record.LongestMilliseconds() - 40.0) < 1.0e-9);
    // To a tenth of a millisecond, rounded up: 0.25 lies within 0.3.
    Assert::IsTrue(std::abs(record.QuantileMilliseconds(0.5) - 0.3) < 1.0e-9);
    Assert::IsTrue(std::abs(record.QuantileMilliseconds(0.99) - 0.3) < 1.0e-9);
    Assert::IsTrue(std::abs(record.QuantileMilliseconds(1.0) - 40.1) < 1.0e-9);
    // A tick is a thirtieth of a second, so the slow step made the next one late.
    Assert::IsTrue(record.StepsOverATick() == 1U);
  }

  TEST_METHOD(AStepTooLongToCountStillShowsAsTheLongest)
  {
    Game::StepRecord record;
    record.Add(std::chrono::milliseconds(1));
    record.Add(std::chrono::seconds(2));
    record.Add(std::chrono::nanoseconds(-5)); // a clock that stepped back counts as no time at all
    Assert::IsTrue(std::abs(record.QuantileMilliseconds(1.0) - 2000.0) < 1.0e-9);
    Assert::IsTrue(std::abs(record.QuantileMilliseconds(0.3) - 0.1) < 1.0e-9);
  }

  TEST_METHOD(ItWritesItselfAsText)
  {
    Game::StepRecord record;
    record.Add(std::chrono::milliseconds(2));
    std::ostringstream out;
    record.Write(out);
    const std::string text = out.str();
    Assert::IsTrue(text.find("server steps: 1") != std::string::npos);
    Assert::IsTrue(text.find("longest 2") != std::string::npos);
  }
};

} // namespace GameLogicTests
