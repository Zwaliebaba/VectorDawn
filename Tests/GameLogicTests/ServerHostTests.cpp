#include "pch.h"

#include "ServerHost.h"

#include "GroundFile.h"
#include "Protocol.h"
#include "QuicApi.h"
#include "QuicConnection.h"
#include "SnapshotDecoder.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <thread>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameLogicTests
{

namespace
{

// The network and the server run on threads of their own, so a test asks and then waits, up to ten seconds.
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

// Level land with a hub and three pads.
Game::Arena OrderLand()
{
  return Game::MakeLandscapeArena(Game::Heightfield::Flat({.cellsX = 200, .cellsZ = 200, .spacingMeters = 2.0f}, 0.0f),
                                  Game::ParsePlaces("Hub 60 60 0\nPad.001 300 60 0\nPad.002 60 300 0\nPad.003 300 300 0\n"));
}

} // namespace

TEST_CLASS(ServerHostTests)
{
public:
  // The server as the game starts it, reached the way the game reaches it: over QUIC on localhost.
  TEST_METHOD(AClientIsLetIntoTheFightOverLocalhost)
  {
    const Neuron::QuicApi api;
    Assert::IsTrue(api.IsOpen(), L"MsQuic did not open");

    const std::unique_ptr<Game::ServerHost> host = Game::ServerHost::Start(api, OrderLand(), 0);
    Assert::IsTrue(host != nullptr, L"the server did not start");
    Assert::IsTrue(host->Port() != 0, L"the server has no port");

    const std::unique_ptr<Neuron::QuicConnection> client =
      Neuron::QuicConnection::Connect(api, "localhost", host->Port(), Neuron::ServerTrust::DevelopmentSkipValidation);
    Assert::IsTrue(client != nullptr, L"the client did not start connecting");
    Assert::IsTrue(Eventually([&] { return client->IsConnected(); }), L"the handshake did not finish");

    std::vector<std::byte> bytes;
    Game::Encode(Game::HelloMessage{}, bytes);
    client->Send(Neuron::Delivery::Reliable, bytes);

    // The welcome, and then a second's worth of the fight.
    constexpr int SNAPSHOTS_WANTED = 30;
    Game::WelcomeMessage welcome;
    bool welcomed = false;
    int snapshots = 0;
    std::uint32_t firstTick = 0;
    std::uint32_t lastTick = 0;
    std::chrono::steady_clock::time_point firstAt;
    std::chrono::steady_clock::time_point lastAt;
    Game::SnapshotDecoder decoder;
    Assert::IsTrue(Eventually(
                     [&]
                     {
                       Neuron::Message message;
                       while (client->Receive(message))
                       {
                         Game::MessageKind kind = Game::MessageKind::Hello;
                         if (!Game::PeekKind(message.bytes, kind))
                         {
                           continue;
                         }
                         if (kind == Game::MessageKind::Welcome)
                         {
                           welcomed = Game::Decode(message.bytes, welcome);
                         }
                         else if (kind == Game::MessageKind::Snapshot)
                         {
                           Game::SnapshotMessage snapshot;
                           if (decoder.Decode(message.bytes, snapshot) && snapshot.serverTick > lastTick)
                           {
                             lastTick = snapshot.serverTick;
                             lastAt = std::chrono::steady_clock::now();
                             if (snapshots == 0)
                             {
                               firstTick = lastTick;
                               firstAt = lastAt;
                             }
                             ++snapshots;
                           }
                         }
                       }
                       return welcomed && snapshots >= SNAPSHOTS_WANTED;
                     }),
                   L"the fight was not shown");
    Assert::IsTrue(welcome.version == Game::PROTOCOL_VERSION && welcome.soldier != 0);

    // The fight runs at thirty ticks a second by the clock, give or take what a loaded build machine does to a thread.
    const double seconds = std::chrono::duration<double>(lastAt - firstAt).count();
    const double ticksPerSecond = static_cast<double>(lastTick - firstTick) / seconds;
    Assert::IsTrue(ticksPerSecond > 20.0 && ticksPerSecond < 40.0, L"the fight does not keep time");
  }

  // Every connection is let in, and each is given a soldier of its own (ADR-055).
  TEST_METHOD(TwoClientsAreEachLetIntoTheFight)
  {
    const Neuron::QuicApi api;
    Assert::IsTrue(api.IsOpen(), L"MsQuic did not open");
    const std::unique_ptr<Game::ServerHost> host = Game::ServerHost::Start(api, OrderLand(), 0);
    Assert::IsTrue(host != nullptr, L"the server did not start");

    std::vector<std::unique_ptr<Neuron::QuicConnection>> clients;
    for (int seat = 0; seat < 2; ++seat)
    {
      clients.push_back(Neuron::QuicConnection::Connect(api, "localhost", host->Port(), Neuron::ServerTrust::DevelopmentSkipValidation));
      Assert::IsTrue(clients.back() != nullptr, L"a client did not start connecting");
    }
    std::vector<std::byte> bytes;
    Game::Encode(Game::HelloMessage{}, bytes);
    for (const std::unique_ptr<Neuron::QuicConnection>& client : clients)
    {
      Assert::IsTrue(Eventually([&] { return client->IsConnected(); }), L"a handshake did not finish");
      client->Send(Neuron::Delivery::Reliable, bytes);
    }

    // Each is welcomed as someone else, and is shown the other among the rest.
    Game::SoldierId soldiers[2] = {0, 0};
    bool seesTheOther[2] = {false, false};
    Game::SnapshotDecoder decoders[2];
    Assert::IsTrue(Eventually(
                     [&]
                     {
                       for (std::size_t seat = 0; seat < 2; ++seat)
                       {
                         Neuron::Message message;
                         while (clients[seat]->Receive(message))
                         {
                           Game::MessageKind kind = Game::MessageKind::Hello;
                           if (!Game::PeekKind(message.bytes, kind))
                           {
                             continue;
                           }
                           if (kind == Game::MessageKind::Welcome)
                           {
                             Game::WelcomeMessage welcome;
                             if (Game::Decode(message.bytes, welcome))
                             {
                               soldiers[seat] = welcome.soldier;
                             }
                           }
                           else if (kind == Game::MessageKind::Snapshot)
                           {
                             Game::SnapshotMessage snapshot;
                             if (decoders[seat].Decode(message.bytes, snapshot) && soldiers[1 - seat] != 0)
                             {
                               for (const Game::SoldierView& other : snapshot.others)
                               {
                                 seesTheOther[seat] = seesTheOther[seat] || other.id == soldiers[1 - seat];
                               }
                             }
                           }
                         }
                       }
                       return seesTheOther[0] && seesTheOther[1];
                     }),
                   L"the two were not shown each other");
    Assert::IsTrue(soldiers[0] != 0 && soldiers[1] != 0 && soldiers[0] != soldiers[1]);
  }

  TEST_METHOD(AServerWithNobodyToServeStopsCleanly)
  {
    const Neuron::QuicApi api;
    Assert::IsTrue(api.IsOpen(), L"MsQuic did not open");
    std::unique_ptr<Game::ServerHost> host = Game::ServerHost::Start(api, OrderLand(), 0);
    Assert::IsTrue(host != nullptr, L"the server did not start");
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    host.reset();
  }

  TEST_METHOD(TheDifficultyIsKeptWithinItsRange)
  {
    const Neuron::QuicApi api;
    Assert::IsTrue(api.IsOpen(), L"MsQuic did not open");
    const std::unique_ptr<Game::ServerHost> host = Game::ServerHost::Start(api, OrderLand(), 0);
    Assert::IsTrue(host != nullptr, L"the server did not start");
    Assert::AreEqual(static_cast<int>(Game::DEFAULT_DIFFICULTY), static_cast<int>(host->Difficulty()));
    host->SetDifficulty(0);
    Assert::AreEqual(static_cast<int>(Game::EASIEST_DIFFICULTY), static_cast<int>(host->Difficulty()));
    host->SetDifficulty(99);
    Assert::AreEqual(static_cast<int>(Game::HARDEST_DIFFICULTY), static_cast<int>(host->Difficulty()));
  }
};

} // namespace GameLogicTests
