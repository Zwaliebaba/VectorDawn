#include "pch.h"

#include "QuicApi.h"

#include "QuicInternal.h"

namespace Neuron
{

QuicApi::QuicApi()
  : m_state(std::make_unique<QuicApiState>())
{
  if (QUIC_FAILED(MsQuicOpen2(&m_state->table)))
  {
    m_state->table = nullptr;
    return;
  }
  const QUIC_REGISTRATION_CONFIG config{"VectorDawn", QUIC_EXECUTION_PROFILE_LOW_LATENCY};
  if (QUIC_FAILED(m_state->table->RegistrationOpen(&config, &m_state->registration)))
  {
    m_state->registration = nullptr;
    MsQuicClose(m_state->table);
    m_state->table = nullptr;
  }
}

QuicApi::~QuicApi()
{
  if (m_state->table != nullptr)
  {
    m_state->table->RegistrationClose(m_state->registration);
    MsQuicClose(m_state->table);
  }
}

bool QuicApi::IsOpen() const noexcept
{
  return m_state->table != nullptr;
}

} // namespace Neuron
