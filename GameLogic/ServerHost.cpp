#include "pch.h"

#include "ServerHost.h"

#include "DevCertificate.h"
#include "PreciseTimer.h"
#include "QuicConnection.h"
#include "QuicListener.h"
#include "Tuning.h"

#include <algorithm>
#include <chrono>
#include <mutex>
#include <utility>

namespace Game
{

namespace
{

constexpr std::chrono::nanoseconds TICK_DURATION{1'000'000'000LL / TICKS_PER_SECOND};
// A thread that was held up for longer than this does not run the missed ticks in a burst; the fight is simply late.
constexpr std::chrono::milliseconds LONGEST_CATCH_UP{250};

} // namespace

std::unique_ptr<ServerHost> ServerHost::Start(const Neuron::QuicApi& _api, Arena _arena, std::uint16_t _port, const WaveTuning& _waves,
                                              const std::filesystem::path& _save)
{
  std::unique_ptr<Neuron::DevCertificate> certificate = Neuron::DevCertificate::Create();
  if (certificate == nullptr)
  {
    return nullptr;
  }
  std::unique_ptr<Neuron::QuicListener> listener = Neuron::QuicListener::Start(_api, *certificate, _port);
  if (listener == nullptr)
  {
    return nullptr;
  }
  return std::make_unique<ServerHost>(std::move(certificate), std::move(listener), std::move(_arena), _waves, _save);
}

ServerHost::ServerHost(std::unique_ptr<Neuron::DevCertificate> _certificate, std::unique_ptr<Neuron::QuicListener> _listener, Arena _arena,
                       const WaveTuning& _waves, const std::filesystem::path& _save)
  : m_certificate(std::move(_certificate)),
    m_listener(std::move(_listener)),
    m_server(std::move(_arena), _waves, _save),
    m_isMixed(_waves.mixesRunners),
    m_thread([this](const std::stop_token& _stop) { Run(_stop); })
{
}

ServerHost::~ServerHost() = default;

std::uint16_t ServerHost::Port() const noexcept
{
  return m_listener->Port();
}

ServerHost::Pace ServerHost::PaceSoFar() const
{
  const std::scoped_lock lock(m_paceMutex);
  return m_pace;
}

void ServerHost::SetDifficulty(std::uint8_t _difficulty) noexcept
{
  m_difficulty.store(std::clamp(_difficulty, EASIEST_DIFFICULTY, HARDEST_DIFFICULTY));
}

void ServerHost::Run(const std::stop_token& _stop)
{
  // The thread sleeps to each step's deadline on a timer of its own: the system's would wake it up to half a step late.
  const Neuron::PreciseTimer timer;
  std::chrono::steady_clock::time_point nextTick = std::chrono::steady_clock::now();
  std::uint8_t difficulty = DEFAULT_DIFFICULTY;
  bool isMixed = m_isMixed.load();
  while (!_stop.stop_requested())
  {
    if (const std::uint8_t wanted = m_difficulty.load(); wanted != difficulty)
    {
      difficulty = wanted;
      m_server.SetSoldierTuning(SoldierTuningFor(difficulty));
      m_server.SetRunnerTuning(RunnerTuningFor(difficulty));
    }
    if (const bool wanted = m_isMixed.load(); wanted != isMixed)
    {
      isMixed = wanted;
      m_server.SetMixesRunners(isMixed);
    }
    if (m_client == nullptr)
    {
      m_client = m_listener->Accept();
      if (m_client != nullptr)
      {
        m_server.Attach(*m_client);
      }
    }
    const std::chrono::steady_clock::time_point started = std::chrono::steady_clock::now();
    m_server.Step();
    const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
    // Only a fight is worth timing: before the client is in, a step does nothing.
    if (m_server.Player() != 0)
    {
      const std::scoped_lock lock(m_paceMutex);
      m_pace.stepTime.Add(now - started);
      m_pace.lateness.Add(started - nextTick);
    }

    nextTick += TICK_DURATION;
    if (now - nextTick > LONGEST_CATCH_UP)
    {
      nextTick = now;
    }
    timer.SleepUntil(nextTick);
  }
}

} // namespace Game
