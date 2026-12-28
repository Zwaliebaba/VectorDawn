#include "pch.h"

#include "CrowdBench.h"

#include "StepRecord.h"
#include "Transport.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameLogicTests
{

namespace
{

// Set to `all`, or to the name of one scenario, and that much of the matrix is measured. It takes
// minutes and wants a Release build and a quiet machine, so without it only the small scenario runs.
constexpr const char* MATRIX_VARIABLE = "VECTORDAWN_CROWD_MATRIX";
// The directory the raw step times and the summary are written to.
constexpr const char* OUTPUT_VARIABLE = "VECTORDAWN_CROWD_OUT";

// Small enough for every run of the suite: six players around the hub, and the garrisons of two of them on their way.
constexpr CrowdScenario SMALL{.name = "small", .players = 6, .awakeAi = 8, .place = CrowdPlace::Hub, .timedTicks = 60, .splitTicks = 40};

constexpr std::array<CrowdScenario, 10> MATRIX{{
  {.name = "spread-8", .players = 8, .place = CrowdPlace::Spread},
  {.name = "spread-60", .players = 60, .place = CrowdPlace::Spread},
  {.name = "spread-200", .players = 200, .place = CrowdPlace::Spread},
  {.name = "clustered-8", .players = 8, .place = CrowdPlace::Site},
  {.name = "clustered-60", .players = 60, .place = CrowdPlace::Site},
  {.name = "clustered-200", .players = 200, .place = CrowdPlace::Site},
  {.name = "ai-spread-200", .players = 200, .awakeAi = 600, .place = CrowdPlace::Spread, .timedTicks = 1200, .splitTicks = 160},
  {.name = "ai-clustered-200", .players = 200, .awakeAi = 600, .place = CrowdPlace::Site, .timedTicks = 1200, .splitTicks = 160},
  // Beside what was asked for: the 60 players and 180 bodies of ADR-059, and the worst case with the players
  // shooting in bursts as the garrison does instead of without end.
  {.name = "ai-clustered-60", .players = 60, .awakeAi = 120, .place = CrowdPlace::Site},
  {.name = "bursts-clustered-200",
   .players = 200,
   .awakeAi = 600,
   .place = CrowdPlace::Site,
   .burstTicks = 20,
   .restTicks = 45,
   .timedTicks = 1200,
   .splitTicks = 160},
}};

void CheckSound(const CrowdScenario& _scenario, const CrowdResult& _result)
{
  const std::wstring problem(_result.problem.begin(), _result.problem.end());
  Assert::IsTrue(_result.problem.empty(), problem.c_str());
  Assert::AreEqual(static_cast<std::size_t>(_scenario.timedTicks), _result.ticks.size());
  Assert::AreEqual(_scenario.players, _result.clients.size());
  // Every message was read, every input named the snapshot its client had just taken, and no datagram was too large.
  Assert::AreEqual(std::size_t{0}, _result.refusedMessages);
  Assert::AreEqual(_scenario.players * _scenario.timedTicks, _result.acknowledged);
  Assert::IsTrue(_result.largestDatagram <= Neuron::MAX_DATAGRAM_BYTES);
  Assert::IsTrue(_result.joinStep.count() > 0);
  std::uint32_t before = _result.ticks.front().tick - 1;
  std::uint64_t sentBytes = 0;
  for (const CrowdTick& tick : _result.ticks)
  {
    Assert::AreEqual(before + 1, tick.tick);
    before = tick.tick;
    Assert::IsTrue(tick.step.count() > 0);
    sentBytes += tick.sentBytes;
  }
  Assert::IsTrue(_result.ticks.front().awakeAi >= _scenario.awakeAi);
  Assert::IsTrue(_scenario.awakeAi != 0 || _result.ticks.front().awakeAi == 0);
  // What the clients were sent adds up to what the ticks sent.
  std::uint64_t receivedBytes = 0;
  for (const CrowdClient& client : _result.clients)
  {
    Assert::IsTrue(client.snapshotBytes > 0 && client.worstSecondBytes <= client.Bytes());
    receivedBytes += client.Bytes();
  }
  Assert::IsTrue(sentBytes == receivedBytes);
  // The parts that are timed beside the server do the server's work: the same events for every client, and the same bodies.
  // A body between the two distances of ADR-061 is told of by who held it before, which an `Interest` made late cannot know.
  Assert::IsTrue(!_result.split.stepMilliseconds.empty());
  Assert::IsTrue(_scenario.place == CrowdPlace::Spread || _result.split.toldDifferently == 0);
  Assert::AreEqual(std::size_t{0}, _result.split.eventsOfOtherSize);
  Assert::IsTrue(_scenario.awakeAi == 0 || (_result.partiesWithWays > 0 && _result.split.leads > 0));
}

} // namespace

TEST_CLASS(CrowdBaselineTests)
{
public:
  // Design/07-multi-agent-implementation-plan.md, VD-03: why the baseline keeps every step and does not read `StepRecord`.
  TEST_METHOD(TheNearestRankIsASampleWhereTheRecordOnlyKnowsTheLongest)
  {
    std::vector<double> trace(98, 2.0);
    trace.push_back(60.0);
    trace.push_back(280.0);
    Assert::AreEqual(60.0, NearestRank(trace, 99), 0.0);
    Assert::AreEqual(280.0, NearestRank(trace, 100), 0.0);
    Assert::AreEqual(2.0, NearestRank(trace, 50), 0.0);

    // The record counts everything over 50 milliseconds together, and answers with the longest of it.
    Game::StepRecord record;
    for (const double step : trace)
    {
      record.Add(std::chrono::microseconds(std::llround(step * 1000.0)));
    }
    Assert::AreEqual(280.0, record.QuantileMilliseconds(0.99), 1.0e-9);
    Assert::IsTrue(record.StepsOverATick() == 2U);

    // Neither the order of the samples nor a single one of them upsets it.
    std::ranges::reverse(trace);
    Assert::AreEqual(60.0, NearestRank(trace, 99), 0.0);
    Assert::AreEqual(7.0, NearestRank(std::array{7.0}, 99), 0.0);
    Assert::AreEqual(0.0, NearestRank(std::vector<double>{}, 99), 0.0);
  }

  TEST_METHOD(DebtGrowsWithEveryLateStepAndIsPaidOffByTheQuickOnes)
  {
    // Two steps of 50 ms are 33.3 ms late together, and each step of 10 ms makes 23.3 of it good.
    const TickDebt debt = DebtOf(std::array{10.0, 50.0, 50.0, 10.0, 10.0});
    Assert::IsTrue(debt.missedTicks == 2U);
    Assert::AreEqual(100.0 / 3.0, debt.overrunMilliseconds, 1.0e-9);
    Assert::AreEqual(100.0 / 3.0, debt.mostMilliseconds, 1.0e-9);
    Assert::AreEqual(0.0, debt.lastMilliseconds, 1.0e-9);
    Assert::AreEqual(50.0 / 3.0, DebtOf(std::array{10.0, 50.0}).lastMilliseconds, 1.0e-9);
  }

  TEST_METHOD(ASmallCrowdIsMeasuredSoundlyAndTheSameWayTwice)
  {
    const CrowdResult first = RunCrowd(SMALL);
    CheckSound(SMALL, first);
    // With so few near everything fits in a datagram, so an encoder that has caught up writes what the server's wrote.
    Assert::AreEqual(first.split.snapshots, first.split.snapshotsOfSameSize);
    Assert::AreEqual(std::size_t{2}, first.parties);

    const CrowdResult second = RunCrowd(SMALL);
    CheckSound(SMALL, second);
    Assert::AreEqual(first.setUpTicks, second.setUpTicks);
    for (std::size_t tick = 0; tick < first.ticks.size(); ++tick)
    {
      Assert::IsTrue(first.ticks[tick].sentBytes == second.ticks[tick].sentBytes && first.ticks[tick].events == second.ticks[tick].events &&
                     first.ticks[tick].awakeAi == second.ticks[tick].awakeAi);
    }
  }

  // Runs nothing unless it is asked to. It judges the harness and never the times: what they mean is for whoever reads them.
  TEST_METHOD(TheWholeMatrixIsMeasuredWhenItIsAskedFor)
  {
    const std::optional<std::string> wanted = EnvironmentOf(MATRIX_VARIABLE);
    if (!wanted.has_value())
    {
      Logger::WriteMessage("Set VECTORDAWN_CROWD_MATRIX to all, and VECTORDAWN_CROWD_OUT to a directory, to measure the crowd.");
      return;
    }
    const std::optional<std::string> directory = EnvironmentOf(OUTPUT_VARIABLE);
    if (!directory.has_value())
    {
      Assert::Fail(L"VECTORDAWN_CROWD_OUT names no directory for the measurements.");
      return;
    }
    std::size_t measured = 0;
    for (const CrowdScenario& scenario : MATRIX)
    {
      if (*wanted != "all" && scenario.name != *wanted)
      {
        continue;
      }
      const CrowdResult result = RunCrowd(scenario);
      Assert::IsTrue(WriteCrowd(*directory, scenario, result), L"The measurements could not be written.");
      CheckSound(scenario, result);
      ++measured;
    }
    Assert::IsTrue(measured > 0, L"No scenario has that name.");
  }
};

} // namespace GameLogicTests
