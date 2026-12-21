#pragma once

// What the engine's QUIC code shares between NeuronCore and NeuronServer. It is the only header that
// brings in <msquic.h>, and with it <windows.h>; nothing outside the QUIC sources includes it.

#include "WindowsHeaders.h"

#include <msquic.h>

#include "Transport.h"

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <deque>
#include <mutex>
#include <vector>

namespace Neuron
{

/// The application protocol both ends name in the handshake. A peer that names another is refused.
inline constexpr char QUIC_ALPN[] = "vectordawn";

/// The protocol name in the shape MsQuic takes it: a buffer it is free to treat as writable, so a copy and not the literal.
struct QuicAlpn
{
  QuicAlpn() noexcept
  {
    std::memcpy(bytes, QUIC_ALPN, sizeof(bytes));
    buffer.Length = sizeof(bytes);
    buffer.Buffer = bytes;
  }
  QuicAlpn(const QuicAlpn&) = delete;
  QuicAlpn& operator=(const QuicAlpn&) = delete;

  std::uint8_t bytes[sizeof(QUIC_ALPN) - 1]{};
  QUIC_BUFFER buffer{};
};

/// The largest reliable message accepted off the wire. A longer length prefix is a broken or hostile peer.
inline constexpr std::uint32_t MAX_RELIABLE_BYTES = 1U << 20U;

struct QuicApiState
{
  const QUIC_API_TABLE* table = nullptr;
  HQUIC registration = nullptr;
};

/// One send in flight. MsQuic reads the bytes after the call returns, so they live here until it says it is done.
struct QuicSend
{
  QUIC_BUFFER buffer{};
  std::vector<std::uint8_t> bytes;
};

/// Everything a connection's callbacks touch. It outlives the last callback: the owner waits for the
/// connection's shutdown to complete before it lets go.
struct QuicConnectionState
{
  const QUIC_API_TABLE* table = nullptr;
  HQUIC configuration = nullptr; // the connecting side's own; null on an accepted connection
  HQUIC connection = nullptr;
  bool started = false; // a started connection reports its shutdown; one that never started does not

  // Guards the stream handle, the pending sends and the received queue. Recursive, because a send made
  // while a callback holds it must not deadlock if MsQuic ever answers on the same thread.
  std::recursive_mutex mutex;
  HQUIC stream = nullptr;
  std::deque<std::vector<std::uint8_t>> pendingFrames; // reliable sends made before the stream existed
  std::deque<Message> received;

  std::vector<std::byte> partial; // stream bytes that are not a whole message yet; the stream callback's own

  std::atomic<bool> connected{false};
  std::atomic<bool> open{true};

  std::mutex shutdownMutex;
  std::condition_variable shutdownSignal;
  bool shutdownComplete = false;
};

/// The settings both sides share: datagrams on, and an idle timeout that outlasts a breakpoint.
[[nodiscard]] QUIC_SETTINGS QuicSettings(bool _isServer) noexcept;

QUIC_STATUS QUIC_API QuicConnectionCallback(HQUIC _connection, void* _context, QUIC_CONNECTION_EVENT* _event);

} // namespace Neuron
