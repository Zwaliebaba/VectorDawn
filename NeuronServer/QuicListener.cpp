#include "pch.h"

#include "QuicListener.h"

#include "DevCertificate.h"
#include "QuicApi.h"
#include "QuicConnection.h"
#include "QuicInternal.h"

#include <deque>
#include <mutex>
#include <utility>
#include <vector>

namespace Neuron
{

struct QuicListenerState
{
  const QUIC_API_TABLE* table = nullptr;
  HQUIC configuration = nullptr;
  HQUIC listener = nullptr;
  std::uint16_t port = 0;

  std::mutex mutex;
  std::deque<std::unique_ptr<QuicConnection>> accepted;
  // Connections MsQuic took back because they could not be configured. Their state is kept until the
  // listener goes, in case a callback was already on its way to it.
  std::vector<std::unique_ptr<QuicConnectionState>> refused;
};

namespace
{

QUIC_STATUS QUIC_API ListenerCallback(HQUIC /*_listener*/, void* _context, QUIC_LISTENER_EVENT* _event)
{
  auto& state = *static_cast<QuicListenerState*>(_context);
  if (_event->Type != QUIC_LISTENER_EVENT_NEW_CONNECTION)
  {
    return QUIC_STATUS_SUCCESS;
  }

  auto connectionState = std::make_unique<QuicConnectionState>();
  connectionState->table = state.table;
  connectionState->connection = _event->NEW_CONNECTION.Connection;
  connectionState->started = true;
  state.table->SetCallbackHandler(connectionState->connection, reinterpret_cast<void*>(&QuicConnectionCallback), connectionState.get());

  const QUIC_STATUS status = state.table->ConnectionSetConfiguration(connectionState->connection, state.configuration);
  const std::scoped_lock lock(state.mutex);
  if (QUIC_FAILED(status))
  {
    // Returning the failure hands the connection back to MsQuic, which closes it. It is not ours to close.
    connectionState->connection = nullptr;
    state.refused.push_back(std::move(connectionState));
    return status;
  }
  state.accepted.push_back(std::make_unique<QuicConnection>(std::move(connectionState)));
  return QUIC_STATUS_SUCCESS;
}

} // namespace

std::unique_ptr<QuicListener> QuicListener::Start(const QuicApi& _api, const DevCertificate& _certificate, std::uint16_t _port)
{
  if (!_api.IsOpen())
  {
    return nullptr;
  }
  const QUIC_API_TABLE* table = _api.State().table;
  auto state = std::make_unique<QuicListenerState>();
  state->table = table;

  QuicAlpn alpn;
  const QUIC_SETTINGS settings = QuicSettings(true);
  if (QUIC_FAILED(
        table->ConfigurationOpen(_api.State().registration, &alpn.buffer, 1, &settings, sizeof(settings), nullptr, &state->configuration)))
  {
    return nullptr;
  }

  QUIC_CREDENTIAL_CONFIG credential{};
  credential.Type = QUIC_CREDENTIAL_TYPE_CERTIFICATE_CONTEXT;
  credential.Flags = QUIC_CREDENTIAL_FLAG_NONE;
  // MsQuic's field is not const; it reads the certificate and does not change it.
  credential.CertificateContext = const_cast<void*>(_certificate.Context());
  if (QUIC_FAILED(table->ConfigurationLoadCredential(state->configuration, &credential)) ||
      QUIC_FAILED(table->ListenerOpen(_api.State().registration, &ListenerCallback, state.get(), &state->listener)))
  {
    table->ConfigurationClose(state->configuration);
    return nullptr;
  }

  QUIC_ADDR address{};
  QuicAddrSetFamily(&address, QUIC_ADDRESS_FAMILY_UNSPEC);
  QuicAddrSetPort(&address, _port);
  std::uint32_t addressBytes = sizeof(address);
  if (QUIC_FAILED(table->ListenerStart(state->listener, &alpn.buffer, 1, &address)) ||
      QUIC_FAILED(table->GetParam(state->listener, QUIC_PARAM_LISTENER_LOCAL_ADDRESS, &addressBytes, &address)))
  {
    table->ListenerClose(state->listener);
    table->ConfigurationClose(state->configuration);
    return nullptr;
  }
  state->port = QuicAddrGetPort(&address);
  return std::make_unique<QuicListener>(std::move(state));
}

QuicListener::QuicListener(std::unique_ptr<QuicListenerState> _state) noexcept
  : m_state(std::move(_state))
{
}

QuicListener::~QuicListener()
{
  // Closing the listener waits for its last callback, so nothing is added to the queue after this line.
  m_state->table->ListenerClose(m_state->listener);
  m_state->accepted.clear();
  m_state->table->ConfigurationClose(m_state->configuration);
}

std::uint16_t QuicListener::Port() const noexcept
{
  return m_state->port;
}

std::unique_ptr<QuicConnection> QuicListener::Accept()
{
  const std::scoped_lock lock(m_state->mutex);
  if (m_state->accepted.empty())
  {
    return nullptr;
  }
  std::unique_ptr<QuicConnection> connection = std::move(m_state->accepted.front());
  m_state->accepted.pop_front();
  return connection;
}

} // namespace Neuron
