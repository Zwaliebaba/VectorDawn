#include "pch.h"

#include "DelayedTransport.h"

#include <algorithm>
#include <utility>

namespace Neuron
{

DelayedTransport::DelayedTransport(Transport& _inner, std::uint32_t _seed) noexcept
  : m_inner(_inner),
    m_random(_seed != 0 ? _seed : 1)
{
}

std::uint32_t DelayedTransport::NextRandom() noexcept
{
  // xorshift32: small, and the same on every compiler, which a standard distribution is not.
  m_random ^= m_random << 13U;
  m_random ^= m_random >> 17U;
  m_random ^= m_random << 5U;
  return m_random;
}

void DelayedTransport::Hold(Lane& _lane, Message _message)
{
  if (_message.delivery == Delivery::Datagram && NextRandom() % 100U < m_conditions.datagramLossPercent)
  {
    return;
  }
  const std::uint32_t jitterMilliseconds = m_conditions.jitterMilliseconds > 0 ? NextRandom() % (m_conditions.jitterMilliseconds + 1U) : 0U;
  std::uint64_t dueMilliseconds = m_nowMilliseconds + m_conditions.delayMilliseconds + jitterMilliseconds;
  if (_message.delivery == Delivery::Reliable)
  {
    dueMilliseconds = std::max(dueMilliseconds, _lane.lastReliableDueMilliseconds);
    _lane.lastReliableDueMilliseconds = dueMilliseconds;
  }
  _lane.held.push_back({.dueMilliseconds = dueMilliseconds, .message = std::move(_message)});
}

void DelayedTransport::Send(Delivery _delivery, std::span<const std::byte> _bytes)
{
  Hold(m_outgoing, {.delivery = _delivery, .bytes = {_bytes.begin(), _bytes.end()}});
}

void DelayedTransport::Advance(std::uint64_t _nowMilliseconds)
{
  m_nowMilliseconds = std::max(m_nowMilliseconds, _nowMilliseconds);

  Message message;
  while (m_inner.Receive(message))
  {
    Hold(m_incoming, std::move(message));
    message = {};
  }

  // Release in the order held, skipping what is not due yet: jitter lets a later datagram overtake an earlier one,
  // and a reliable message is never due before the one ahead of it.
  const auto release = [this](Lane& _lane, auto&& _pass)
  {
    for (auto held = _lane.held.begin(); held != _lane.held.end();)
    {
      if (held->dueMilliseconds <= m_nowMilliseconds)
      {
        _pass(held->message);
        held = _lane.held.erase(held);
      }
      else
      {
        ++held;
      }
    }
  };
  release(m_outgoing, [this](Message& _held) { m_inner.Send(_held.delivery, _held.bytes); });
  release(m_incoming, [this](Message& _held) { m_arrived.push_back(std::move(_held)); });
}

bool DelayedTransport::Receive(Message& _outMessage)
{
  if (m_arrived.empty())
  {
    return false;
  }
  _outMessage = std::move(m_arrived.front());
  m_arrived.pop_front();
  return true;
}

} // namespace Neuron
