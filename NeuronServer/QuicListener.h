#pragma once

#include <cstdint>
#include <memory>

namespace Neuron
{

class DevCertificate;
class QuicApi;
class QuicConnection;
struct QuicListenerState;

/// The server's door: it accepts QUIC connections on a UDP port and hands each one over as a `QuicConnection`.
/// Destroy the connections it handed out before the `QuicApi` they all came from.
class QuicListener
{
public:
  /// Start listening on every local address. A port of zero lets Windows choose one; `Port` says which.
  /// Null when the listener could not be started.
  [[nodiscard]] static std::unique_ptr<QuicListener> Start(const QuicApi& _api, const DevCertificate& _certificate, std::uint16_t _port);

  explicit QuicListener(std::unique_ptr<QuicListenerState> _state) noexcept;
  QuicListener(const QuicListener&) = delete;
  QuicListener& operator=(const QuicListener&) = delete;

  /// Stops accepting, and closes the connections nobody took.
  ~QuicListener();

  [[nodiscard]] std::uint16_t Port() const noexcept;

  /// The next connection that has arrived, or null. Its handshake may still be running.
  [[nodiscard]] std::unique_ptr<QuicConnection> Accept();

private:
  std::unique_ptr<QuicListenerState> m_state;
};

} // namespace Neuron
