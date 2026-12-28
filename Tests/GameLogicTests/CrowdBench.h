#pragma once

#include "OrderDirector.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace GameLogicTests
{

// The crowd benchmark (VD-03, replayed by VD-61): the real `GameServer` on the deployed landscape, with
// simulated clients on loopback wires. It is part of the tests and of nothing that ships. What it measures
// and what it does not is written down in Design/Evidence/G0/VD-03-crowd-baseline.md.

/// Where the players of a scenario are while their steps are timed.
enum class CrowdPlace : std::uint8_t
{
  Hub,   // around the hub, which nobody has to walk to: for the small scenario that always runs
  Site,  // all of them at one site
  Spread // the same number at each site that is walked to
};

struct CrowdScenario
{
  std::string_view name;
  std::size_t players = 0;
  std::size_t awakeAi = 0; // at least this many are awake and stand when the timing starts, and none when zero
  CrowdPlace place = CrowdPlace::Site;
  // A player holds the trigger of the autorifle for the first of these and lets go of it for the second, in turn.
  std::uint32_t burstTicks = 1;
  std::uint32_t restTicks = 0;
  std::uint32_t timedTicks = 1800;
  std::uint32_t splitTicks = 300; // stepped after the timed ones, with the parts of the step timed beside them
  std::uint64_t seed = 23;        // of the orders and of the players
};

/// One timed tick, as it is written to the raw file.
struct CrowdTick
{
  std::chrono::nanoseconds step{0}; // `GameServer::Step` and nothing else
  std::uint32_t tick = 0;
  std::uint32_t awakeAi = 0; // awake, and with plating left
  std::uint32_t playersAlive = 0;
  std::uint32_t bodies = 0; // that stand in the fight, dead or alive, players with them
  std::uint32_t events = 0;
  std::uint64_t sentBytes = 0; // to all clients together
};

/// What one client was sent while the steps were timed. These are the bytes handed to the transport, without its framing.
struct CrowdClient
{
  std::uint64_t snapshotBytes = 0;
  std::uint64_t eventBytes = 0;
  std::uint64_t boardBytes = 0;
  std::uint64_t worstSecondBytes = 0; // the most in any whole second

  [[nodiscard]] std::uint64_t Bytes() const noexcept
  {
    return snapshotBytes + eventBytes + boardBytes;
  }
};

/// Parts of a step, each timed by itself beside the server on the state the step left, one sample for each tick.
struct CrowdSplit
{
  std::vector<double> stepMilliseconds;       // the server's own steps in the same ticks, for comparison
  std::vector<double> leadMilliseconds;       // `WayField::LeadTo` for the parties that are due
  std::vector<double> askMilliseconds;        // `WayField::Toward` for every awake rifleman: more than the server asks
  std::vector<double> interestMilliseconds;   // the grid, and `Interest::Update` for every client
  std::vector<double> snapshotMilliseconds;   // filling and encoding a snapshot for every client
  std::vector<double> eventMilliseconds;      // choosing and encoding the events for every client
  std::vector<double> simulationMilliseconds; // `Simulation::Step` on a copy, in every tenth tick
  std::size_t leads = 0;                      // how many times the ways were led
  // How the parts timed beside the server compare with what it sent.
  std::size_t snapshots = 0;
  std::size_t snapshotsOfSameSize = 0;
  std::size_t toldDifferently = 0;   // clients told of other bodies than the server told them of
  std::size_t eventsOfOtherSize = 0; // clients whose events came to other bytes than the server sent
};

struct CrowdResult
{
  std::string problem; // empty when the run reached what the scenario asks for
  std::vector<CrowdTick> ticks;
  std::vector<CrowdClient> clients;
  CrowdSplit split;
  std::chrono::nanoseconds joinStep{0}; // the step in which every client is welcomed at once
  std::uint32_t setUpTicks = 0;
  std::size_t parties = 0;         // players with an order out when the timing starts
  std::size_t partiesWithWays = 0; // of those, the ones with an awake rifleman, for whom the server keeps ways
  std::size_t sitesHeld = 0;       // how many sites have players at them when the timing starts
  std::uint32_t mostAtASite = 0;   // the largest garrison of one site then, of all its players together
  std::uint32_t playerDeaths = 0;  // while the steps were timed
  std::size_t acknowledged = 0;    // timed inputs that named a snapshot the client holds
  std::size_t refusedMessages = 0; // messages from the server that did not decode
  std::size_t largestDatagram = 0;
  std::size_t mostTold = 0; // the most bodies a client was told of in one tick
};

/// Runs one scenario from the first hello to the last split tick.
[[nodiscard]] CrowdResult RunCrowd(const CrowdScenario& _scenario);

/// The nearest-rank percentile: the smallest sample that at least this part of the samples do not exceed. Zero of none.
[[nodiscard]] double NearestRank(std::span<const double> _samples, std::uint32_t _percent);

/// How far a server that starts a step every tick, and starts late when the one before ran over, falls behind.
struct TickDebt
{
  std::size_t missedTicks = 0;      // steps that took longer than a tick
  double overrunMilliseconds = 0.0; // by how much those did, together
  double mostMilliseconds = 0.0;    // the furthest it was behind at any time
  double lastMilliseconds = 0.0;    // and at the end
};
[[nodiscard]] TickDebt DebtOf(std::span<const double> _stepMilliseconds) noexcept;

[[nodiscard]] std::vector<double> StepMillisecondsOf(const CrowdResult& _result);

/// Writes `<name>-steps.csv` with a line for each timed tick, and adds a line to `summary.csv`, in this directory.
[[nodiscard]] bool WriteCrowd(const std::filesystem::path& _directory, const CrowdScenario& _scenario, const CrowdResult& _result);

/// The value of an environment variable, and nothing when it is not set or is empty.
[[nodiscard]] std::optional<std::string> EnvironmentOf(const char* _name);

} // namespace GameLogicTests
