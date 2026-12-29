#include "pch.h"

#include "GameServer.h"

#include "GroundFile.h"
#include "LoopbackTransport.h"
#include "SnapshotDecoder.h"
#include "StepRecord.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <system_error>
#include <utility>
#include <vector>

using namespace DirectX;
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameLogicTests
{

namespace
{

// A server with its one client on the other end of a wire, as the game will have them.
struct Table
{
  explicit Table(Game::Arena _arena = OrderLand(), const Game::OrderTuning& _tuning = {}, const std::filesystem::path& _save = {})
    : wire(Neuron::LoopbackTransport::MakePair()),
      server(std::move(_arena), _tuning, _save)
  {
    server.Attach(std::move(wire.first));
  }

  // Level land with a hub and three pads.
  static Game::Arena OrderLand()
  {
    return Game::MakeLandscapeArena(Game::Heightfield::Flat({.cellsX = 200, .cellsZ = 200, .spacingMeters = 2.0f}, 0.0f),
                                    Game::ParsePlaces("Hub 60 60 0\nPad.001 300 60 0\nPad.002 60 300 0\nPad.003 300 300 0\n"));
  }

  // A kilometer of it, with the hub in a corner and room to walk 400 m away from it.
  static Game::Arena WideLand()
  {
    return Game::MakeLandscapeArena(Game::Heightfield::Flat({.cellsX = 500, .cellsZ = 500, .spacingMeters = 2.0f}, 0.0f),
                                    Game::ParsePlaces("Hub 100 100 0\nPad.001 800 100 0\nPad.002 100 800 0\nPad.003 800 800 0\n"));
  }

  // The same with the pads so near the hub that a garrison told to can see its way from there.
  static Game::Arena NearLand()
  {
    return Game::MakeLandscapeArena(Game::Heightfield::Flat({.cellsX = 200, .cellsZ = 200, .spacingMeters = 2.0f}, 0.0f),
                                    Game::ParsePlaces("Hub 60 60 0\nPad.001 140 60 0\nPad.002 60 140 0\nPad.003 140 140 0\n"));
  }

  // A garrison that does not wait for the player to come to it.
  static Game::OrderTuning Restless()
  {
    Game::OrderTuning tuning;
    tuning.wakeMeters = 1000.0f;
    tuning.runnerWakeMeters = 1000.0f;
    return tuning;
  }

  template <typename MessageType> void Send(Neuron::Delivery _delivery, const MessageType& _message)
  {
    std::vector<std::byte> bytes;
    Game::Encode(_message, bytes);
    wire.second->Send(_delivery, bytes);
  }

  // Walk at the terminal until within reach of it, as a client would: by input alone.
  void WalkToTerminal()
  {
    const Game::Arena::HubDesc hub = server.Fight().World().Hub();
    for (int tick = 0; tick < 300; ++tick)
    {
      const float towardX = hub.terminalXMeters - snapshot.ownMotion.feet.x;
      const float towardZ = hub.terminalZMeters - snapshot.ownMotion.feet.z;
      if (std::hypot(towardX, towardZ) < Game::TERMINAL_REACH_METERS - 0.5f)
      {
        break;
      }
      Game::InputMessage input;
      input.clientTick = ++clientTick;
      input.frames.push_back({.move = Game::Quantized({.forward = 1.0f, .yawRadians = std::atan2(towardX, towardZ)})});
      Send(Neuron::Delivery::Datagram, input);
      server.Step();
      Take();
    }
    Assert::IsTrue(std::hypot(hub.terminalXMeters - snapshot.ownMotion.feet.x, hub.terminalZMeters - snapshot.ownMotion.feet.z) <
                   Game::TERMINAL_REACH_METERS);
  }

  // Walk to a place until within `_reachMeters` of it, by input alone. The key to sprint is held down all the way.
  void WalkTo(float _xMeters, float _zMeters, float _reachMeters, int _mostTicks)
  {
    for (int tick = 0; tick < _mostTicks; ++tick)
    {
      const float towardX = _xMeters - snapshot.ownMotion.feet.x;
      const float towardZ = _zMeters - snapshot.ownMotion.feet.z;
      if (std::hypot(towardX, towardZ) < _reachMeters)
      {
        break;
      }
      Game::InputMessage input;
      input.clientTick = ++clientTick;
      input.frames.push_back(
        {.move = Game::Quantized({.forward = 1.0f, .yawRadians = std::atan2(towardX, towardZ), .buttons = Game::Button::SPRINT})});
      Send(Neuron::Delivery::Datagram, input);
      server.Step();
      Take();
    }
    Assert::IsTrue(std::hypot(_xMeters - snapshot.ownMotion.feet.x, _zMeters - snapshot.ownMotion.feet.z) < _reachMeters);
  }

  // Walk to the terminal and take the strongest offer there. Returns how many stand at the site for it.
  std::size_t TakeStrongestOrder()
  {
    WalkToTerminal();
    std::uint8_t strongest = 0;
    for (std::uint8_t offer = 1; offer < Game::BOARD_OFFERS; ++offer)
    {
      if (board.board.offers[offer].strength > board.board.offers[strongest].strength)
      {
        strongest = offer;
      }
    }
    const Game::OrderOffer wanted = board.board.offers[strongest];
    Send(Neuron::Delivery::Reliable, Game::TakeOrderMessage{.offer = strongest, .seen = wanted});
    server.Step();
    Take();
    Assert::IsTrue(board.board.stage == Game::OrderStage::Out);
    const Game::GarrisonDesc garrison = Game::GarrisonOf(wanted.strength);
    return garrison.riflemen + garrison.runners;
  }

  void SayHello()
  {
    Send(Neuron::Delivery::Reliable, Game::HelloMessage{});
    server.Step();
    Take();
  }

  // Read everything the server sent, keeping the newest snapshot and every event.
  void Take()
  {
    Neuron::Message message;
    while (wire.second->Receive(message))
    {
      Game::MessageKind kind = Game::MessageKind::Hello;
      Assert::IsTrue(Game::PeekKind(message.bytes, kind));
      if (kind == Game::MessageKind::Welcome)
      {
        Assert::IsTrue(message.delivery == Neuron::Delivery::Reliable);
        Assert::IsTrue(Game::Decode(message.bytes, welcome));
        ++welcomes;
      }
      else if (kind == Game::MessageKind::Snapshot)
      {
        Assert::IsTrue(message.delivery == Neuron::Delivery::Datagram);
        Assert::IsTrue(message.bytes.size() <= Neuron::MAX_DATAGRAM_BYTES);
        Assert::IsTrue(decoder.Decode(message.bytes, snapshot));
        ++snapshots;
      }
      else if (kind == Game::MessageKind::Board)
      {
        Assert::IsTrue(message.delivery == Neuron::Delivery::Reliable);
        Assert::IsTrue(Game::Decode(message.bytes, board));
        ++boards;
      }
      else if (kind == Game::MessageKind::Refused)
      {
        Assert::IsTrue(message.delivery == Neuron::Delivery::Reliable);
        Assert::IsTrue(Game::Decode(message.bytes, refused));
        ++refusals;
      }
      else
      {
        Game::EventsMessage batch;
        Assert::IsTrue(message.delivery == Neuron::Delivery::Reliable);
        Assert::IsTrue(Game::Decode(message.bytes, batch));
        events.insert(events.end(), batch.events.begin(), batch.events.end());
      }
    }
  }

  Neuron::LoopbackTransport::Pair wire;
  Game::GameServer server;
  Game::WelcomeMessage welcome;
  Game::RefusedMessage refused;
  int refusals = 0;
  Game::SnapshotDecoder decoder;
  Game::SnapshotMessage snapshot;
  Game::BoardMessage board;
  std::vector<Game::CombatEvent> events;
  int boards = 0;
  int welcomes = 0;
  int snapshots = 0;
  std::uint32_t clientTick = 0;
};

// One more client at a table: a connection of its own to the same server.
struct Guest
{
  explicit Guest(Game::GameServer& _server)
  {
    Neuron::LoopbackTransport::Pair wire = Neuron::LoopbackTransport::MakePair();
    link = std::move(wire.second);
    seated = _server.Attach(std::move(wire.first));
  }

  template <typename MessageType> void Send(Neuron::Delivery _delivery, const MessageType& _message)
  {
    std::vector<std::byte> bytes;
    Game::Encode(_message, bytes);
    link->Send(_delivery, bytes);
  }

  // Read everything the server sent, keeping the newest of each kind and every event.
  void Take()
  {
    Neuron::Message message;
    while (link->Receive(message))
    {
      Game::MessageKind kind = Game::MessageKind::Hello;
      Assert::IsTrue(Game::PeekKind(message.bytes, kind));
      if (kind == Game::MessageKind::Welcome)
      {
        Assert::IsTrue(Game::Decode(message.bytes, welcome));
        ++welcomes;
      }
      else if (kind == Game::MessageKind::Snapshot)
      {
        Assert::IsTrue(decoder.Decode(message.bytes, snapshot));
        ++snapshots;
      }
      else if (kind == Game::MessageKind::Board)
      {
        Assert::IsTrue(Game::Decode(message.bytes, board));
        ++boards;
      }
      else
      {
        Game::EventsMessage batch;
        Assert::IsTrue(Game::Decode(message.bytes, batch));
        events.insert(events.end(), batch.events.begin(), batch.events.end());
      }
    }
  }

  std::unique_ptr<Neuron::LoopbackTransport> link;
  std::vector<Game::CombatEvent> events;
  bool seated = false;
  Game::WelcomeMessage welcome;
  Game::SnapshotDecoder decoder;
  Game::SnapshotMessage snapshot;
  Game::BoardMessage board;
  int welcomes = 0;
  int snapshots = 0;
  int boards = 0;
};

// The input a client would play on a tick: a run that turns, with a jump and a dash along the way.
Game::MoveInput InputOf(std::uint32_t _clientTick)
{
  Game::MoveInput input{.forward = 1.0f, .right = 0.37f, .yawRadians = 0.013f * static_cast<float>(_clientTick)};
  if (_clientTick % 40 == 7)
  {
    input.buttons |= Game::Button::JUMP;
  }
  if (_clientTick % 50 == 20)
  {
    input.buttons |= Game::Button::DASH;
  }
  return Game::Quantized(input);
}

// An input datagram for a tick, repeating the ticks before it as the client does.
Game::InputMessage DatagramOf(std::uint32_t _clientTick)
{
  Game::InputMessage message;
  message.clientTick = _clientTick;
  for (std::uint32_t back = 0; back < Game::MAX_INPUT_FRAMES && back < _clientTick; ++back)
  {
    Game::InputFrame frame;
    frame.move = InputOf(_clientTick - back);
    message.frames.push_back(frame);
  }
  return message;
}

bool SameMotion(const Game::MotionState& _a, const Game::MotionState& _b)
{
  return _a.feet.x == _b.feet.x && _a.feet.y == _b.feet.y && _a.feet.z == _b.feet.z && _a.velocity.x == _b.velocity.x &&
         _a.velocity.y == _b.velocity.y && _a.velocity.z == _b.velocity.z && _a.energyPoints == _b.energyPoints &&
         _a.dashTicksLeft == _b.dashTicksLeft && _a.buttonsLastTick == _b.buttonsLastTick && _a.grounded == _b.grounded;
}

} // namespace

TEST_CLASS(GameServerTests)
{
public:
  TEST_METHOD(NothingMovesUntilAClientSaysHello)
  {
    Table table;
    for (int tick = 0; tick < 10; ++tick)
    {
      table.server.Step();
    }
    table.Take();
    Assert::IsTrue(table.server.Fight().Tick() == 0U && table.server.Orders() == nullptr);
    Assert::AreEqual(0, table.snapshots);

    // Input from someone who never said hello is not played either.
    table.Send(Neuron::Delivery::Datagram, DatagramOf(1));
    table.server.Step();
    Assert::IsTrue(table.server.Fight().Tick() == 0U);
  }

  TEST_METHOD(HelloIsAnsweredWithTheClientsSoldier)
  {
    Table table;
    table.SayHello();
    Assert::AreEqual(1, table.welcomes);
    Assert::IsTrue(table.welcome.version == Game::PROTOCOL_VERSION);
    Assert::IsTrue(table.welcome.soldier != 0 && table.welcome.soldier == table.server.Player());
    Assert::IsTrue(table.server.Orders() != nullptr);
    // The fight started in the same step, and the client was told how it stands.
    Assert::AreEqual(1, table.snapshots);
    Assert::IsTrue(table.snapshot.serverTick == 1U && table.snapshot.ownId == table.welcome.soldier);
    Assert::AreEqual(60.0f, table.snapshot.ownMotion.feet.x, 1.0e-3f); // the middle of the hub
    Assert::AreEqual(60.0f, table.snapshot.ownMotion.feet.z, 1.0e-3f);

    // A second hello does not make a second soldier.
    table.SayHello();
    Assert::AreEqual(1, table.welcomes);
    Assert::AreEqual(1, static_cast<int>(table.server.Fight().Soldiers().size()));
  }

  TEST_METHOD(AnotherVersionIsNotLetIn)
  {
    Table table;
    table.Send(Neuron::Delivery::Reliable, Game::HelloMessage{.version = static_cast<std::uint8_t>(Game::PROTOCOL_VERSION + 1)});
    table.server.Step();
    table.Take();
    Assert::AreEqual(0, table.welcomes);
    Assert::IsTrue(table.server.Orders() == nullptr);
    // It is told why, once, and by a server that says which version it is.
    Assert::AreEqual(1, table.refusals);
    Assert::IsTrue(table.refused.reason == Game::RefusalReason::OtherVersion);
    Assert::AreEqual(static_cast<int>(Game::PROTOCOL_VERSION), static_cast<int>(table.refused.serverVersion));
  }

  TEST_METHOD(AClientOnOtherGroundIsToldSoAndNotLetIn)
  {
    Game::Arena land = Table::OrderLand();
    land.SetHash(0x1111222233334444ULL);
    Table table(std::move(land));
    table.Send(Neuron::Delivery::Reliable, Game::HelloMessage{.world = 0x1111222233334445ULL});
    table.server.Step();
    table.Take();
    Assert::AreEqual(0, table.welcomes);
    Assert::AreEqual(1, table.refusals);
    Assert::IsTrue(table.refused.reason == Game::RefusalReason::OtherWorld);
    Assert::AreEqual(0, static_cast<int>(table.server.Players()));
    Assert::IsTrue(table.server.Fight().Soldiers().empty());

    // Whatever it says next is not heard, also a hello that would have been let in: it has to come again.
    table.Send(Neuron::Delivery::Reliable, Game::HelloMessage{.world = 0x1111222233334444ULL});
    table.server.Step();
    table.Take();
    Assert::AreEqual(0, table.welcomes);
    Assert::AreEqual(1, table.refusals);

    // Somebody else with the same files is let in beside it.
    Guest guest(table.server);
    guest.Send(Neuron::Delivery::Reliable, Game::HelloMessage{.world = 0x1111222233334444ULL});
    table.server.Step();
    guest.Take();
    Assert::AreEqual(1, guest.welcomes);
    Assert::AreEqual(1, static_cast<int>(table.server.Players()));
  }

  TEST_METHOD(TheServerPlaysWhatTheClientPredicted)
  {
    Table table;
    table.SayHello();
    // The client's own copy of its body, stepped with the same function on the same input.
    Game::MotionState predicted = table.snapshot.ownMotion;
    for (std::uint32_t clientTick = 1; clientTick <= 200; ++clientTick)
    {
      Game::StepMotion(predicted, InputOf(clientTick), table.server.Fight().World());
      table.Send(Neuron::Delivery::Datagram, DatagramOf(clientTick));
      table.server.Step();
      table.Take();
      Assert::IsTrue(table.snapshot.lastClientTickApplied == clientTick);
      Assert::IsTrue(SameMotion(predicted, table.snapshot.ownMotion));
    }
    Assert::IsTrue(predicted.feet.z != 60.0f); // it did go somewhere
  }

  TEST_METHOD(ALostDatagramIsMadeUpForByTheNext)
  {
    Table table;
    table.SayHello();
    std::uint32_t played = 0;
    for (std::uint32_t clientTick = 1; clientTick <= 121; ++clientTick)
    {
      // Every third datagram never arrives, and now and then two in a row.
      const bool lost = clientTick % 3 == 0 || clientTick % 20 == 11;
      if (!lost)
      {
        table.Send(Neuron::Delivery::Datagram, DatagramOf(clientTick));
      }
      table.server.Step();
      table.Take();
      // Each datagram repeats the ticks before it, so no tick of input is skipped: the server plays them
      // all, in order, a tick or two late.
      Assert::IsTrue(table.snapshot.lastClientTickApplied <= clientTick && table.snapshot.lastClientTickApplied + 3 > clientTick);
      Assert::IsTrue(table.snapshot.lastClientTickApplied == played || table.snapshot.lastClientTickApplied == played + 1);
      played = table.snapshot.lastClientTickApplied;
    }
    for (int tick = 0; tick < 4; ++tick)
    {
      table.server.Step();
    }
    table.Take();
    Assert::IsTrue(table.snapshot.lastClientTickApplied == 121U);
  }

  TEST_METHOD(ATickIsNotPlayedTwice)
  {
    Table table;
    table.SayHello();
    Game::MotionState predicted = table.snapshot.ownMotion;
    for (std::uint32_t clientTick = 1; clientTick <= 60; ++clientTick)
    {
      Game::StepMotion(predicted, InputOf(clientTick), table.server.Fight().World());
      table.Send(Neuron::Delivery::Datagram, DatagramOf(clientTick));
      if (clientTick > 2)
      {
        // The network delivers an old datagram again, out of order.
        table.Send(Neuron::Delivery::Datagram, DatagramOf(clientTick - 2));
      }
      table.server.Step();
      table.Take();
      Assert::IsTrue(table.snapshot.lastClientTickApplied == clientTick);
    }
    Assert::IsTrue(SameMotion(predicted, table.snapshot.ownMotion));
  }

  TEST_METHOD(ABurstOfInputIsNotSpentAtOnce)
  {
    Table table;
    table.SayHello();
    const std::uint32_t tickBefore = table.server.Fight().Tick();
    // Twelve ticks of input arrive together: a client that stalled, or one that saved its moves up.
    for (std::uint32_t clientTick = 4; clientTick <= 12; clientTick += 4)
    {
      table.Send(Neuron::Delivery::Datagram, DatagramOf(clientTick));
    }
    table.server.Step();
    table.Take();
    Assert::IsTrue(table.server.Fight().Tick() == tickBefore + 1); // one step of the fight, whatever arrived
    Assert::IsTrue(table.snapshot.lastClientTickApplied == 12U - static_cast<std::uint32_t>(Game::MAX_WAITING_INPUTS) + 1U);
  }

  TEST_METHOD(RubbishIsIgnored)
  {
    Table table;
    table.SayHello();
    const std::vector<std::byte> empty;
    const std::vector<std::byte> unknown{std::byte{0xEE}, std::byte{1}, std::byte{2}};
    std::vector<std::byte> cut;
    Game::Encode(DatagramOf(5), cut);
    cut.pop_back();
    std::vector<std::byte> notForAServer;
    Game::Encode(Game::WelcomeMessage{}, notForAServer);
    for (const std::vector<std::byte>& bytes : {empty, unknown, cut, notForAServer})
    {
      table.wire.second->Send(Neuron::Delivery::Datagram, bytes);
    }
    table.server.Step();
    table.Take();
    Assert::IsTrue(table.snapshot.lastClientTickApplied == 0U);
    Assert::IsTrue(table.snapshot.serverTick == 2U);
  }

  TEST_METHOD(TheClientIsToldOfTheOthersAndOfWhatHappens)
  {
    Table table(Table::NearLand(), Table::Restless());
    table.SayHello();
    (void)table.TakeStrongestOrder();
    for (int tick = 0; tick < 900; ++tick)
    {
      table.server.Step();
      table.Take();
    }
    // How the fight stands travels with the snapshot.
    Assert::IsTrue(table.snapshot.standing == table.server.Orders()->Standing());
    Assert::IsTrue(table.snapshot.playerDeaths == table.server.Orders()->PlayerDeaths());
    Assert::IsTrue(!table.snapshot.others.empty());
    for (const Game::SoldierView& other : table.snapshot.others)
    {
      Assert::IsTrue(other.id != table.welcome.soldier);
    }
    // The garrison found the player, who stood still for it.
    bool fired = false;
    bool hitThePlayer = false;
    for (const Game::CombatEvent& event : table.events)
    {
      fired = fired || event.kind == Game::CombatEventKind::Fired;
      hitThePlayer = hitThePlayer || (event.kind == Game::CombatEventKind::Hit && event.target == table.welcome.soldier);
    }
    Assert::IsTrue(fired && hitThePlayer);
  }

  TEST_METHOD(AFightIsSteppedWellWithinATick)
  {
    // The MVP's third test, on whatever machine runs this: the player and a whole garrison awake, for a minute of the fight.
    Table table(Table::NearLand(), Table::Restless());
    table.SayHello();
    const std::size_t garrison = table.TakeStrongestOrder();
    Game::StepRecord record;
    for (int tick = 0; tick < 1800; ++tick)
    {
      table.Send(Neuron::Delivery::Datagram, DatagramOf(++table.clientTick));
      const std::chrono::steady_clock::time_point started = std::chrono::steady_clock::now();
      table.server.Step();
      record.Add(std::chrono::steady_clock::now() - started);
      table.Take();
    }
    Assert::IsTrue(table.server.Fight().Soldiers().size() == 1 + garrison);
    // A tick is 33 milliseconds. A debug build on a shared build machine is the slowest this will ever run.
    Assert::IsTrue(record.MeanMilliseconds() < 5.0);
    Assert::IsTrue(record.QuantileMilliseconds(0.99) < 15.0);
  }

  TEST_METHOD(ASlugIsTestedAgainstWhatTheClientSaw)
  {
    // A second player runs to and fro before the first, who holds the trigger at where it saw them.
    int shots[2] = {0, 0};
    for (const bool honest : {true, false})
    {
      Table table;
      table.SayHello();
      Guest mark(table.server);
      mark.Send(Neuron::Delivery::Reliable, Game::HelloMessage{});
      table.server.Step();
      table.Take();
      mark.Take();
      const XMFLOAT3 shooter = table.snapshot.ownMotion.feet;
      float side = 1.0f;
      std::vector<Game::SnapshotMessage> history{table.snapshot};
      int hits = 0;
      for (std::uint32_t clientTick = 1; clientTick <= 400; ++clientTick)
      {
        // The client draws the others as they stood five and a half ticks before the newest step.
        constexpr std::size_t BEHIND = 6;
        Game::InputMessage message;
        message.clientTick = clientTick;
        Game::InputFrame frame;
        if (history.size() > BEHIND && !history.back().others.empty() && !history[history.size() - 1 - BEHIND].others.empty())
        {
          const Game::SnapshotMessage& older = history[history.size() - 1 - BEHIND];
          const Game::SnapshotMessage& newer = history[history.size() - BEHIND];
          const XMVECTOR seen = XMVectorLerp(XMLoadFloat3(&older.others[0].feet), XMLoadFloat3(&newer.others[0].feet), 0.5f);
          const XMVECTOR from = XMVectorAdd(XMLoadFloat3(&history.back().ownMotion.feet), XMVectorSet(0.0f, 1.4f, 0.0f, 0.0f));
          const XMVECTOR aimAt = XMVectorAdd(seen, XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f));
          const XMVECTOR toward = XMVector3Normalize(XMVectorSubtract(aimAt, from));
          frame.move = Game::Quantized({.yawRadians = std::atan2(XMVectorGetX(toward), XMVectorGetZ(toward)),
                                        .pitchRadians = std::asin(XMVectorGetY(toward)),
                                        .buttons = Game::Button::FIRE});
          frame.weapon = Game::WeaponKind::Autorifle;
          frame.viewTick = honest ? older.serverTick : history.back().serverTick + 1;
          frame.viewFraction = honest ? 0.5f : 0.0f;
        }
        message.frames.push_back(frame);
        table.Send(Neuron::Delivery::Datagram, message);

        // Twelve meters ahead of the shooter, four to the one side and four to the other.
        const XMFLOAT3 markFeet = mark.snapshot.ownMotion.feet;
        if (std::hypot(shooter.x + side * 4.0f - markFeet.x, shooter.z + 12.0f - markFeet.z) < 0.5f)
        {
          side = -side;
        }
        Game::InputMessage run;
        run.clientTick = clientTick;
        run.frames.push_back(
          {.move = Game::Quantized(
             {.forward = 1.0f, .yawRadians = std::atan2(shooter.x + side * 4.0f - markFeet.x, shooter.z + 12.0f - markFeet.z)})});
        mark.Send(Neuron::Delivery::Datagram, run);

        table.events.clear();
        table.server.Step();
        table.Take();
        mark.Take();
        history.push_back(table.snapshot);
        for (const Game::CombatEvent& event : table.events)
        {
          hits += event.kind == Game::CombatEventKind::Hit && event.source == table.welcome.soldier ? 1 : 0;
        }
      }
      shots[honest ? 0 : 1] = hits;
    }
    // Saying when it saw what it aimed at is what makes the player's aim count. (The mark is killed and
    // stands up again along the way, so the count is of slugs that landed, not of one player's health.)
    Assert::IsTrue(shots[0] > 40);
    Assert::IsTrue(shots[0] > shots[1] * 2);
  }

  TEST_METHOD(AClientIsToldTheBoardOnceAndLeftAloneWithoutAnOrder)
  {
    Table table;
    table.SayHello();
    Assert::IsNotNull(table.server.Orders());
    // The board comes once with the first step, and not again while nothing on it changes.
    Assert::IsTrue(table.boards == 1);
    Assert::IsTrue(table.board.board.offerCount == Game::BOARD_OFFERS);
    Assert::IsTrue(table.board.board.stage == Game::OrderStage::None);
    for (int tick = 0; tick < 900; ++tick)
    {
      table.server.Step();
    }
    table.Take();
    Assert::IsTrue(table.boards == 1);
    // Half a minute in, the player is alone.
    Assert::IsTrue(table.snapshot.others.empty());
    Assert::IsTrue(table.snapshot.standing == 0);
  }

  TEST_METHOD(AnOrderAskedForFromTheMiddleOfTheHubIsNotGiven)
  {
    Table table;
    table.SayHello();
    // The player starts in the middle of the hub, ten meters from the terminal.
    table.Send(Neuron::Delivery::Reliable, Game::TakeOrderMessage{.offer = 0, .seen = table.board.board.offers[0]});
    table.server.Step();
    table.Take();
    Assert::IsTrue(table.boards == 1);
    Assert::IsTrue(table.server.Orders()->Board().stage == Game::OrderStage::None);
  }

  TEST_METHOD(AnOrderIsTakenByWalkingToTheTerminalAndAskingForIt)
  {
    Table table;
    table.SayHello();
    table.WalkToTerminal();

    const Game::OrderOffer wanted = table.board.board.offers[2];
    table.Send(Neuron::Delivery::Reliable, Game::TakeOrderMessage{.offer = 2, .seen = wanted});
    table.server.Step();
    table.Take();
    Assert::IsTrue(table.boards == 2);
    Assert::IsTrue(table.board.board.stage == Game::OrderStage::Out);
    Assert::IsTrue(table.board.board.active == wanted);
    // The garrison is in the world, and the snapshot counts it.
    const Game::GarrisonDesc garrison = Game::GarrisonOf(wanted.strength);
    Assert::IsTrue(table.snapshot.others.size() == garrison.riflemen + garrison.runners);
    table.server.Step();
    table.Take();
    Assert::IsTrue(table.snapshot.standing == garrison.riflemen + garrison.runners);
  }

  TEST_METHOD(TheMoneyThatWasKeptIsOnTheFirstBoard)
  {
    const std::filesystem::path path = std::filesystem::temp_directory_path() / "VectorDawnTests" / "GameServerKept.save";
    Assert::IsTrue(Game::WriteSave(path, {.money = 1300}));
    {
      Table table(Table::OrderLand(), {}, path);
      table.SayHello();
      Assert::IsTrue(table.boards == 1);
      Assert::IsTrue(table.board.board.money == 1300);
      Assert::IsTrue(table.board.board.lastPay == 0);
    }
    // Playing without bringing an order home leaves the file as it was.
    Assert::IsTrue(Game::ReadSave(path) == Game::Save{.money = 1300});
    std::error_code failed;
    std::filesystem::remove(path, failed);
  }

  TEST_METHOD(TheCaseIsLiftedAndPutDownByAskingAndTheClientsOwnBodyIsToldThatItCarries)
  {
    // A pad a hundred meters north of the hub, out between its pylons, with a fabricator beside the way home from it.
    Table table(Game::MakeLandscapeArena(Game::Heightfield::Flat({.cellsX = 200, .cellsZ = 200, .spacingMeters = 2.0f}, 0.0f),
                                         Game::ParsePlaces("Hub 60 60 0\nPad.001 60 170 0\nFabricator.001 75 125 0\n")));
    table.SayHello();
    table.WalkToTerminal();
    const Game::OrderOffer wanted = table.board.board.offers[0];
    Assert::IsTrue(wanted.kind == Game::OrderKind::Recover);
    table.Send(Neuron::Delivery::Reliable, Game::TakeOrderMessage{.offer = 0, .seen = wanted});
    table.server.Step();
    table.Take();
    Assert::IsTrue(table.board.board.stage == Game::OrderStage::Out && table.board.board.caseState == Game::CaseState::AtSite);
    Assert::IsTrue(table.snapshot.standing == 0);

    // Asked for from the terminal: the case stays where it is, and no board is sent.
    const int boards = table.boards;
    table.Send(Neuron::Delivery::Reliable, Game::HandleCaseMessage{.lifts = true});
    table.server.Step();
    table.Take();
    Assert::IsTrue(table.boards == boards && !table.snapshot.ownMotion.carries);

    // To the middle of the hub's way out, and up it to the case.
    table.WalkTo(60.0f, 75.0f, 2.0f, 300);
    table.WalkTo(table.board.board.caseXMeters, table.board.board.caseZMeters, Game::CASE_REACH_METERS - 0.5f, 900);
    table.Send(Neuron::Delivery::Reliable, Game::HandleCaseMessage{.lifts = true});
    table.server.Step();
    table.Take();
    Assert::IsTrue(table.boards == boards + 1 && table.board.board.caseState == Game::CaseState::Carried);
    Assert::IsTrue(table.board.board.packIsOut && table.board.board.packXMeters == 75.0f && table.board.board.packZMeters == 125.0f);
    // The client's own body says so too, which is what its prediction goes by, and the pack is counted for it.
    Assert::IsTrue(table.snapshot.ownMotion.carries);
    table.server.Step();
    table.Take();
    Assert::IsTrue(table.snapshot.standing == Game::PackOf(wanted.strength));

    table.Send(Neuron::Delivery::Reliable, Game::HandleCaseMessage{.lifts = false});
    table.server.Step();
    table.Take();
    Assert::IsTrue(table.board.board.caseState == Game::CaseState::Down && !table.snapshot.ownMotion.carries);
    // Behind the player, who takes one more step in this tick.
    Assert::AreEqual(Game::CASE_BEHIND_METERS,
                     std::hypot(table.snapshot.ownMotion.feet.x - table.board.board.caseXMeters,
                                table.snapshot.ownMotion.feet.z - table.board.board.caseZMeters),
                     0.25f);
  }

  TEST_METHOD(WithoutASaveThePlayerStartsWithNothing)
  {
    Table table;
    table.SayHello();
    Assert::IsTrue(table.board.board.money == 0);
  }

  TEST_METHOD(AModuleIsBoughtByAskingAtTheTerminalAndIsKeptWithTheMoney)
  {
    const std::filesystem::path path = std::filesystem::temp_directory_path() / "VectorDawnTests" / "GameServerModules.save";
    Assert::IsTrue(Game::WriteSave(path, {.money = 1000}));
    {
      Table table(Table::OrderLand(), {}, path);
      table.SayHello();
      // Asked for from the middle of the hub: not sold.
      table.Send(Neuron::Delivery::Reliable, Game::BuyModuleMessage{.module = Game::ModuleKind::JumpJet});
      table.server.Step();
      table.Take();
      Assert::IsTrue(table.boards == 1 && table.board.board.modules == 0);

      table.WalkToTerminal();
      table.Send(Neuron::Delivery::Reliable, Game::BuyModuleMessage{.module = Game::ModuleKind::JumpJet});
      table.server.Step();
      table.Take();
      Assert::IsTrue(table.boards == 2);
      Assert::IsTrue(table.board.board.money == 1000 - Game::JUMP_JET_PRICE);
      Assert::IsTrue(table.board.board.modules == Game::ModuleBit(Game::ModuleKind::JumpJet));
      // The client's own body says so too, which is what its prediction goes by.
      Assert::IsTrue(table.snapshot.ownMotion.modules == Game::ModuleBit(Game::ModuleKind::JumpJet));
      // It is in the file at once, not when the server ends.
      Assert::IsTrue(Game::ReadSave(path) ==
                     Game::Save{.money = 1000 - Game::JUMP_JET_PRICE, .modules = Game::ModuleBit(Game::ModuleKind::JumpJet)});

      // And it works: the jet lifts the player off the ground.
      Game::InputMessage input;
      input.clientTick = ++table.clientTick;
      input.frames.push_back({.move = Game::Quantized({.buttons = Game::Button::JET})});
      table.Send(Neuron::Delivery::Datagram, input);
      table.server.Step();
      table.Take();
      Assert::IsFalse(table.snapshot.ownMotion.grounded);
      Assert::IsTrue(table.snapshot.ownMotion.velocity.y > 9.0f);
    }
    {
      // The next run starts with it fitted.
      Table table(Table::OrderLand(), {}, path);
      table.SayHello();
      Assert::IsTrue(table.board.board.modules == Game::ModuleBit(Game::ModuleKind::JumpJet));
      table.server.Step();
      table.Take();
      Assert::IsTrue(table.snapshot.ownMotion.modules == Game::ModuleBit(Game::ModuleKind::JumpJet));
    }
    std::error_code failed;
    std::filesystem::remove(path, failed);
  }

  TEST_METHOD(ASecondClientGetsASoldierOfItsOwn)
  {
    Table table;
    table.SayHello();
    Guest guest(table.server);
    Assert::IsTrue(guest.seated);
    guest.Send(Neuron::Delivery::Reliable, Game::HelloMessage{});
    table.server.Step();
    table.Take();
    guest.Take();

    Assert::AreEqual(2, static_cast<int>(table.server.Sessions()));
    Assert::AreEqual(2, static_cast<int>(table.server.Players()));
    Assert::AreEqual(1, guest.welcomes);
    Assert::IsTrue(guest.welcome.soldier != 0 && guest.welcome.soldier != table.welcome.soldier);
    Assert::IsTrue(guest.welcome.soldier == table.server.Player(1));
    // Each is shown its own body exactly and the other's among the rest, at the same tick.
    Assert::IsTrue(guest.snapshot.ownId == guest.welcome.soldier && table.snapshot.ownId == table.welcome.soldier);
    Assert::IsTrue(guest.snapshot.serverTick == table.snapshot.serverTick);
    Assert::AreEqual(1, static_cast<int>(table.snapshot.others.size()));
    Assert::AreEqual(1, static_cast<int>(guest.snapshot.others.size()));
    Assert::IsTrue(table.snapshot.others[0].id == guest.welcome.soldier && guest.snapshot.others[0].id == table.welcome.soldier);
    // Neither gives way to the other, so the second does not arrive where the first stands.
    Assert::IsTrue(std::hypot(guest.snapshot.ownMotion.feet.x - table.snapshot.ownMotion.feet.x,
                              guest.snapshot.ownMotion.feet.z - table.snapshot.ownMotion.feet.z) > 1.0f);
  }

  TEST_METHOD(EachClientIsMovedByItsOwnInputAlone)
  {
    Table table;
    table.SayHello();
    Guest guest(table.server);
    guest.Send(Neuron::Delivery::Reliable, Game::HelloMessage{});
    table.server.Step();
    table.Take();
    guest.Take();
    const XMFLOAT3 stood = table.snapshot.ownMotion.feet;
    const XMFLOAT3 guestStood = guest.snapshot.ownMotion.feet;

    for (std::uint32_t tick = 1; tick <= 30; ++tick)
    {
      Game::InputMessage input;
      input.clientTick = tick;
      input.frames.push_back({.move = Game::Quantized({.forward = 1.0f})});
      guest.Send(Neuron::Delivery::Datagram, input);
      table.server.Step();
    }
    table.Take();
    guest.Take();
    Assert::IsTrue(guest.snapshot.ownMotion.feet.z > guestStood.z + 2.0f, L"the guest did not walk");
    Assert::IsTrue(guest.snapshot.lastClientTickApplied == 30U);
    Assert::AreEqual(stood.x, table.snapshot.ownMotion.feet.x, 0.0f);
    Assert::AreEqual(stood.z, table.snapshot.ownMotion.feet.z, 0.0f);
    Assert::IsTrue(table.snapshot.lastClientTickApplied == 0U);
  }

  TEST_METHOD(AClientThatLeavesTakesItsBodiesAlong)
  {
    Table table;
    table.SayHello();
    Guest guest(table.server);
    guest.Send(Neuron::Delivery::Reliable, Game::HelloMessage{});
    table.server.Step();
    const std::size_t garrison = table.TakeStrongestOrder();
    guest.Take();
    Assert::AreEqual(static_cast<int>(2 + garrison), static_cast<int>(table.server.Fight().Soldiers().size()));

    const std::uint32_t tickBefore = table.server.Fight().Tick();
    table.wire.second.reset();
    table.server.Step();
    guest.Take();
    Assert::AreEqual(1, static_cast<int>(table.server.Sessions()));
    // Who is left is the second player alone, and for them the fight goes on.
    Assert::IsTrue(table.server.Player() == guest.welcome.soldier);
    Assert::AreEqual(1, static_cast<int>(table.server.Fight().Soldiers().size()));
    Assert::IsTrue(table.server.Fight().Tick() == tickBefore + 1 && guest.snapshot.serverTick == tickBefore + 1);
  }

  TEST_METHOD(NothingMovesOnceEverybodyHasGone)
  {
    Game::GameServer server(Table::OrderLand());
    {
      Guest guest(server);
      guest.Send(Neuron::Delivery::Reliable, Game::HelloMessage{});
      server.Step();
      Assert::AreEqual(1, static_cast<int>(server.Players()));
    }
    const std::uint32_t tick = server.Fight().Tick();
    for (int step = 0; step < 5; ++step)
    {
      server.Step();
    }
    Assert::AreEqual(0, static_cast<int>(server.Sessions()));
    Assert::IsTrue(server.Fight().Soldiers().empty());
    Assert::IsTrue(server.Fight().Tick() == tick);
  }

  TEST_METHOD(AFullServerTurnsTheNextOneAway)
  {
    Table table;
    std::vector<Guest> guests;
    guests.reserve(Game::MAX_SESSIONS);
    for (std::size_t seat = 1; seat < Game::MAX_SESSIONS; ++seat)
    {
      Assert::IsTrue(guests.emplace_back(table.server).seated);
    }
    Guest late(table.server);
    Assert::IsFalse(late.seated);
    Assert::IsFalse(late.link->IsOpen());
    Assert::AreEqual(static_cast<int>(Game::MAX_SESSIONS), static_cast<int>(table.server.Sessions()));

    // A seat that is given up is there for the next.
    guests.pop_back();
    table.server.Step();
    Assert::IsTrue(Guest(table.server).seated);
  }

  TEST_METHOD(EveryPlayerHasABoardOfTheirOwn)
  {
    const std::filesystem::path path = std::filesystem::temp_directory_path() / "VectorDawnTests" / "GameServerTwoPlayers.save";
    Assert::IsTrue(Game::WriteSave(path, {.money = 1300}));
    {
      Table table(Table::OrderLand(), {}, path);
      table.SayHello();
      Guest guest(table.server);
      guest.Send(Neuron::Delivery::Reliable, Game::HelloMessage{});
      table.server.Step();
      table.Take();
      guest.Take();

      Assert::IsTrue(table.server.Orders(0) != nullptr && table.server.Orders(1) != nullptr);
      Assert::IsTrue(table.server.Orders(0) != table.server.Orders(1));
      Assert::AreEqual(1, table.boards);
      Assert::AreEqual(1, guest.boards);
      // The file is the first player's. Whoever comes later starts with nothing and leaves the file alone.
      Assert::IsTrue(table.board.board.money == 1300);
      Assert::IsTrue(guest.board.board.money == 0);
    }
    Assert::IsTrue(Game::ReadSave(path) == Game::Save{.money = 1300});
    std::error_code failed;
    std::filesystem::remove(path, failed);
  }

  TEST_METHOD(AClientIsNotToldOfABodyFarAwayUntilItComesNear)
  {
    // A kilometer of level land. A second player walks off until it is out of what the first is told of,
    // turns, and walks back in.
    Table table(Table::WideLand());
    table.SayHello();
    Guest guest(table.server);
    guest.Send(Neuron::Delivery::Reliable, Game::HelloMessage{});
    table.server.Step();
    std::uint32_t tick = 0;
    const auto walk = [&](float _yawRadians)
    {
      Game::InputMessage input;
      input.clientTick = ++tick;
      input.frames.push_back({.move = Game::Quantized({.forward = 1.0f, .yawRadians = _yawRadians, .buttons = Game::Button::SPRINT})});
      guest.Send(Neuron::Delivery::Datagram, input);
      table.server.Step();
      table.Take();
    };
    while (!table.server.ToldOf().empty() && tick < 60 * 60)
    {
      walk(0.0f);
    }
    Assert::IsTrue(table.server.ToldOf().empty(), L"the guest did not get away");
    for (int more = 0; more < 60; ++more)
    {
      walk(0.0f);
    }
    Assert::IsTrue(table.snapshot.others.empty(), L"told of a body beyond 320 m");

    bool told = false;
    for (int back = 0; back < 60 * 30 && !told; ++back)
    {
      walk(XM_PI);
      told = !table.snapshot.others.empty();
    }
    Assert::IsTrue(told, L"the guest walked in and was never told of");
    const float apartMeters = std::hypot(table.snapshot.others[0].feet.x - table.snapshot.ownMotion.feet.x,
                                         table.snapshot.others[0].feet.z - table.snapshot.ownMotion.feet.z);
    Assert::IsTrue(apartMeters <= Game::INTEREST_METERS && apartMeters > Game::INTEREST_METERS - 5.0f);
  }

  TEST_METHOD(WhenMoreStandNearThanADatagramCarriesTheNearestAreToldFirst)
  {
    Table table;
    table.SayHello();
    std::vector<Guest> guests;
    constexpr std::size_t GUESTS = 90;
    guests.reserve(GUESTS);
    for (std::size_t seat = 0; seat < GUESTS; ++seat)
    {
      guests.emplace_back(table.server).Send(Neuron::Delivery::Reliable, Game::HelloMessage{});
    }
    table.server.Step();
    table.Take();
    Assert::AreEqual(static_cast<int>(GUESTS), static_cast<int>(table.server.ToldOf().size()));
    const std::size_t told = table.snapshot.others.size();
    Assert::IsTrue(told >= 40 && told < GUESTS, L"a first snapshot holds what a datagram holds");

    // Nobody who was left out stands nearer than anybody who was told.
    const auto metersTo = [&table](const XMFLOAT3& _feet)
    { return std::hypot(_feet.x - table.snapshot.ownMotion.feet.x, _feet.z - table.snapshot.ownMotion.feet.z); };
    float farthestTold = 0.0f;
    for (const Game::SoldierView& other : table.snapshot.others)
    {
      farthestTold = std::max(farthestTold, metersTo(other.feet));
    }
    std::size_t leftOut = 0;
    for (const Game::Soldier& soldier : table.server.Fight().Soldiers())
    {
      const bool isTold = std::ranges::find(table.snapshot.others, soldier.id, &Game::SoldierView::id) != table.snapshot.others.end();
      if (soldier.id != table.welcome.soldier && !isTold)
      {
        ++leftOut;
        Assert::IsTrue(metersTo(soldier.motion.feet) >= farthestTold - 0.02f);
      }
    }
    Assert::AreEqual(static_cast<int>(GUESTS - told), static_cast<int>(leftOut));

    // Once the client says which snapshot it holds, the rest follow as additions to it.
    for (std::uint32_t tick = 1; tick <= 3; ++tick)
    {
      Game::InputMessage input;
      input.clientTick = tick;
      input.lastServerTickSeen = table.snapshot.serverTick;
      input.frames.push_back({.move = Game::Quantized({})});
      table.Send(Neuron::Delivery::Datagram, input);
      table.server.Step();
      table.Take();
    }
    Assert::AreEqual(static_cast<int>(GUESTS), static_cast<int>(table.snapshot.others.size()));
  }

  TEST_METHOD(ASnapshotIsWrittenAsWhatChangedSinceTheOneTheClientHolds)
  {
    // Ten other players who stand still. Until the client says which snapshot it holds, every snapshot
    // names them all in full; from then on a snapshot in which nobody moved is the client's own body
    // and four empty lists.
    Table table;
    table.SayHello();
    std::vector<Guest> guests;
    guests.reserve(10);
    for (int seat = 0; seat < 10; ++seat)
    {
      guests.emplace_back(table.server).Send(Neuron::Delivery::Reliable, Game::HelloMessage{});
    }
    std::size_t whole = 0;
    std::size_t builtOn = 0;
    for (std::uint32_t tick = 1; tick <= 40; ++tick)
    {
      Game::InputMessage input;
      input.clientTick = tick;
      input.lastServerTickSeen = tick > 20 ? table.snapshot.serverTick : 0;
      input.frames.push_back({.move = Game::Quantized({})});
      table.Send(Neuron::Delivery::Datagram, input);
      table.server.Step();
      Neuron::Message message;
      while (table.wire.second->Receive(message))
      {
        if (message.delivery == Neuron::Delivery::Datagram)
        {
          Assert::IsTrue(table.decoder.Decode(message.bytes, table.snapshot));
          (tick > 20 ? builtOn : whole) = message.bytes.size();
        }
      }
    }
    constexpr std::size_t EMPTY_BYTES = 1 + 4 + 1 + 4 + Game::OWN_BYTES + 4;
    Assert::AreEqual(10, static_cast<int>(table.snapshot.others.size()));
    Assert::AreEqual(static_cast<int>(EMPTY_BYTES + 10 * Game::WHOLE_RECORD_BYTES), static_cast<int>(whole));
    Assert::AreEqual(static_cast<int>(EMPTY_BYTES), static_cast<int>(builtOn));
  }

  TEST_METHOD(AClientIsNotToldOfAShotFiredFarAway)
  {
    // Two players a long walk apart: one fires, and only that one hears of it.
    Table table(Table::WideLand());
    table.SayHello();
    Guest guest(table.server);
    guest.Send(Neuron::Delivery::Reliable, Game::HelloMessage{});
    table.server.Step();
    std::uint32_t tick = 0;
    const auto apartMeters = [&table]
    {
      const Game::Soldier* first = table.server.Fight().Find(table.server.Player(0));
      const Game::Soldier* second = table.server.Fight().Find(table.server.Player(1));
      return std::hypot(first->motion.feet.x - second->motion.feet.x, first->motion.feet.z - second->motion.feet.z);
    };
    while (apartMeters() < Game::INTEREST_LEAVE_METERS + 10.0f && tick < 60 * 60)
    {
      Game::InputMessage input;
      input.clientTick = ++tick;
      input.frames.push_back({.move = Game::Quantized({.forward = 1.0f, .buttons = Game::Button::SPRINT})});
      guest.Send(Neuron::Delivery::Datagram, input);
      table.server.Step();
    }
    Assert::IsTrue(apartMeters() >= Game::INTEREST_LEAVE_METERS + 10.0f, L"the guest did not get away");
    table.Take();
    guest.Take();
    Assert::IsTrue(table.snapshot.others.empty() && guest.snapshot.others.empty());
    table.events.clear();

    Game::InputMessage shot;
    shot.clientTick = ++tick;
    shot.frames.push_back({.move = Game::Quantized({.buttons = Game::Button::FIRE})});
    guest.Send(Neuron::Delivery::Datagram, shot);
    table.server.Step();
    table.Take();
    guest.Take();
    Assert::IsTrue(table.events.empty(), L"told of a shot 330 m away");
    Assert::AreEqual(1, static_cast<int>(guest.events.size()));
    Assert::IsTrue(guest.events[0].kind == Game::CombatEventKind::Fired && guest.events[0].source == guest.welcome.soldier);
  }
};

} // namespace GameLogicTests
