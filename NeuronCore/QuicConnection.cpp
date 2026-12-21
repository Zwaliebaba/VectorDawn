#include "pch.h"

#include "QuicConnection.h"

#include "QuicApi.h"
#include "QuicInternal.h"

#include <algorithm>
#include <cstring>
#include <utility>

namespace Neuron
{

namespace
{

constexpr std::size_t FRAME_PREFIX_BYTES = sizeof(std::uint32_t);

// A reliable message on the stream: its length, little-endian, then its bytes.
[[nodiscard]] std::vector<std::uint8_t> FrameOf(std::span<const std::byte> _bytes)
{
  const auto length = static_cast<std::uint32_t>(_bytes.size());
  std::vector<std::uint8_t> frame(FRAME_PREFIX_BYTES + _bytes.size());
  std::memcpy(frame.data(), &length, FRAME_PREFIX_BYTES);
  if (!_bytes.empty())
  {
    std::memcpy(frame.data() + FRAME_PREFIX_BYTES, _bytes.data(), _bytes.size());
  }
  return frame;
}

// Hand bytes to MsQuic, which owns the send until its completion event gives it back.
[[nodiscard]] std::unique_ptr<QuicSend> MakeSend(std::vector<std::uint8_t> _bytes)
{
  auto send = std::make_unique<QuicSend>();
  send->bytes = std::move(_bytes);
  send->buffer.Length = static_cast<std::uint32_t>(send->bytes.size());
  send->buffer.Buffer = send->bytes.data();
  return send;
}

void SendFrame(QuicConnectionState& _state, std::vector<std::uint8_t> _frame)
{
  // MsQuic owns the send from the call until the stream's SEND_COMPLETE event, which frees it. A call that fails took nothing.
  QuicSend* send = MakeSend(std::move(_frame)).release();
  if (QUIC_FAILED(_state.table->StreamSend(_state.stream, &send->buffer, 1, QUIC_SEND_FLAG_NONE, send)))
  {
    delete send;
  }
}

// Cut whole messages off the front of what the stream has delivered so far.
void TakeMessages(QuicConnectionState& _state)
{
  std::size_t at = 0;
  while (_state.partial.size() - at >= FRAME_PREFIX_BYTES)
  {
    std::uint32_t length = 0;
    std::memcpy(&length, _state.partial.data() + at, FRAME_PREFIX_BYTES);
    if (length > MAX_RELIABLE_BYTES)
    {
      // Nothing after a bad length can be trusted to be a boundary. Drop the connection.
      _state.partial.clear();
      _state.open = false;
      _state.table->ConnectionShutdown(_state.connection, QUIC_CONNECTION_SHUTDOWN_FLAG_NONE, 1);
      return;
    }
    if (_state.partial.size() - at - FRAME_PREFIX_BYTES < length)
    {
      break;
    }
    const auto first = _state.partial.begin() + static_cast<std::ptrdiff_t>(at + FRAME_PREFIX_BYTES);
    Message message{.delivery = Delivery::Reliable, .bytes = {first, first + static_cast<std::ptrdiff_t>(length)}};
    {
      const std::scoped_lock lock(_state.mutex);
      _state.received.push_back(std::move(message));
    }
    at += FRAME_PREFIX_BYTES + length;
  }
  _state.partial.erase(_state.partial.begin(), _state.partial.begin() + static_cast<std::ptrdiff_t>(at));
}

QUIC_STATUS QUIC_API StreamCallback(HQUIC _stream, void* _context, QUIC_STREAM_EVENT* _event)
{
  auto& state = *static_cast<QuicConnectionState*>(_context);
  switch (_event->Type)
  {
  case QUIC_STREAM_EVENT_RECEIVE:
    for (std::uint32_t index = 0; index < _event->RECEIVE.BufferCount; ++index)
    {
      const QUIC_BUFFER& buffer = _event->RECEIVE.Buffers[index];
      const auto* bytes = reinterpret_cast<const std::byte*>(buffer.Buffer);
      state.partial.insert(state.partial.end(), bytes, bytes + buffer.Length);
    }
    TakeMessages(state);
    break;
  case QUIC_STREAM_EVENT_SEND_COMPLETE:
    delete static_cast<QuicSend*>(_event->SEND_COMPLETE.ClientContext);
    break;
  case QUIC_STREAM_EVENT_SHUTDOWN_COMPLETE:
  {
    // The stream is finished in both directions. Its handle is closed here, in its own last callback,
    // which is where MsQuic allows it; the connection's shutdown follows.
    const std::scoped_lock lock(state.mutex);
    if (state.stream == _stream)
    {
      state.stream = nullptr;
    }
    state.table->StreamClose(_stream);
    break;
  }
  default:
    break;
  }
  return QUIC_STATUS_SUCCESS;
}

} // namespace

QUIC_SETTINGS QuicSettings(bool _isServer) noexcept
{
  QUIC_SETTINGS settings{};
  settings.IdleTimeoutMs = 30000;
  settings.IsSet.IdleTimeoutMs = TRUE;
  settings.KeepAliveIntervalMs = 5000;
  settings.IsSet.KeepAliveIntervalMs = TRUE;
  settings.DatagramReceiveEnabled = TRUE;
  settings.IsSet.DatagramReceiveEnabled = TRUE;
  if (_isServer)
  {
    // The connecting side opens the one stream that carries reliable messages.
    settings.PeerBidiStreamCount = 1;
    settings.IsSet.PeerBidiStreamCount = TRUE;
  }
  return settings;
}

QUIC_STATUS QUIC_API QuicConnectionCallback(HQUIC /*_connection*/, void* _context, QUIC_CONNECTION_EVENT* _event)
{
  auto& state = *static_cast<QuicConnectionState*>(_context);
  switch (_event->Type)
  {
  case QUIC_CONNECTION_EVENT_CONNECTED:
    state.connected = true;
    break;
  case QUIC_CONNECTION_EVENT_SHUTDOWN_INITIATED_BY_TRANSPORT:
  case QUIC_CONNECTION_EVENT_SHUTDOWN_INITIATED_BY_PEER:
    state.connected = false;
    state.open = false;
    break;
  case QUIC_CONNECTION_EVENT_SHUTDOWN_COMPLETE:
  {
    state.connected = false;
    state.open = false;
    const std::scoped_lock lock(state.shutdownMutex);
    state.shutdownComplete = true;
    state.shutdownSignal.notify_all();
    break;
  }
  case QUIC_CONNECTION_EVENT_PEER_STREAM_STARTED:
  {
    const std::scoped_lock lock(state.mutex);
    if (state.stream != nullptr)
    {
      return QUIC_STATUS_NOT_SUPPORTED; // the protocol has one stream
    }
    state.stream = _event->PEER_STREAM_STARTED.Stream;
    state.table->SetCallbackHandler(state.stream, reinterpret_cast<void*>(&StreamCallback), &state);
    while (!state.pendingFrames.empty())
    {
      SendFrame(state, std::move(state.pendingFrames.front()));
      state.pendingFrames.pop_front();
    }
    break;
  }
  case QUIC_CONNECTION_EVENT_DATAGRAM_RECEIVED:
  {
    const QUIC_BUFFER& buffer = *_event->DATAGRAM_RECEIVED.Buffer;
    const auto* bytes = reinterpret_cast<const std::byte*>(buffer.Buffer);
    Message message{.delivery = Delivery::Datagram, .bytes = {bytes, bytes + buffer.Length}};
    const std::scoped_lock lock(state.mutex);
    state.received.push_back(std::move(message));
    break;
  }
  case QUIC_CONNECTION_EVENT_DATAGRAM_SEND_STATE_CHANGED:
    if (QUIC_DATAGRAM_SEND_STATE_IS_FINAL(_event->DATAGRAM_SEND_STATE_CHANGED.State))
    {
      delete static_cast<QuicSend*>(_event->DATAGRAM_SEND_STATE_CHANGED.ClientContext);
      _event->DATAGRAM_SEND_STATE_CHANGED.ClientContext = nullptr;
    }
    break;
  default:
    break;
  }
  return QUIC_STATUS_SUCCESS;
}

std::unique_ptr<QuicConnection> QuicConnection::Connect(const QuicApi& _api, const char* _serverName, std::uint16_t _port,
                                                        ServerTrust _trust)
{
  if (!_api.IsOpen())
  {
    return nullptr;
  }
  const QUIC_API_TABLE* table = _api.State().table;
  auto state = std::make_unique<QuicConnectionState>();
  state->table = table;

  QuicAlpn alpn;
  const QUIC_SETTINGS settings = QuicSettings(false);
  if (QUIC_FAILED(
        table->ConfigurationOpen(_api.State().registration, &alpn.buffer, 1, &settings, sizeof(settings), nullptr, &state->configuration)))
  {
    return nullptr;
  }

  QUIC_CREDENTIAL_CONFIG credential{};
  credential.Type = QUIC_CREDENTIAL_TYPE_NONE;
  credential.Flags = QUIC_CREDENTIAL_FLAG_CLIENT;
  if (_trust == ServerTrust::DevelopmentSkipValidation)
  {
    credential.Flags |= QUIC_CREDENTIAL_FLAG_NO_CERTIFICATE_VALIDATION;
  }
  if (QUIC_FAILED(table->ConfigurationLoadCredential(state->configuration, &credential)) ||
      QUIC_FAILED(table->ConnectionOpen(_api.State().registration, &QuicConnectionCallback, state.get(), &state->connection)))
  {
    table->ConfigurationClose(state->configuration);
    return nullptr;
  }

  // From here on the handles are the QuicConnection's to close, whatever fails.
  QuicConnectionState& live = *state;
  auto connection = std::make_unique<QuicConnection>(std::move(state));

  if (QUIC_FAILED(table->ConnectionStart(live.connection, live.configuration, QUIC_ADDRESS_FAMILY_UNSPEC, _serverName, _port)))
  {
    return nullptr;
  }
  live.started = true;

  // The one stream for reliable messages. It is opened now and MsQuic holds what is sent on it until the handshake is done.
  HQUIC stream = nullptr;
  if (QUIC_FAILED(table->StreamOpen(live.connection, QUIC_STREAM_OPEN_FLAG_NONE, &StreamCallback, &live, &stream)))
  {
    return nullptr;
  }
  {
    // The handle is recorded before the stream starts, so that a start that fails later finds it there to clear.
    const std::scoped_lock lock(live.mutex);
    live.stream = stream;
    if (QUIC_FAILED(table->StreamStart(stream, QUIC_STREAM_START_FLAG_IMMEDIATE | QUIC_STREAM_START_FLAG_SHUTDOWN_ON_FAIL)))
    {
      // Refused outright: nothing was queued, so no event will close the handle for us.
      live.stream = nullptr;
      table->StreamClose(stream);
      return nullptr;
    }
  }
  return connection;
}

QuicConnection::QuicConnection(std::unique_ptr<QuicConnectionState> _state) noexcept
  : m_state(std::move(_state))
{
}

QuicConnection::~QuicConnection()
{
  QuicConnectionState& state = *m_state;
  state.open = false;
  if (state.connection != nullptr)
  {
    if (state.started)
    {
      // Shutting down ends the stream, which closes its own handle, and then reports the connection's
      // shutdown as complete. Only after that is it safe to close the handle and free what the callbacks used.
      state.table->ConnectionShutdown(state.connection, QUIC_CONNECTION_SHUTDOWN_FLAG_NONE, 0);
      std::unique_lock lock(state.shutdownMutex);
      state.shutdownSignal.wait(lock, [&state] { return state.shutdownComplete; });
    }
    state.table->ConnectionClose(state.connection);
  }
  if (state.configuration != nullptr)
  {
    state.table->ConfigurationClose(state.configuration);
  }
}

void QuicConnection::Send(Delivery _delivery, std::span<const std::byte> _bytes)
{
  QuicConnectionState& state = *m_state;
  if (!state.open)
  {
    return;
  }

  if (_delivery == Delivery::Datagram)
  {
    if (!state.connected || _bytes.size() > MAX_DATAGRAM_BYTES)
    {
      return;
    }
    const auto* first = reinterpret_cast<const std::uint8_t*>(_bytes.data());
    // As for a frame: the connection's DATAGRAM_SEND_STATE_CHANGED event frees what a successful call took.
    QuicSend* send = MakeSend({first, first + _bytes.size()}).release();
    if (QUIC_FAILED(state.table->DatagramSend(state.connection, &send->buffer, 1, QUIC_SEND_FLAG_NONE, send)))
    {
      delete send;
    }
    return;
  }

  if (_bytes.size() > MAX_RELIABLE_BYTES)
  {
    return;
  }
  const std::scoped_lock lock(state.mutex);
  if (state.stream == nullptr)
  {
    state.pendingFrames.push_back(FrameOf(_bytes));
    return;
  }
  SendFrame(state, FrameOf(_bytes));
}

bool QuicConnection::Receive(Message& _outMessage)
{
  const std::scoped_lock lock(m_state->mutex);
  if (m_state->received.empty())
  {
    return false;
  }
  _outMessage = std::move(m_state->received.front());
  m_state->received.pop_front();
  return true;
}

bool QuicConnection::IsOpen() const
{
  return m_state->open;
}

bool QuicConnection::IsConnected() const noexcept
{
  return m_state->connected;
}

} // namespace Neuron
