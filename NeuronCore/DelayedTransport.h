#pragma once

#include "Transport.h"

#include <cstdint>
#include <deque>

namespace Neuron
{

/// The network the latency dial pretends to be on. Every figure is for one direction, so a delay of 50
/// milliseconds is a round trip of 100.
struct LinkConditions
{
  std::uint32_t delayMilliseconds = 0;
  std::uint32_t jitterMilliseconds = 0;  // each message waits up to this much longer, chosen per message
  std::uint32_t datagramLossPercent = 0; // 0 to 100, in each direction
};

/// The latency dial: a transport that passes everything on to another one, late. Localhost has no delay,
/// so without this the game's prediction and rewind would never be exercised.
///
/// Datagrams are delayed, jittered out of order and dropped. Reliable messages are delayed and keep their order.
/// Time comes from the caller through `Advance`, never from a clock, and the choices come from a seeded
/// generator, so a test replays the same network every run. It belongs to one thread, like the game loop it sits in.
class DelayedTransport final : public Transport
{
public:
  DelayedTransport(Transport& _inner, std::uint32_t _seed) noexcept;

  void SetConditions(const LinkConditions& _conditions) noexcept
  {
    m_conditions = _conditions;
  }
  [[nodiscard]] const LinkConditions& Conditions() const noexcept
  {
    return m_conditions;
  }

  /// Move time on: pass on what was sent long enough ago, and take in what has arrived.
  void Advance(std::uint64_t _nowMilliseconds);

  void Send(Delivery _delivery, std::span<const std::byte> _bytes) override;
  [[nodiscard]] bool Receive(Message& _outMessage) override;
  [[nodiscard]] bool IsOpen() const override
  {
    return m_inner.IsOpen();
  }

private:
  struct Held
  {
    std::uint64_t dueMilliseconds = 0;
    Message message;
  };

  // One direction of the link: what is waiting, and when the last reliable message is due, so the next one is not due sooner.
  struct Lane
  {
    std::deque<Held> held;
    std::uint64_t lastReliableDueMilliseconds = 0;
  };

  void Hold(Lane& _lane, Message _message);
  [[nodiscard]] std::uint32_t NextRandom() noexcept;

  Transport& m_inner;
  LinkConditions m_conditions;
  Lane m_outgoing;
  Lane m_incoming;
  std::deque<Message> m_arrived;
  std::uint64_t m_nowMilliseconds = 0;
  std::uint32_t m_random;
};

} // namespace Neuron
