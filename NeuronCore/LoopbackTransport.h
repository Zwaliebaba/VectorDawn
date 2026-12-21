#pragma once

#include "Transport.h"

#include <deque>
#include <memory>
#include <mutex>

namespace Neuron
{

/// Two ends joined inside the process, with no network between them: what one sends the other receives,
/// at once and without loss. It is for tests, and for running the game where no socket can be opened.
/// The two ends may live on different threads.
class LoopbackTransport final : public Transport
{
public:
  struct Pair
  {
    std::unique_ptr<LoopbackTransport> first;
    std::unique_ptr<LoopbackTransport> second;
  };

  [[nodiscard]] static Pair MakePair();

  ~LoopbackTransport() override;

  void Send(Delivery _delivery, std::span<const std::byte> _bytes) override;
  [[nodiscard]] bool Receive(Message& _outMessage) override;
  [[nodiscard]] bool IsOpen() const override;

private:
  // What both ends share: a queue for each direction, and whether either end has gone.
  struct Wire
  {
    std::mutex mutex;
    std::deque<Message> toFirst;
    std::deque<Message> toSecond;
    bool open = true;
  };

  LoopbackTransport(std::shared_ptr<Wire> _wire, bool _isFirst) noexcept;

  std::shared_ptr<Wire> m_wire;
  bool m_isFirst;
};

} // namespace Neuron
