#include "pch.h"

#include "GameClient.h"

#include "DelayedTransport.h"
#include "LoopbackTransport.h"
#include "SnapshotEncoder.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <initializer_list>
#include <vector>

using namespace DirectX;
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameAppTests
{

namespace
{

constexpr Game::SoldierId PLAYER = 7;
constexpr Game::SoldierId WALKER = 9;
constexpr float WALKER_METERS_PER_TICK = 0.2f;

Game::Arena LevelArena()
{
  return {Game::Heightfield::Flat({.cellsX = 100, .cellsZ = 100, .spacingMeters = 2.0f}, 0.0f), {}};
}

// The least a server does for one client: it plays one input a tick on the player's body with the shared
// step, and shows one other soldier that walks along +X at a steady pace. The real server is tested in
// its own suite; this one stands in for it so that the client's suite builds on the client alone.
struct StandInServer
{
  explicit StandInServer(Neuron::Transport& _client)
    : arena(LevelArena()),
      client(_client)
  {
    motion.feet = {100.0f, 0.0f, 100.0f};
    motion.grounded = true;
  }

  void Step()
  {
    Neuron::Message message;
    while (client.Receive(message))
    {
      Game::MessageKind kind = Game::MessageKind::Hello;
      Assert::IsTrue(Game::PeekKind(message.bytes, kind));
      if (kind == Game::MessageKind::Hello)
      {
        ++hellos;
        Send(Neuron::Delivery::Reliable, Game::WelcomeMessage{.soldier = PLAYER, .serverTick = tick});
      }
      else if (kind == Game::MessageKind::TakeOrder)
      {
        Assert::IsTrue(message.delivery == Neuron::Delivery::Reliable);
        Assert::IsTrue(Game::Decode(message.bytes, asked));
        ++asks;
      }
      else if (kind == Game::MessageKind::HandleCase)
      {
        Assert::IsTrue(message.delivery == Neuron::Delivery::Reliable);
        Assert::IsTrue(Game::Decode(message.bytes, handled));
        ++handles;
      }
      else
      {
        Game::InputMessage input;
        Assert::IsTrue(Game::Decode(message.bytes, input));
        seen = std::max(seen, input.lastServerTickSeen);
        for (std::size_t index = input.frames.size(); index-- > 0;)
        {
          const std::uint32_t clientTick = input.clientTick - static_cast<std::uint32_t>(index);
          if (clientTick > newestTaken)
          {
            newestTaken = clientTick;
            waiting.push_back(input.frames[index]);
          }
        }
      }
    }
    if (hellos == 0)
    {
      return;
    }
    ++tick;
    if (!waiting.empty())
    {
      lastFrame = waiting.front();
      waiting.pop_front();
      ++applied;
    }
    if (Game::IsAlive(vitals))
    {
      Game::StepMotion(motion, lastFrame.move, arena);
    }
    else
    {
      Game::StepFallen(motion, Game::GRAVITY_METERS_PER_SECOND_SQUARED, arena);
    }

    Game::SnapshotMessage snapshot;
    snapshot.serverTick = tick;
    snapshot.lastClientTickApplied = applied;
    snapshot.ownId = PLAYER;
    snapshot.ownMotion = motion;
    snapshot.ownVitals = vitals;
    snapshot.standing = 2;
    snapshot.playerDeaths = 1;
    Game::SoldierView walker;
    walker.id = WALKER;
    walker.feet = {WALKER_METERS_PER_TICK * static_cast<float>(tick), 0.0f, 50.0f};
    snapshot.others.push_back(walker);
    // As the real server writes it: what changed since the snapshot the client says it holds.
    std::vector<std::byte> bytes;
    encoder.Encode(snapshot, seen, bytes);
    client.Send(Neuron::Delivery::Datagram, bytes);
  }

  template <typename MessageType> void Send(Neuron::Delivery _delivery, const MessageType& _message)
  {
    std::vector<std::byte> bytes;
    Game::Encode(_message, bytes);
    client.Send(_delivery, bytes);
  }

  Game::Arena arena;
  Neuron::Transport& client;
  Game::MotionState motion;
  Game::Vitals vitals;
  std::deque<Game::InputFrame> waiting;
  Game::InputFrame lastFrame;
  std::uint32_t tick = 0;
  std::uint32_t newestTaken = 0;
  std::uint32_t applied = 0;
  std::uint32_t seen = 0; // the newest snapshot the client has said it holds
  Game::SnapshotEncoder encoder;
  Game::TakeOrderMessage asked;
  int asks = 0;
  Game::HandleCaseMessage handled;
  int handles = 0;
  int hellos = 0;
};

// A client and the stand-in server with the latency dial between them, stepped together at thirty a second.
struct Table
{
  explicit Table(const Neuron::LinkConditions& _link = {})
    : wire(Neuron::LoopbackTransport::MakePair()),
      dial(*wire.second, 12345),
      server(*wire.first),
      client(LevelArena())
  {
    dial.SetConditions(_link);
    client.Attach(dial);
  }

  void Step(const Game::MoveInput& _input)
  {
    // The server's tick falls in the middle of the client's, as two clocks that do not know each other would have it.
    nowMilliseconds += 16;
    dial.Advance(nowMilliseconds);
    server.Step();
    nowMilliseconds += 17;
    dial.Advance(nowMilliseconds);
    client.Step({.move = _input, .aimYawOffsetRadians = 0.01f});
  }

  Neuron::LoopbackTransport::Pair wire;
  Neuron::DelayedTransport dial;
  StandInServer server;
  Game::GameClient client;
  std::uint64_t nowMilliseconds = 0;
};

// What the player does on a tick: a run that turns, with a jump and a dash along the way.
Game::MoveInput InputOf(int _tick)
{
  Game::MoveInput input{.forward = 1.0f, .right = 0.37f, .yawRadians = 0.013f * static_cast<float>(_tick)};
  if (_tick % 40 == 7)
  {
    input.buttons |= Game::Button::JUMP;
  }
  if (_tick % 50 == 20)
  {
    input.buttons |= Game::Button::DASH;
  }
  return input;
}

constexpr Neuron::LinkConditions HUNDRED_MILLISECONDS_ROUND_TRIP{.delayMilliseconds = 50};

} // namespace

TEST_CLASS(GameClientTests)
{
public:
  TEST_METHOD(ItSaysWhichWorldItHoldsAndKeepsWhyItWasRefused)
  {
    Game::Arena land = LevelArena();
    land.SetHash(0xA1B2C3D4E5F60718ULL);
    Game::GameClient client(std::move(land));
    Neuron::LoopbackTransport::Pair wire = Neuron::LoopbackTransport::MakePair();
    client.Attach(*wire.first);
    client.Step({});

    Neuron::Message message;
    Assert::IsTrue(wire.second->Receive(message));
    Game::HelloMessage hello;
    Assert::IsTrue(Game::Decode(message.bytes, hello));
    Assert::IsTrue(hello.world == 0xA1B2C3D4E5F60718ULL);
    Assert::IsFalse(client.Refusal().has_value());

    std::vector<std::byte> bytes;
    Game::Encode(Game::RefusedMessage{.reason = Game::RefusalReason::OtherWorld}, bytes);
    wire.second->Send(Neuron::Delivery::Reliable, bytes);
    client.Step({});
    Assert::IsTrue(client.Refusal() == Game::RefusalReason::OtherWorld);
    Assert::IsFalse(client.IsPlaying());
    // It does not say hello again, and sends nothing while it does not play.
    client.Step({});
    Assert::IsFalse(wire.second->Receive(message));
  }

  TEST_METHOD(ItSaysHelloOnceAndPlaysWhenShownTheFight)
  {
    Table table(HUNDRED_MILLISECONDS_ROUND_TRIP);
    Assert::IsFalse(table.client.IsPlaying());
    int stepsUntilPlaying = 0;
    while (!table.client.IsPlaying() && stepsUntilPlaying < 30)
    {
      table.Step({});
      ++stepsUntilPlaying;
    }
    Assert::IsTrue(table.client.IsPlaying());
    Assert::IsTrue(table.client.Own() == PLAYER);
    const Game::GameClient::Standing& standing = table.client.FightStanding();
    Assert::IsTrue(standing.soldiers == 2U && standing.playerDeaths == 1U);
    Assert::AreEqual(1, table.server.hellos);
    Assert::IsTrue(stepsUntilPlaying >= 4); // there and back took the 100 milliseconds
    Assert::AreEqual(100.0f, table.client.OwnMotion().feet.x, 0.0f);
  }

  TEST_METHOD(ThePlayerMovesAtOnceAndIsNeverPutRight)
  {
    // With a steady 100 milliseconds between them, the client's own soldier answers the same tick, and
    // every snapshot that comes back agrees with what was predicted.
    Table table(HUNDRED_MILLISECONDS_ROUND_TRIP);
    while (!table.client.IsPlaying())
    {
      table.Step({});
    }
    Game::MotionState alone = table.client.OwnMotion();
    const Game::Arena arena = LevelArena();
    for (int tick = 1; tick <= 300; ++tick)
    {
      Game::StepMotion(alone, Game::Quantized(InputOf(tick)), arena);
      table.Step(InputOf(tick));
      Assert::AreEqual(alone.feet.x, table.client.OwnMotion().feet.x, 0.0f);
      Assert::AreEqual(alone.feet.y, table.client.OwnMotion().feet.y, 0.0f);
      Assert::AreEqual(alone.feet.z, table.client.OwnMotion().feet.z, 0.0f);
    }
    Assert::IsTrue(table.client.Corrections() == 0U);
    // The server is behind by the trip, and its picture of the soldier with it.
    Assert::IsTrue(XMVectorGetX(XMVector3Length(XMVectorSubtract(XMLoadFloat3(&table.server.motion.feet), XMLoadFloat3(&alone.feet)))) >
                   0.3f);
  }

  TEST_METHOD(TheLeadIsTheTripThereAndBack)
  {
    // What is drawn against the player's own soldier has to know how far ahead of the server it is played.
    Table near;
    Table far(HUNDRED_MILLISECONDS_ROUND_TRIP);
    for (int tick = 1; tick <= 120; ++tick)
    {
      near.Step(InputOf(tick));
      far.Step(InputOf(tick));
    }
    // With nothing between them only the input of this tick is still on its way.
    Assert::IsTrue(near.client.LeadTicks() == 1U);
    // Fifty milliseconds each way is two ticks each way, as each side only looks once a tick: four more.
    Assert::IsTrue(far.client.LeadTicks() == near.client.LeadTicks() + 4U);
  }

  TEST_METHOD(WhatTheServerSawDifferentlyIsPutRight)
  {
    Table table(HUNDRED_MILLISECONDS_ROUND_TRIP);
    while (!table.client.IsPlaying())
    {
      table.Step({});
    }
    for (int tick = 1; tick <= 60; ++tick)
    {
      table.Step(InputOf(tick));
    }
    // Something the client could not have predicted throws the soldier five meters aside.
    table.server.motion.feet.x += 5.0f;
    for (int tick = 61; tick <= 120; ++tick)
    {
      table.Step(InputOf(tick));
    }
    Assert::IsTrue(table.client.Corrections() >= 1U && table.client.Corrections() <= 2U);
    // Stand still until the server has played everything; then the two agree to the last bit.
    for (int tick = 0; tick < 30; ++tick)
    {
      table.Step({.yawRadians = InputOf(120).yawRadians});
    }
    Assert::AreEqual(table.server.motion.feet.x, table.client.OwnMotion().feet.x, 0.0f);
    Assert::AreEqual(table.server.motion.feet.z, table.client.OwnMotion().feet.z, 0.0f);
  }

  TEST_METHOD(TheOthersAreDrawnALittleInThePastAndSmoothly)
  {
    Table table(HUNDRED_MILLISECONDS_ROUND_TRIP);
    std::vector<Game::SoldierView> others;
    float lastX = 0.0f;
    for (int tick = 1; tick <= 200; ++tick)
    {
      table.Step({});
      // The first ticks have no snapshot old enough to draw from, and the walker stands at the oldest there is.
      if (tick < 20)
      {
        continue;
      }
      // Between two steps the renderer asks several times.
      for (const float part : {0.0f, 0.25f, 0.5f, 0.75f})
      {
        table.client.Others(part, others);
        Assert::AreEqual(1, static_cast<int>(others.size()));
        Assert::IsTrue(others[0].id == WALKER);
        // The walker is where it was at the moment the client says it is drawing.
        const float viewTicks = static_cast<float>(table.client.ViewTicks()) + part;
        // To half a step of the wire: a place travels as a whole number of 64ths of a meter (ADR-059).
        Assert::AreEqual(WALKER_METERS_PER_TICK * viewTicks, others[0].feet.x, 0.5f / Game::PLACE_STEPS_PER_METER + 1.0e-3f);
        Assert::IsTrue(others[0].feet.x >= lastX);
        lastX = others[0].feet.x;
      }
    }
    // Behind the server by the trip of a snapshot and the wait for the one after it.
    const double behindTicks = static_cast<double>(table.server.tick) - table.client.ViewTicks();
    Assert::IsTrue(behindTicks > 3.0 && behindTicks < 5.0);
  }

  TEST_METHOD(EachInputSaysWhatMomentWasOnScreen)
  {
    Table table(HUNDRED_MILLISECONDS_ROUND_TRIP);
    for (int tick = 1; tick <= 100; ++tick)
    {
      table.Step({});
    }
    // The newest frame the server holds was played a trip ago; the client's clock has moved on by about three ticks since.
    const double said = static_cast<double>(table.server.lastFrame.viewTick) + static_cast<double>(table.server.lastFrame.viewFraction);
    Assert::IsTrue(said > 80.0);
    Assert::AreEqual(0.01f, table.server.lastFrame.aimYawOffsetRadians, 1.0e-4f); // the aim travels with it
    const double sinceTicks = table.client.ViewTicks() - said;
    Assert::IsTrue(sinceTicks > 0.5 && sinceTicks < 4.0);
  }

  TEST_METHOD(ABadNetworkIsRiddenOut)
  {
    // Jitter of a whole tick and one datagram in five lost, each way.
    Table table({.delayMilliseconds = 50, .jitterMilliseconds = 33, .datagramLossPercent = 20});
    std::vector<Game::SoldierView> others;
    float lastX = 0.0f;
    float largestStepMeters = 0.0f;
    for (int tick = 1; tick <= 600; ++tick)
    {
      table.Step(InputOf(tick));
      if (!table.client.IsPlaying())
      {
        continue;
      }
      table.client.Others(0.0f, others);
      Assert::AreEqual(1, static_cast<int>(others.size()));
      if (lastX > 0.0f)
      {
        largestStepMeters = std::max(largestStepMeters, std::abs(others[0].feet.x - lastX));
      }
      Assert::IsTrue(others[0].feet.x >= lastX); // the walker never steps back
      lastX = others[0].feet.x;
    }
    // It walks 0.2 meters a tick. A stall shows as a pause and a catch-up, never as a leap.
    Assert::IsTrue(largestStepMeters < 3.0f * WALKER_METERS_PER_TICK);
    // The player's own soldier ends where the server has it, once the server has played what was sent.
    for (int tick = 0; tick < 40; ++tick)
    {
      table.Step({.yawRadians = InputOf(600).yawRadians});
    }
    Assert::AreEqual(table.server.motion.feet.x, table.client.OwnMotion().feet.x, 1.0e-3f);
    Assert::AreEqual(table.server.motion.feet.z, table.client.OwnMotion().feet.z, 1.0e-3f);
  }

  TEST_METHOD(TheDeadAreNotPredictedToWalk)
  {
    Table table(HUNDRED_MILLISECONDS_ROUND_TRIP);
    while (!table.client.IsPlaying())
    {
      table.Step({});
    }
    table.server.vitals.platingPoints = 0.0f;
    for (int tick = 0; tick < 10; ++tick)
    {
      table.Step({});
    }
    Assert::IsFalse(Game::IsAlive(table.client.OwnVitals()));
    const XMFLOAT3 fellAt = table.client.OwnMotion().feet;
    for (int tick = 0; tick < 30; ++tick)
    {
      table.Step({.forward = 1.0f});
    }
    Assert::AreEqual(fellAt.z, table.client.OwnMotion().feet.z, 0.0f);
  }

  TEST_METHOD(APlayerKilledInAJumpIsPredictedToComeDown)
  {
    Table table(HUNDRED_MILLISECONDS_ROUND_TRIP);
    while (!table.client.IsPlaying())
    {
      table.Step({});
    }
    for (int tick = 0; tick < 12; ++tick)
    {
      table.Step({.forward = 1.0f, .buttons = Game::Button::JUMP});
    }
    Assert::IsTrue(table.server.motion.feet.y > 0.3f);
    table.server.vitals.platingPoints = 0.0f;
    for (int tick = 0; tick < 60; ++tick)
    {
      table.Step({.forward = 1.0f});
    }
    Assert::IsFalse(Game::IsAlive(table.client.OwnVitals()));
    Assert::AreEqual(0.0f, table.client.OwnMotion().feet.y);
    Assert::AreEqual(table.server.motion.feet.z, table.client.OwnMotion().feet.z, 1.0e-4f);
  }

  TEST_METHOD(EventsAreHandedOverForOneStep)
  {
    Table table;
    while (!table.client.IsPlaying())
    {
      table.Step({});
    }
    Game::EventsMessage events;
    events.serverTick = table.server.tick;
    Game::CombatEvent event;
    event.kind = Game::CombatEventKind::Hit;
    event.source = WALKER;
    event.target = PLAYER;
    events.events.push_back(event);
    event.kind = Game::CombatEventKind::ShieldBroke;
    events.events.push_back(event);
    table.server.Send(Neuron::Delivery::Reliable, events);
    table.Step({});
    Assert::AreEqual(2, static_cast<int>(table.client.Events().size()));
    Assert::IsTrue(table.client.Events()[1].kind == Game::CombatEventKind::ShieldBroke);
    table.Step({});
    Assert::IsTrue(table.client.Events().empty());
  }

  TEST_METHOD(ThePlayersShotIsThereAtTheClickAndNotAgain)
  {
    Table table;
    while (!table.client.IsPlaying())
    {
      table.Step({});
    }
    const Game::MoveInput firing{.buttons = Game::Button::FIRE};
    int shots = 0;
    for (int tick = 0; tick < 11; ++tick)
    {
      table.Step(firing);
      const bool fires = tick % Game::PULSE_RIFLE.ticksBetweenShots == 0;
      Assert::AreEqual(fires, table.client.FiredAhead());
      Assert::AreEqual(fires, !table.client.Events().empty());
      if (fires)
      {
        const Game::CombatEvent& fired = table.client.Events().front();
        Assert::IsTrue(fired.kind == Game::CombatEventKind::Fired && fired.source == PLAYER && fired.target == PLAYER);
        Assert::AreEqual(table.client.OwnMotion().feet.x, fired.position.x);
        Assert::AreEqual(1.0f, fired.direction.z, 1.0e-4f);
        ++shots;
      }
    }
    Assert::AreEqual(3, shots);

    // The server's word of the three says nothing new. A fourth was not foreseen, and is handed over.
    Game::EventsMessage events;
    events.serverTick = table.server.tick;
    events.events.assign(4, {.kind = Game::CombatEventKind::Fired, .source = PLAYER, .target = PLAYER});
    events.events.push_back({.kind = Game::CombatEventKind::Fired, .source = WALKER, .target = WALKER});
    table.server.Send(Neuron::Delivery::Reliable, events);
    table.Step({});
    Assert::IsTrue(table.client.Events().size() == 2);
    Assert::IsTrue(table.client.Events()[0].source == PLAYER && table.client.Events()[1].source == WALKER);
    Assert::IsFalse(table.client.FiredAhead());
  }

  TEST_METHOD(AShotTheServerNeverFiredIsForgotten)
  {
    Table table;
    while (!table.client.IsPlaying())
    {
      table.Step({});
    }
    table.Step({.buttons = Game::Button::FIRE});
    Assert::IsTrue(table.client.FiredAhead());
    for (std::uint32_t tick = 0; tick < Game::SHOT_CONFIRM_TICKS + 20; ++tick)
    {
      table.Step({});
    }
    Game::EventsMessage events;
    events.serverTick = table.server.tick;
    events.events.push_back({.kind = Game::CombatEventKind::Fired, .source = PLAYER, .target = PLAYER});
    table.server.Send(Neuron::Delivery::Reliable, events);
    table.Step({});
    Assert::IsTrue(table.client.Events().size() == 1);
  }

  TEST_METHOD(TheDeadDoNotFireAhead)
  {
    Table table;
    table.server.vitals.platingPoints = 0.0f;
    while (!table.client.IsPlaying())
    {
      table.Step({});
    }
    table.Step({.buttons = Game::Button::FIRE});
    Assert::IsTrue(table.client.Events().empty());
  }

  TEST_METHOD(BetweenStepsTheOwnSoldierIsDrawnOnItsWay)
  {
    Table table;
    while (!table.client.IsPlaying())
    {
      table.Step({});
    }
    for (int tick = 0; tick < 20; ++tick)
    {
      table.Step({.forward = 1.0f});
    }
    const float before = XMVectorGetZ(table.client.OwnFeet(0.0f));
    const float halfway = XMVectorGetZ(table.client.OwnFeet(0.5f));
    const float after = XMVectorGetZ(table.client.OwnFeet(1.0f));
    Assert::AreEqual(table.client.OwnMotion().feet.z, after, 0.0f);
    Assert::IsTrue(before < halfway && halfway < after);
    Assert::AreEqual((before + after) * 0.5f, halfway, 1.0e-4f);
  }

  TEST_METHOD(TheBoardIsWhatTheServerLastSaid)
  {
    Table table;
    while (!table.client.IsPlaying())
    {
      table.Step({});
    }
    // Ground without orders: the board stays empty, and asking for an order sends nothing.
    Assert::IsTrue(table.client.Board() == Game::OrderBoard{});
    table.client.TakeOrder(0);
    table.Step({});
    Assert::IsTrue(table.server.asks == 0);

    Game::BoardMessage board;
    board.board.offers = {Game::OrderOffer{.site = 1, .strength = 2, .reward = 200},
                          Game::OrderOffer{.site = 3, .strength = 4, .reward = 400},
                          Game::OrderOffer{.site = 5, .strength = 1, .reward = 100}};
    board.board.offerCount = 3;
    table.server.Send(Neuron::Delivery::Reliable, board);
    table.Step({});
    Assert::IsTrue(table.client.Board() == board.board);

    // Asking for an offer names it and says what it was seen as, so that the server can tell a board that has changed.
    table.client.TakeOrder(1);
    table.Step({});
    table.Step({});
    Assert::IsTrue(table.server.asks == 1);
    Assert::IsTrue(table.server.asked.offer == 1 && table.server.asked.seen == board.board.offers[1]);
    // An offer the board does not have is not asked for.
    table.client.TakeOrder(3);
    table.Step({});
    table.Step({});
    Assert::IsTrue(table.server.asks == 1);

    board.board.stage = Game::OrderStage::Out;
    board.board.active = board.board.offers[1];
    table.server.Send(Neuron::Delivery::Reliable, board);
    table.Step({});
    Assert::IsTrue(table.client.Board().stage == Game::OrderStage::Out);

    // A case is asked for only while a Recover order is out, and whether to lift it or put it down goes along.
    table.client.HandleCase(true);
    table.Step({});
    table.Step({});
    Assert::IsTrue(table.server.handles == 0);
    board.board.active.kind = Game::OrderKind::Recover;
    board.board.caseState = Game::CaseState::AtSite;
    table.server.Send(Neuron::Delivery::Reliable, board);
    table.Step({});
    table.client.HandleCase(true);
    table.Step({});
    table.Step({});
    Assert::IsTrue(table.server.handles == 1 && table.server.handled.lifts);
    table.client.HandleCase(false);
    table.Step({});
    table.Step({});
    Assert::IsTrue(table.server.handles == 2 && !table.server.handled.lifts);
  }

  TEST_METHOD(WhoeverCarriesACaseIsPredictedToRunAndNotToSprint)
  {
    Table table;
    while (!table.client.IsPlaying())
    {
      table.Step({});
    }
    const Game::MoveInput sprint{.forward = 1.0f, .buttons = Game::Button::SPRINT};
    for (int tick = 0; tick < 40; ++tick)
    {
      table.Step(sprint);
    }
    Assert::AreEqual(Game::LIGHT_SPRINT_METERS_PER_SECOND, table.client.OwnMotion().velocity.z, 1.0e-3f);
    // The server says that the body carries, in the snapshot of its own motion, and the client steps by that.
    table.server.motion.carries = true;
    for (int tick = 0; tick < 40; ++tick)
    {
      table.Step(sprint);
    }
    Assert::AreEqual(Game::LIGHT_RUN_METERS_PER_SECOND, table.client.OwnMotion().velocity.z, 1.0e-3f);
    Assert::IsTrue(table.client.OwnMotion().carries);
  }
};

} // namespace GameAppTests
