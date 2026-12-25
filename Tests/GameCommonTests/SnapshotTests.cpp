#include "pch.h"

#include "SnapshotDecoder.h"
#include "SnapshotEncoder.h"

#include "Transport.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <limits>
#include <map>
#include <span>
#include <string>
#include <vector>

using namespace DirectX;
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameCommonTests
{

namespace
{

// xorshift32, as `DelayedTransport` has it: a test draws the same numbers on every run and every compiler.
struct Chance
{
  std::uint32_t state;

  std::uint32_t operator()() noexcept
  {
    state ^= state << 13U;
    state ^= state >> 17U;
    state ^= state << 5U;
    return state;
  }
};

constexpr float PLACE_SLACK_METERS = 0.5f / Game::PLACE_STEPS_PER_METER + 1.0e-4f;

// A snapshot of a tick: the client's own body at a place, and nobody else yet.
Game::SnapshotMessage SnapshotAt(std::uint32_t _serverTick, float _xMeters = 1000.0f, float _zMeters = 1000.0f)
{
  Game::SnapshotMessage snapshot;
  snapshot.serverTick = _serverTick;
  snapshot.lastClientTickApplied = _serverTick + 5;
  snapshot.ownId = 7;
  snapshot.ownMotion.feet = {_xMeters, 2.25f, _zMeters};
  snapshot.ownMotion.velocity = {0.1f, 0.2f, 0.3f};
  snapshot.ownMotion.dashDirection = {0.0f, 0.0f, 1.0f};
  snapshot.ownMotion.energyPoints = 77.7f;
  snapshot.ownMotion.dashTicksLeft = 3;
  snapshot.ownMotion.buttonsLastTick = Game::Button::DASH;
  snapshot.ownMotion.grounded = true;
  snapshot.ownMotion.modules = Game::ModuleBit(Game::ModuleKind::JumpJet);
  snapshot.ownMotion.carries = true;
  snapshot.ownVitals = {.shieldPoints = 12.5f, .platingPoints = 99.0f, .ticksSinceHit = 17};
  snapshot.ownVitals.overchargeTicksLeft = 1199;
  snapshot.standing = 8;
  snapshot.playerDeaths = 513;
  return snapshot;
}

// A body this far east of where `SnapshotAt` puts the client.
Game::SoldierView BodyAt(Game::SoldierId _id, float _metersEast, float _metersNorth = 0.0f)
{
  return {.id = _id,
          .feet = {1000.0f + _metersEast, 3.0f, 1000.0f + _metersNorth},
          .yawRadians = 1.0f,
          .pitchRadians = -0.5f,
          .shieldPoints = 40.0f,
          .platingPoints = 110.0f};
}

const Game::SoldierView* Find(const Game::SnapshotMessage& _snapshot, Game::SoldierId _id)
{
  const auto found = std::ranges::find(_snapshot.others, _id, &Game::SoldierView::id);
  return found != _snapshot.others.end() ? &*found : nullptr;
}

// What a client would draw from a view and what it would draw from another are the same body.
bool SameView(const Game::SoldierView& _a, const Game::SoldierView& _b)
{
  return _a.id == _b.id && _a.feet.x == _b.feet.x && _a.feet.y == _b.feet.y && _a.feet.z == _b.feet.z && _a.yawRadians == _b.yawRadians &&
         _a.pitchRadians == _b.pitchRadians && _a.shieldPoints == _b.shieldPoints && _a.platingPoints == _b.platingPoints &&
         _a.weapon == _b.weapon && _a.dashing == _b.dashing && _a.kind == _b.kind && _a.windUp == _b.windUp;
}

// A server's end and a client's end, with the wire between them in the test's hands.
struct Link
{
  // Write a snapshot as the server would, built on the newest one the client has said it holds.
  std::vector<std::byte> Write(const Game::SnapshotMessage& _snapshot)
  {
    std::vector<std::byte> bytes;
    encoder.Encode(_snapshot, acked, bytes);
    Assert::IsTrue(bytes.size() <= Neuron::MAX_DATAGRAM_BYTES, L"a snapshot does not fit a datagram");
    return bytes;
  }

  // Read it as the client would, and say so to the server at once.
  bool Read(std::span<const std::byte> _bytes)
  {
    if (!decoder.Decode(_bytes, received))
    {
      return false;
    }
    acked = std::max(acked, received.serverTick);
    return true;
  }

  // Both, as on a network that loses nothing and takes no time.
  std::size_t Pass(const Game::SnapshotMessage& _snapshot)
  {
    const std::vector<std::byte> bytes = Write(_snapshot);
    Assert::IsTrue(Read(bytes), L"a snapshot the server wrote was refused");
    return bytes.size();
  }

  Game::SnapshotEncoder encoder;
  Game::SnapshotDecoder decoder;
  Game::SnapshotMessage received;
  std::uint32_t acked = 0;
};

} // namespace

TEST_CLASS(SnapshotTests)
{
public:
  TEST_METHOD(AFirstSnapshotIsReadAsItWasWrittenToTheStepsOfTheWire)
  {
    Game::SnapshotMessage sent = SnapshotAt(123456);
    for (std::size_t index = 0; index < 40; ++index)
    {
      sent.others.push_back({.id = static_cast<Game::SoldierId>(140 - index),
                             .feet = {1000.0f + static_cast<float>(index) + 0.3f, 2.0f, 997.0f},
                             .yawRadians = 1.0f,
                             .pitchRadians = -0.5f,
                             .shieldPoints = 0.2f,
                             .platingPoints = 110.0f,
                             .weapon = index % 3 == 0 ? Game::WeaponKind::Strike : Game::WeaponKind::Autorifle,
                             .dashing = index % 2 == 0,
                             .kind = index % 3 == 0 ? Game::BodyKind::Runner : Game::BodyKind::Soldier,
                             .windUp = static_cast<float>(index % 5) * 0.25f});
    }
    Link link;
    (void)link.Pass(sent);
    const Game::SnapshotMessage& received = link.received;

    Assert::IsTrue(received.serverTick == sent.serverTick && received.lastClientTickApplied == sent.lastClientTickApplied);
    Assert::AreEqual(7, static_cast<int>(received.ownId));
    // The client's own body is exact.
    Assert::AreEqual(sent.ownMotion.feet.x, received.ownMotion.feet.x, 0.0f);
    Assert::AreEqual(sent.ownMotion.feet.y, received.ownMotion.feet.y, 0.0f);
    Assert::AreEqual(sent.ownMotion.feet.z, received.ownMotion.feet.z, 0.0f);
    Assert::AreEqual(sent.ownMotion.velocity.y, received.ownMotion.velocity.y, 0.0f);
    Assert::AreEqual(sent.ownMotion.dashDirection.z, received.ownMotion.dashDirection.z, 0.0f);
    Assert::AreEqual(sent.ownMotion.energyPoints, received.ownMotion.energyPoints, 0.0f);
    Assert::AreEqual(3, static_cast<int>(received.ownMotion.dashTicksLeft));
    Assert::IsTrue(received.ownMotion.grounded && received.ownMotion.buttonsLastTick == Game::Button::DASH);
    Assert::IsTrue(received.ownMotion.modules == Game::ModuleBit(Game::ModuleKind::JumpJet));
    Assert::IsTrue(received.ownMotion.carries);
    Assert::AreEqual(12.5f, received.ownVitals.shieldPoints, 0.0f);
    Assert::AreEqual(99.0f, received.ownVitals.platingPoints, 0.0f);
    Assert::IsTrue(received.ownVitals.ticksSinceHit == 17U && received.ownVitals.overchargeTicksLeft == 1199);
    Assert::IsTrue(received.standing == 8 && received.playerDeaths == 513);

    // Everybody else comes in the order of their numbers, rounded to the steps of the wire.
    Assert::AreEqual(40, static_cast<int>(received.others.size()));
    Assert::IsTrue(std::ranges::is_sorted(received.others, {}, &Game::SoldierView::id));
    const Game::SoldierView& view = *Find(received, 137); // the fourth that was sent
    Assert::AreEqual(1003.3f, view.feet.x, PLACE_SLACK_METERS);
    Assert::AreEqual(2.0f, view.feet.y, 0.0f);
    Assert::AreEqual(997.0f, view.feet.z, 0.0f);
    Assert::AreEqual(1.0f, view.yawRadians, XM_2PI / static_cast<float>(Game::YAW_STEPS));
    Assert::AreEqual(-0.5f, view.pitchRadians, XM_PIDIV2 / 127.0f);
    Assert::AreEqual(1.0f, view.shieldPoints, 0.0f); // 0.2 rounds up: not broken yet
    Assert::AreEqual(110.0f, view.platingPoints, 0.0f);
    Assert::IsTrue(view.weapon == Game::WeaponKind::Strike && !view.dashing && view.kind == Game::BodyKind::Runner);
    Assert::AreEqual(0.75f, view.windUp, 0.0f);
    Assert::IsTrue(view.sampleTick == 123456U);
    const Game::SoldierView& next = *Find(received, 136);
    Assert::IsTrue(next.dashing && next.kind == Game::BodyKind::Soldier && next.weapon == Game::WeaponKind::Autorifle);
  }

  TEST_METHOD(WhatHasNotChangedTakesNoBytesAndWhatHasTakesFew)
  {
    Link link;
    Game::SnapshotMessage world = SnapshotAt(100);
    for (Game::SoldierId id = 1; id <= 40; ++id)
    {
      world.others.push_back(BodyAt(static_cast<Game::SoldierId>(id + 10), static_cast<float>(id)));
    }
    const std::size_t first = link.Pass(world);
    const Game::SnapshotMessage before = link.received;

    // Nobody moved: the next snapshot is its own body and four empty lists.
    world.serverTick = 101;
    const std::size_t still = link.Pass(world);
    Assert::IsTrue(first > 40 * Game::WHOLE_RECORD_BYTES);
    Assert::AreEqual(static_cast<int>(1 + 4 + 1 + 4 + Game::OWN_BYTES + 4), static_cast<int>(still));
    Assert::AreEqual(40, static_cast<int>(link.received.others.size()));
    for (std::size_t index = 0; index < 40; ++index)
    {
      Assert::IsTrue(SameView(before.others[index], link.received.others[index]));
      Assert::IsTrue(link.received.others[index].sampleTick == 101U, L"a body that did not change is as of this tick");
    }

    // One takes a step and turns a little: a place in the list, which parts, two bytes of place and one of turn.
    world.serverTick = 102;
    world.others[4].feet.x += 0.25f;
    world.others[4].feet.z -= 0.125f;
    world.others[4].yawRadians += 0.05f;
    const std::size_t stepped = link.Pass(world);
    Assert::AreEqual(static_cast<int>(still + 1 + 1 + 2 + 1), static_cast<int>(stepped));
    const Game::SoldierView& mover = *Find(link.received, world.others[4].id);
    Assert::AreEqual(world.others[4].feet.x, mover.feet.x, 0.0f);
    Assert::AreEqual(world.others[4].feet.z, mover.feet.z, 0.0f);
    Assert::AreEqual(1.05f, mover.yawRadians, XM_2PI / static_cast<float>(Game::YAW_STEPS));

    // One is hurt, one starts a blow, one draws another weapon and dashes: each a part of its own.
    world.serverTick = 103;
    world.others[0].shieldPoints = 0.0f;
    world.others[0].platingPoints = 54.5f;
    world.others[1].windUp = 0.5f;
    world.others[2].weapon = Game::WeaponKind::Autorifle;
    world.others[2].dashing = true;
    world.others[3].pitchRadians = 0.7f;
    world.others[5].feet.y = 9.0f;
    (void)link.Pass(world);
    Assert::AreEqual(55.0f, Find(link.received, world.others[0].id)->platingPoints, 0.0f);
    Assert::AreEqual(0.0f, Find(link.received, world.others[0].id)->shieldPoints, 0.0f);
    Assert::AreEqual(0.5f, Find(link.received, world.others[1].id)->windUp, 0.0f);
    Assert::IsTrue(Find(link.received, world.others[2].id)->weapon == Game::WeaponKind::Autorifle);
    Assert::IsTrue(Find(link.received, world.others[2].id)->dashing);
    Assert::AreEqual(0.7f, Find(link.received, world.others[3].id)->pitchRadians, XM_PIDIV2 / 127.0f);
    Assert::AreEqual(9.0f, Find(link.received, world.others[5].id)->feet.y, 0.0f);
    Assert::AreEqual(world.others[4].feet.x, Find(link.received, world.others[4].id)->feet.x, 0.0f);
  }

  TEST_METHOD(ABodyThatIsNoLongerToldOfIsGoneAndANewOneArrives)
  {
    Link link;
    Game::SnapshotMessage world = SnapshotAt(10);
    world.others = {BodyAt(20, 5.0f), BodyAt(21, 6.0f), BodyAt(22, 7.0f)};
    (void)link.Pass(world);

    world.serverTick = 11;
    world.others = {BodyAt(20, 5.0f), BodyAt(22, 7.0f), BodyAt(5, 8.0f)};
    (void)link.Pass(world);
    Assert::AreEqual(3, static_cast<int>(link.received.others.size()));
    Assert::IsTrue(Find(link.received, 21) == nullptr);
    Assert::IsTrue(Find(link.received, 5) != nullptr && Find(link.received, 20) != nullptr && Find(link.received, 22) != nullptr);
    Assert::AreEqual(1008.0f, Find(link.received, 5)->feet.x, 0.0f);

    world.serverTick = 12;
    world.others.clear();
    (void)link.Pass(world);
    Assert::IsTrue(link.received.others.empty());
  }

  TEST_METHOD(ALostSnapshotIsNotBuiltOn)
  {
    Link link;
    Game::SnapshotMessage world = SnapshotAt(50);
    world.others = {BodyAt(20, 5.0f), BodyAt(21, 6.0f)};
    (void)link.Pass(world);

    // The next one is lost on the way. The client still says it holds the first, so the third is built on the first.
    world.serverTick = 51;
    world.others[0].feet.x += 1.0f;
    world.others.push_back(BodyAt(30, 9.0f));
    (void)link.Write(world);

    world.serverTick = 52;
    world.others[0].feet.x += 1.0f;
    (void)link.Pass(world);
    Assert::AreEqual(3, static_cast<int>(link.received.others.size()));
    Assert::AreEqual(1007.0f, Find(link.received, 20)->feet.x, 0.0f);
    Assert::AreEqual(1009.0f, Find(link.received, 30)->feet.x, 0.0f);
  }

  TEST_METHOD(ASnapshotBuiltOnOneTheClientDoesNotHoldIsRefusedAndTheNextWholeOneIsRead)
  {
    Link link;
    Game::SnapshotMessage world = SnapshotAt(50);
    world.others = {BodyAt(20, 5.0f)};
    (void)link.Pass(world);

    // Another client's decoder never saw tick 50.
    world.serverTick = 51;
    world.others[0].feet.x += 1.0f;
    const std::vector<std::byte> builtOnFifty = link.Write(world);
    Game::SnapshotDecoder stranger;
    Game::SnapshotMessage received;
    Assert::IsFalse(stranger.Decode(builtOnFifty, received));

    // A server that is told of no snapshot writes a whole one, which anybody reads.
    Game::SnapshotEncoder fresh;
    std::vector<std::byte> whole;
    world.serverTick = 52;
    fresh.Encode(world, 0, whole);
    Assert::IsTrue(stranger.Decode(whole, received));
    Assert::AreEqual(1006.0f, received.others[0].feet.x, 0.0f);
  }

  TEST_METHOD(ASnapshotTooOldOrNeverSentIsNotBuiltOn)
  {
    Link link;
    Game::SnapshotMessage world = SnapshotAt(100);
    world.others = {BodyAt(20, 5.0f)};
    const std::size_t whole = link.Pass(world);

    // The client claims a tick that is still to come, and one that was never sent: both get a whole snapshot.
    for (const std::uint32_t claimed : {105U, 99U, 77U})
    {
      ++world.serverTick;
      link.acked = claimed;
      Assert::AreEqual(static_cast<int>(whole), static_cast<int>(link.Write(world).size()));
    }
    // One it does hold, but from longer ago than is built on.
    world.serverTick = 100 + Game::MAX_BASELINE_AGE_TICKS + 1;
    link.acked = 100;
    Assert::AreEqual(static_cast<int>(whole), static_cast<int>(link.Write(world).size()));
    // And one just young enough.
    world.serverTick = 100 + Game::MAX_BASELINE_AGE_TICKS;
    Assert::IsTrue(link.Write(world).size() < whole);
  }

  TEST_METHOD(WhenNotEverybodyFitsTheNearestComeFirstAndTheRestFollow)
  {
    Link link;
    Game::SnapshotMessage world = SnapshotAt(10);
    // More than a client is ever told of, each a meter further off than the last, the farthest named first.
    constexpr int NAMED = 300;
    for (int index = NAMED; index > 0; --index)
    {
      world.others.push_back(BodyAt(static_cast<Game::SoldierId>(1000 + index), 0.25f * static_cast<float>(index)));
    }
    std::ranges::reverse(world.others);
    (void)link.Pass(world);
    const std::size_t first = link.received.others.size();
    Assert::IsTrue(first >= 50 && first < Game::MAX_SNAPSHOT_BODIES, L"a first snapshot holds what a datagram holds");
    for (std::size_t index = 0; index < first; ++index)
    {
      Assert::AreEqual(1001 + static_cast<int>(index), static_cast<int>(link.received.others[index].id));
    }

    // With each one read, more are added, until the client holds as many as it is ever told of: the nearest of them.
    for (int tick = 11; tick < 20; ++tick)
    {
      world.serverTick = static_cast<std::uint32_t>(tick);
      (void)link.Pass(world);
    }
    Assert::AreEqual(static_cast<int>(Game::MAX_SNAPSHOT_BODIES), static_cast<int>(link.received.others.size()));
    Assert::AreEqual(1001, static_cast<int>(link.received.others.front().id));
    Assert::AreEqual(1000 + static_cast<int>(Game::MAX_SNAPSHOT_BODIES), static_cast<int>(link.received.others.back().id));
  }

  TEST_METHOD(InACrowdThatDoesNotFitNobodyWaitsForLong)
  {
    // As many as a client is told of, all within reach and all moving: more than a datagram carries a tick.
    Link link;
    Game::SnapshotMessage world = SnapshotAt(100);
    for (int index = 0; index < static_cast<int>(Game::MAX_SNAPSHOT_BODIES); ++index)
    {
      world.others.push_back(BodyAt(static_cast<Game::SoldierId>(1000 + index), 0.4f * static_cast<float>(index + 1)));
    }
    std::uint32_t longestWait = 0;
    for (std::uint32_t tick = 100; tick < 400; ++tick)
    {
      world.serverTick = tick;
      for (Game::SoldierView& body : world.others)
      {
        body.feet.z += 0.15f;
        body.yawRadians += 0.01f;
      }
      (void)link.Pass(world);
      if (tick >= 130)
      {
        Assert::AreEqual(static_cast<int>(Game::MAX_SNAPSHOT_BODIES), static_cast<int>(link.received.others.size()));
        for (const Game::SoldierView& body : link.received.others)
        {
          longestWait = std::max(longestWait, tick - body.sampleTick);
        }
      }
    }
    Assert::IsTrue(longestWait >= 1U, L"this crowd was meant not to fit");
    // Measured at three ticks, with nothing lost and the client's word back at once.
    Assert::IsTrue(longestWait <= 5U, (L"a body waited " + std::to_wstring(longestWait) + L" ticks").c_str());
  }

  TEST_METHOD(OverABadNetworkEverySnapshotReadIsTheWorldAsItWas)
  {
    // Sixty bodies wander for a minute. A third of the snapshots is lost, and the client's word of what
    // it holds reaches the server two to nine ticks late. Whatever the client reads must be, for every
    // body, exactly what the server would have rounded that body to at the tick the client is told.
    Chance chance{0x534E4150U};
    const auto unit = [&chance] { return static_cast<float>(chance() % 10001U) / 10000.0f; };
    struct Wanderer
    {
      Game::SoldierView view;
      float headingRadians = 0.0f;
      bool told = true;
    };
    std::vector<Wanderer> wanderers;
    for (int index = 0; index < 60; ++index)
    {
      Wanderer wanderer;
      wanderer.view = BodyAt(static_cast<Game::SoldierId>(500 + index * 3), unit() * 400.0f - 200.0f, unit() * 400.0f - 200.0f);
      wanderer.headingRadians = unit() * XM_2PI;
      wanderers.push_back(wanderer);
    }

    Link link;
    std::map<std::uint32_t, std::map<Game::SoldierId, Game::SoldierView>> history; // by tick, then by body
    std::deque<std::pair<std::uint32_t, std::uint32_t>> acksOnTheWay;              // arrives at tick, says tick
    std::uint32_t serverHears = 0;
    int read = 0;
    int builtOnAnother = 0;
    for (std::uint32_t tick = 1; tick <= 1800; ++tick)
    {
      Game::SnapshotMessage world = SnapshotAt(tick);
      for (Wanderer& wanderer : wanderers)
      {
        // Some stand still for a while, some walk, some come and go, and all get hurt now and then.
        if (chance() % 200U == 0)
        {
          wanderer.told = !wanderer.told;
        }
        if (chance() % 50U == 0)
        {
          wanderer.headingRadians = unit() * XM_2PI;
        }
        if ((static_cast<std::uint32_t>(wanderer.view.id) + tick / 90U) % 3U != 0)
        {
          wanderer.view.feet.x += 0.2f * std::sin(wanderer.headingRadians);
          wanderer.view.feet.z += 0.2f * std::cos(wanderer.headingRadians);
          wanderer.view.yawRadians = wanderer.headingRadians;
        }
        if (chance() % 40U == 0)
        {
          wanderer.view.shieldPoints = unit() * 60.0f;
          wanderer.view.pitchRadians = unit() - 0.5f;
          wanderer.view.dashing = chance() % 2U == 0;
        }
        if (wanderer.told)
        {
          world.others.push_back(wanderer.view);
          history[tick][wanderer.view.id] = wanderer.view;
        }
      }
      history.erase(tick - std::min(tick, 200U));

      while (!acksOnTheWay.empty() && acksOnTheWay.front().first <= tick)
      {
        serverHears = std::max(serverHears, acksOnTheWay.front().second);
        acksOnTheWay.pop_front();
      }
      std::vector<std::byte> bytes;
      link.encoder.Encode(world, serverHears, bytes);
      Assert::IsTrue(bytes.size() <= Neuron::MAX_DATAGRAM_BYTES);
      if (chance() % 3U == 0)
      {
        continue; // lost
      }
      Game::SnapshotMessage received;
      Assert::IsTrue(link.decoder.Decode(bytes, received), L"a snapshot built on one the client holds was refused");
      ++read;
      builtOnAnother += serverHears != 0 ? 1 : 0;
      acksOnTheWay.emplace_back(tick + 2 + chance() % 8U, tick);
      std::ranges::sort(acksOnTheWay);

      Assert::IsTrue(received.serverTick == tick && received.others.size() <= world.others.size());
      for (const Game::SoldierView& body : received.others)
      {
        Assert::IsTrue(body.sampleTick <= tick && tick - body.sampleTick <= Game::MAX_BASELINE_AGE_TICKS + 1);
        const auto then = history.find(body.sampleTick);
        Assert::IsTrue(then != history.end() && then->second.contains(body.id), L"a body is of a tick at which nobody was told of it");
        const Game::SoldierView rounded = Game::ViewOf(Game::RecordOf(then->second.at(body.id), body.sampleTick));
        Assert::IsTrue(SameView(rounded, body), L"a body is not what it was at the tick it is said to be of");
        // And it is among those the client is told of now.
        Assert::IsTrue(history[tick].contains(body.id), L"a body that is no longer told of is still held");
      }
      // Sixty bodies fit: nobody the client is told of is missing once a snapshot it holds is built on.
      if (serverHears != 0)
      {
        Assert::AreEqual(world.others.size(), received.others.size());
      }
    }
    Assert::IsTrue(read > 1000 && builtOnAnother > 900);
  }

  TEST_METHOD(EveryCutAndEveryPaddingOfASnapshotIsRefused)
  {
    Link link;
    Game::SnapshotMessage world = SnapshotAt(10);
    world.others = {BodyAt(20, 5.0f), BodyAt(21, 6.0f), BodyAt(22, 7.0f)};
    const std::vector<std::byte> whole = link.Write(world);
    Assert::IsTrue(link.Read(whole));
    world.serverTick = 11;
    world.others = {BodyAt(20, 5.5f), BodyAt(22, 7.0f), BodyAt(23, 8.0f)};
    const std::vector<std::byte> change = link.Write(world);

    for (const std::vector<std::byte>& bytes : {whole, change})
    {
      Game::SnapshotMessage received;
      for (std::size_t length = 0; length < bytes.size(); ++length)
      {
        Assert::IsFalse(link.decoder.Decode(std::span(bytes.data(), length), received));
      }
      std::vector<std::byte> longer = bytes;
      longer.push_back(std::byte{0});
      Assert::IsFalse(link.decoder.Decode(longer, received));
      Assert::IsTrue(link.decoder.Decode(bytes, received));
    }
  }

  TEST_METHOD(ASnapshotNoServerWritesIsRefused)
  {
    Link link;
    Game::SnapshotMessage world = SnapshotAt(10);
    world.others = {BodyAt(20, 5.0f)};
    const std::vector<std::byte> whole = link.Write(world);
    Game::SnapshotMessage received;
    Assert::IsTrue(link.decoder.Decode(whole, received));

    // The one body is written whole at the end: its number, three places of three bytes, its yaw, and five single bytes.
    const std::size_t body = whole.size() - Game::WHOLE_RECORD_BYTES;
    const auto with = [&whole](std::size_t _at, unsigned char _value)
    {
      std::vector<std::byte> changed = whole;
      changed[_at] = std::byte{_value};
      return changed;
    };
    Assert::IsFalse(link.decoder.Decode(with(whole.size() - 2, 0x20), received), L"a kind that does not exist");
    Assert::IsFalse(link.decoder.Decode(with(whole.size() - 2, 0x03), received), L"a weapon that does not exist");
    Assert::IsFalse(link.decoder.Decode(with(body + 12, 0x10), received), L"a yaw of more than a turn");
    Assert::IsFalse(link.decoder.Decode(with(body, 7), received), L"the client's own body among the others");
    Assert::IsFalse(link.decoder.Decode(with(0, static_cast<unsigned char>(Game::MessageKind::Events)), received));
    // Built on a tick before the first, and on one from longer ago than is ever built on.
    Assert::IsFalse(link.decoder.Decode(with(5, 11), received));
    Assert::IsFalse(link.decoder.Decode(with(5, static_cast<unsigned char>(Game::MAX_BASELINE_AGE_TICKS + 1)), received));

    // The same body twice.
    Game::SnapshotMessage twice = world;
    twice.others.push_back(BodyAt(20, 9.0f));
    Game::SnapshotEncoder fresh;
    std::vector<std::byte> bytes;
    fresh.Encode(twice, 0, bytes);
    Assert::IsTrue(link.decoder.Decode(bytes, received), L"the server tells of a body once");
    Assert::AreEqual(1, static_cast<int>(received.others.size()));
    std::vector<std::byte> forged = whole;
    forged[whole.size() - Game::WHOLE_RECORD_BYTES - 1] = std::byte{2};
    forged.insert(forged.end(), whole.end() - static_cast<std::ptrdiff_t>(Game::WHOLE_RECORD_BYTES), whole.end());
    Assert::IsFalse(link.decoder.Decode(forged, received), L"a body named twice");

    // An own body that is not a number.
    world.ownMotion.feet.y = std::numeric_limits<float>::quiet_NaN();
    fresh.Encode(world, 0, bytes);
    Assert::IsFalse(link.decoder.Decode(bytes, received));
  }

  TEST_METHOD(ABodyThatIsNotANumberOrFarBeyondAnyMapIsRoundedToSomethingThatIs)
  {
    Game::SnapshotMessage world = SnapshotAt(10);
    world.others = {BodyAt(20, 5.0f), BodyAt(21, 6.0f)};
    world.others[0].feet.x = std::numeric_limits<float>::infinity();
    world.others[0].yawRadians = std::numeric_limits<float>::quiet_NaN();
    world.others[0].shieldPoints = std::numeric_limits<float>::quiet_NaN();
    world.others[1].feet = {1.0e9f, -1.0e9f, 0.0f};
    world.others[1].yawRadians = -0.001f;
    world.others[1].pitchRadians = 99.0f;
    world.others[1].platingPoints = 1000.0f;
    world.others[1].windUp = 1.0f;
    Link link;
    (void)link.Pass(world);
    const Game::SoldierView& lost = *Find(link.received, 20);
    Assert::AreEqual(0.0f, lost.feet.x, 0.0f);
    Assert::AreEqual(0.0f, lost.yawRadians, 0.0f);
    Assert::AreEqual(0.0f, lost.shieldPoints, 0.0f);
    const Game::SoldierView& far = *Find(link.received, 21);
    Assert::IsTrue(far.feet.x > 131000.0f && far.feet.x < 131100.0f && far.feet.y < -131000.0f);
    Assert::IsTrue(far.yawRadians > 6.2f && far.yawRadians < XM_2PI);
    Assert::AreEqual(XM_PIDIV2, far.pitchRadians, 1.0e-6f);
    Assert::AreEqual(255.0f, far.platingPoints, 0.0f);
    Assert::AreEqual(255.0f / 256.0f, far.windUp, 0.0f);
  }

  TEST_METHOD(BytesThatWereTamperedWithNeverBreakTheReader)
  {
    Link link;
    Game::SnapshotMessage world = SnapshotAt(10);
    for (int index = 0; index < 30; ++index)
    {
      world.others.push_back(BodyAt(static_cast<Game::SoldierId>(20 + index), static_cast<float>(index)));
    }
    std::vector<std::vector<std::byte>> written{link.Write(world)};
    Assert::IsTrue(link.Read(written.back()));
    world.serverTick = 11;
    for (Game::SoldierView& body : world.others)
    {
      body.feet.x += 0.3f;
    }
    world.others.erase(world.others.begin() + 3);
    world.others.push_back(BodyAt(90, 40.0f));
    written.push_back(link.Write(world));

    Chance chance{0x46555A5AU};
    for (int round = 0; round < 20000; ++round)
    {
      std::vector<std::byte> bytes = written[chance() % written.size()];
      const std::uint32_t hits = 1 + chance() % 4U;
      for (std::uint32_t hit = 0; hit < hits; ++hit)
      {
        bytes[chance() % bytes.size()] = std::byte{static_cast<unsigned char>(chance() & 0xFFU)};
      }
      Game::SnapshotMessage received;
      if (link.decoder.Decode(bytes, received))
      {
        // Whatever was let through is something a client can draw.
        Assert::IsTrue(received.others.size() <= Game::MAX_SNAPSHOT_BODIES);
        for (const Game::SoldierView& body : received.others)
        {
          Assert::IsTrue(std::isfinite(body.feet.x) && std::isfinite(body.feet.y) && std::isfinite(body.feet.z));
          Assert::IsTrue(body.id != received.ownId && body.kind <= Game::LAST_BODY_KIND && body.weapon <= Game::WeaponKind::Strike);
        }
      }
    }
  }
};

} // namespace GameCommonTests
