#pragma once

#include <memory>

namespace Neuron
{

struct QuicApiState;

/// The MsQuic library, opened for as long as this object lives (ADR-010). Create one before any connection
/// or listener, and destroy it after the last of them: closing it waits for everything opened through it.
class QuicApi
{
public:
  QuicApi();
  QuicApi(const QuicApi&) = delete;
  QuicApi& operator=(const QuicApi&) = delete;
  ~QuicApi();

  /// False when the library could not be opened; nothing can be connected then.
  [[nodiscard]] bool IsOpen() const noexcept;

  /// The library's handles, for the engine's own QUIC code. Game code has no use for it.
  [[nodiscard]] const QuicApiState& State() const noexcept
  {
    return *m_state;
  }

private:
  std::unique_ptr<QuicApiState> m_state;
};

} // namespace Neuron
