#include "pch.h"

#include "DevCertificate.h"
#include "QuicApi.h"
#include "QuicConnection.h"
#include "QuicListener.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <thread>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace NeuronServerTests
{

namespace
{

// The network runs on MsQuic's threads, so a test asks and then waits, up to ten seconds.
template <typename Fn> bool Eventually(Fn&& _condition)
{
  for (int attempt = 0; attempt < 1000; ++attempt)
  {
    if (_condition())
    {
      return true;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  return false;
}

std::vector<std::byte> Filled(std::size_t _count, std::uint8_t _seed)
{
  std::vector<std::byte> bytes(_count);
  for (std::size_t index = 0; index < _count; ++index)
  {
    bytes[index] = static_cast<std::byte>((index * 31 + _seed) & 0xFFU);
  }
  return bytes;
}

bool ReceiveEventually(Neuron::Transport& _transport, Neuron::Message& _outMessage)
{
  return Eventually([&] { return _transport.Receive(_outMessage); });
}

} // namespace

TEST_CLASS(QuicLoopbackTests)
{
public:
  // One test, start to finish, over the real path the game uses: MsQuic on localhost, with the development certificate.
  TEST_METHOD(AClientAndTheServerTalkOverLocalhost)
  {
    const Neuron::QuicApi api;
    Assert::IsTrue(api.IsOpen(), L"MsQuic did not open");

    const std::unique_ptr<Neuron::DevCertificate> certificate = Neuron::DevCertificate::Create();
    Assert::IsTrue(certificate != nullptr, L"the development certificate was not created");

    const std::unique_ptr<Neuron::QuicListener> listener = Neuron::QuicListener::Start(api, *certificate, 0);
    Assert::IsTrue(listener != nullptr, L"the listener did not start");
    Assert::IsTrue(listener->Port() != 0, L"the listener has no port");

    std::unique_ptr<Neuron::QuicConnection> client =
      Neuron::QuicConnection::Connect(api, "localhost", listener->Port(), Neuron::ServerTrust::DevelopmentSkipValidation);
    Assert::IsTrue(client != nullptr, L"the client did not start connecting");

    std::unique_ptr<Neuron::QuicConnection> server;
    Assert::IsTrue(Eventually(
                     [&]
                     {
                       if (server == nullptr)
                       {
                         server = listener->Accept();
                       }
                       return server != nullptr && server->IsConnected() && client->IsConnected();
                     }),
                   L"the handshake did not complete");

    // Reliable, client to server: whole, and in the order sent, however large.
    const std::vector<std::byte> small = Filled(5, 1);
    const std::vector<std::byte> large = Filled(300000, 2);
    client->Send(Neuron::Delivery::Reliable, small);
    client->Send(Neuron::Delivery::Reliable, large);
    client->Send(Neuron::Delivery::Reliable, {});
    Neuron::Message message;
    Assert::IsTrue(ReceiveEventually(*server, message), L"the first reliable message did not arrive");
    Assert::IsTrue(message.delivery == Neuron::Delivery::Reliable && message.bytes == small);
    Assert::IsTrue(ReceiveEventually(*server, message), L"the large reliable message did not arrive");
    Assert::IsTrue(message.delivery == Neuron::Delivery::Reliable && message.bytes == large);
    Assert::IsTrue(ReceiveEventually(*server, message), L"the empty reliable message did not arrive");
    Assert::IsTrue(message.delivery == Neuron::Delivery::Reliable && message.bytes.empty());

    // Reliable, server to client, on the stream the client opened.
    server->Send(Neuron::Delivery::Reliable, small);
    Assert::IsTrue(ReceiveEventually(*client, message), L"the server's reliable message did not arrive");
    Assert::IsTrue(message.delivery == Neuron::Delivery::Reliable && message.bytes == small);

    // Datagrams, both ways. Localhost does not lose them, so each is expected.
    const std::vector<std::byte> datagram = Filled(Neuron::MAX_DATAGRAM_BYTES, 3);
    client->Send(Neuron::Delivery::Datagram, datagram);
    Assert::IsTrue(ReceiveEventually(*server, message), L"the client's datagram did not arrive");
    Assert::IsTrue(message.delivery == Neuron::Delivery::Datagram && message.bytes == datagram);
    server->Send(Neuron::Delivery::Datagram, small);
    Assert::IsTrue(ReceiveEventually(*client, message), L"the server's datagram did not arrive");
    Assert::IsTrue(message.delivery == Neuron::Delivery::Datagram && message.bytes == small);

    // When one end goes, the other finds out.
    Assert::IsTrue(server->IsOpen());
    client.reset();
    Assert::IsTrue(Eventually([&] { return !server->IsOpen(); }), L"the server did not notice the client leaving");
    server.reset();
  }

  TEST_METHOD(AClientWithNoServerFindsOut)
  {
    const Neuron::QuicApi api;
    Assert::IsTrue(api.IsOpen(), L"MsQuic did not open");
    // Port 9 is the discard service; nothing answers QUIC there.
    const std::unique_ptr<Neuron::QuicConnection> client =
      Neuron::QuicConnection::Connect(api, "localhost", 9, Neuron::ServerTrust::DevelopmentSkipValidation);
    Assert::IsTrue(client != nullptr);
    Assert::IsFalse(client->IsConnected());
    client->Send(Neuron::Delivery::Reliable, Filled(10, 4));
    client->Send(Neuron::Delivery::Datagram, Filled(10, 5));
    Neuron::Message message;
    Assert::IsFalse(client->Receive(message));
  }
};

} // namespace NeuronServerTests
