#include "pch.h"

#include "LoopbackTransport.h"

#include <utility>

namespace Neuron
{

LoopbackTransport::Pair LoopbackTransport::MakePair()
{
  auto wire = std::make_shared<Wire>();
  Pair pair;
  pair.first.reset(new LoopbackTransport(wire, true));
  pair.second.reset(new LoopbackTransport(std::move(wire), false));
  return pair;
}

LoopbackTransport::LoopbackTransport(std::shared_ptr<Wire> _wire, bool _isFirst) noexcept
  : m_wire(std::move(_wire)),
    m_isFirst(_isFirst)
{
}

LoopbackTransport::~LoopbackTransport()
{
  const std::scoped_lock lock(m_wire->mutex);
  m_wire->open = false;
}

void LoopbackTransport::Send(Delivery _delivery, std::span<const std::byte> _bytes)
{
  const std::scoped_lock lock(m_wire->mutex);
  if (!m_wire->open || (_delivery == Delivery::Datagram && _bytes.size() > MAX_DATAGRAM_BYTES))
  {
    return;
  }
  std::deque<Message>& queue = m_isFirst ? m_wire->toSecond : m_wire->toFirst;
  queue.push_back({.delivery = _delivery, .bytes = {_bytes.begin(), _bytes.end()}});
}

bool LoopbackTransport::Receive(Message& _outMessage)
{
  const std::scoped_lock lock(m_wire->mutex);
  std::deque<Message>& queue = m_isFirst ? m_wire->toFirst : m_wire->toSecond;
  if (queue.empty())
  {
    return false;
  }
  _outMessage = std::move(queue.front());
  queue.pop_front();
  return true;
}

bool LoopbackTransport::IsOpen() const
{
  const std::scoped_lock lock(m_wire->mutex);
  return m_wire->open;
}

} // namespace Neuron
