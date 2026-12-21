#pragma once

#include "Transport.h"

#include <cstdint>
#include <memory>

namespace Neuron
{

class QuicApi;
struct QuicConnectionState;

/// Whether the connecting side checks the server's certificate.
enum class ServerTrust : std::uint8_t
{
  Verify,
  /// Accept any certificate. For the development server's self-signed one, and for nothing that leaves
  /// the developer's machine (ADR-011).
  DevelopmentSkipValidation
};

/// A QUIC connection to one peer, as a `Transport`. Datagrams travel as QUIC datagrams; reliable messages
/// travel length-prefixed on one stream that the connecting side opens. The network runs on MsQuic's own
/// threads and this object is the hand-over point: `Send` and `Receive` belong to one thread of the game.
class QuicConnection final : public Transport
{
public:
  /// Start connecting. The handshake runs in the background: poll `IsConnected`, and `IsOpen` for failure.
  /// Null when the connection could not even be started.
  [[nodiscard]] static std::unique_ptr<QuicConnection> Connect(const QuicApi& _api, const char* _serverName, std::uint16_t _port,
                                                               ServerTrust _trust);

  /// Take over a connection that a listener accepted. The engine's listener is the only caller.
  explicit QuicConnection(std::unique_ptr<QuicConnectionState> _state) noexcept;

  /// Closes the connection and waits until MsQuic has made its last callback for it.
  ~QuicConnection() override;

  void Send(Delivery _delivery, std::span<const std::byte> _bytes) override;
  [[nodiscard]] bool Receive(Message& _outMessage) override;
  [[nodiscard]] bool IsOpen() const override;

  /// True once the handshake is done and until the connection closes.
  [[nodiscard]] bool IsConnected() const noexcept;

private:
  std::unique_ptr<QuicConnectionState> m_state;
};

} // namespace Neuron
