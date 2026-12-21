#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace Neuron
{

/// How a message travels. A datagram may be lost or arrive out of order, and is never late for long.
/// A reliable message arrives, and in the order it was sent.
enum class Delivery : std::uint8_t
{
  Datagram,
  Reliable
};

struct Message
{
  Delivery delivery = Delivery::Datagram;
  std::vector<std::byte> bytes;
};

/// The largest datagram every transport carries. QUIC promises room for about 1200 bytes on any path;
/// this leaves a margin for its own framing.
inline constexpr std::size_t MAX_DATAGRAM_BYTES = 1100;

/// One end of a connection to one peer: the seam between the game and the network. The client reaches the
/// server through one of these and by no other path, whether the server is in the same process or not.
/// A message is delivered whole or not at all, on either kind of delivery.
class Transport
{
public:
  Transport(const Transport&) = delete;
  Transport& operator=(const Transport&) = delete;
  virtual ~Transport() = default;

  /// Hand a message over for sending. It does not block and does not report loss.
  virtual void Send(Delivery _delivery, std::span<const std::byte> _bytes) = 0;

  /// Take the next message that has arrived. False when there is none.
  [[nodiscard]] virtual bool Receive(Message& _outMessage) = 0;

  /// False once the connection is gone for good.
  [[nodiscard]] virtual bool IsOpen() const = 0;

protected:
  Transport() = default;
};

} // namespace Neuron
