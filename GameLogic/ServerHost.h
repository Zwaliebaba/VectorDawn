#pragma once

#include "Arena.h"
#include "GameServer.h"
#include "StepRecord.h"
#include "WaveDirector.h"

#include <cstdint>
#include <memory>
#include <mutex>
#include <stop_token>
#include <thread>

namespace Neuron
{
class DevCertificate;
class QuicApi;
class QuicConnection;
class QuicListener;
} // namespace Neuron

namespace Game
{

/// The server as the MVP runs it: on a thread of its own inside the client's process, listening for QUIC
/// on localhost with a certificate it made for itself (ADR-017). It shares nothing with the client but
/// the network, so the day it gets an executable of its own this class moves there as it is.
///
/// It serves the first client that connects, for as long as it lives.
class ServerHost
{
public:
  /// Make the certificate, start listening and start stepping the fight thirty times a second. A port of
  /// zero lets Windows choose; `Port` says which. Null when the certificate or the listener could not be had.
  [[nodiscard]] static std::unique_ptr<ServerHost> Start(const Neuron::QuicApi& _api, Arena _arena, std::uint16_t _port,
                                                         const WaveTuning& _waves = {});

  /// Take over a listener that is already running. `Start` is the only caller.
  ServerHost(std::unique_ptr<Neuron::DevCertificate> _certificate, std::unique_ptr<Neuron::QuicListener> _listener, Arena _arena,
             const WaveTuning& _waves);
  ServerHost(const ServerHost&) = delete;
  ServerHost& operator=(const ServerHost&) = delete;
  /// Stops the fight, closes the connection and stops listening. Destroy it before the `QuicApi` it was started with.
  ~ServerHost();

  [[nodiscard]] std::uint16_t Port() const noexcept;

  /// How long the steps have taken so far, and how late they started. A copy: the one thing of the
  /// server's that may be read from another thread, and it says nothing of the fight.
  struct Pace
  {
    StepRecord stepTime; // the work of each step
    StepRecord lateness; // how long after its due time each step started
  };
  [[nodiscard]] Pace PaceSoFar() const;

private:
  void Run(const std::stop_token& _stop);

  // In the order they must outlive each other: the thread goes first, then the connection, then the listener.
  std::unique_ptr<Neuron::DevCertificate> m_certificate;
  std::unique_ptr<Neuron::QuicListener> m_listener;
  GameServer m_server;
  std::unique_ptr<Neuron::QuicConnection> m_client;
  mutable std::mutex m_paceMutex;
  Pace m_pace;
  std::jthread m_thread;
};

} // namespace Game
