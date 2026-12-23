#include "pch.h"

#include "Protocol.h"
#include "Transport.h"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace GameCommonTests
{

namespace
{

Game::SnapshotMessage FullSnapshot()
{
  Game::SnapshotMessage snapshot;
  snapshot.serverTick = 123456;
  snapshot.lastClientTickApplied = 123450;
  snapshot.ownId = 7;
  snapshot.ownMotion.feet = {1.5f, -2.25f, 300.125f};
  snapshot.ownMotion.velocity = {0.1f, 0.2f, 0.3f};
  snapshot.ownMotion.dashDirection = {0.0f, 0.0f, 1.0f};
  snapshot.ownMotion.energyPoints = 77.7f;
  snapshot.ownMotion.dashTicksLeft = 3;
  snapshot.ownMotion.buttonsLastTick = Game::Button::DASH;
  snapshot.ownMotion.grounded = true;
  snapshot.ownMotion.modules = Game::ModuleBit(Game::ModuleKind::JumpJet);
  snapshot.ownVitals = {.shieldPoints = 12.5f, .platingPoints = 99.0f, .ticksSinceHit = 17};
  snapshot.ownVitals.overchargeTicksLeft = 1199;
  snapshot.standing = 8;
  snapshot.playerDeaths = 513;
  for (std::size_t index = 0; index < Game::MAX_SNAPSHOT_SOLDIERS; ++index)
  {
    snapshot.others.push_back({.id = static_cast<Game::SoldierId>(100 + index),
                               .feet = {static_cast<float>(index), 2.0f, -3.0f},
                               .yawRadians = 1.0f,
                               .pitchRadians = -0.5f,
                               .shieldPoints = 0.2f,
                               .platingPoints = 110.0f,
                               .weapon = index % 3 == 0 ? Game::WeaponKind::Strike : Game::WeaponKind::Autorifle,
                               .dashing = index % 2 == 0,
                               .kind = index % 3 == 0 ? Game::BodyKind::Runner : Game::BodyKind::Soldier,
                               .windUp = static_cast<float>(index % 5) * 0.25f});
  }
  return snapshot;
}

template <typename T> bool EveryCutIsRefused(const std::vector<std::byte>& _bytes)
{
  for (std::size_t length = 0; length < _bytes.size(); ++length)
  {
    T message;
    if (Game::Decode(std::span(_bytes.data(), length), message))
    {
      return false;
    }
  }
  std::vector<std::byte> longer = _bytes;
  longer.push_back(std::byte{0});
  T message;
  return !Game::Decode(longer, message);
}

} // namespace

TEST_CLASS(ProtocolTests)
{
public:
  TEST_METHOD(HelloAndWelcomeRoundTrip)
  {
    std::vector<std::byte> bytes;
    Game::Encode(Game::HelloMessage{}, bytes);
    Game::HelloMessage hello{.version = 0};
    Assert::IsTrue(Game::Decode(bytes, hello));
    Assert::AreEqual(static_cast<int>(Game::PROTOCOL_VERSION), static_cast<int>(hello.version));
    Assert::IsTrue(EveryCutIsRefused<Game::HelloMessage>(bytes));

    Game::Encode(Game::WelcomeMessage{.soldier = 513, .serverTick = 70000}, bytes);
    Game::WelcomeMessage welcome;
    Assert::IsTrue(Game::Decode(bytes, welcome));
    Assert::AreEqual(513, static_cast<int>(welcome.soldier));
    Assert::IsTrue(welcome.serverTick == 70000U);
    Assert::IsTrue(EveryCutIsRefused<Game::WelcomeMessage>(bytes));
    // A message is only ever decoded as what it says it is.
    Assert::IsFalse(Game::Decode(bytes, hello));
  }

  TEST_METHOD(QuantizedInputSurvivesTheWireUnchanged)
  {
    const Game::MoveInput raw{.forward = 0.7071f, .right = -1.0f, .yawRadians = -2.0f, .pitchRadians = 0.61f, .buttons = 0xFF};
    const Game::MoveInput quantized = Game::Quantized(raw);
    Assert::AreEqual(raw.forward, quantized.forward, 0.01f);
    Assert::AreEqual(-1.0f, quantized.right, 0.0f);
    Assert::AreEqual(raw.pitchRadians, quantized.pitchRadians, 1.0e-4f);
    Assert::AreEqual(raw.yawRadians + 6.2831853f, quantized.yawRadians, 1.0e-4f); // a yaw comes back in 0 to 2 pi
    Assert::AreEqual(0x3F, static_cast<int>(quantized.buttons));                  // the six buttons there are

    Game::InputMessage sent;
    sent.clientTick = 900;
    sent.lastServerTickSeen = 880;
    sent.frames.push_back({.move = quantized, .weapon = Game::WeaponKind::Autorifle, .viewTick = 877, .viewFraction = 0.75f});
    sent.frames.push_back({.move = Game::Quantized({.forward = -0.3f, .yawRadians = 6.2831f})});
    std::vector<std::byte> bytes;
    Game::Encode(sent, bytes);
    Game::InputMessage received;
    Assert::IsTrue(Game::Decode(bytes, received));
    Assert::IsTrue(received.clientTick == 900U && received.lastServerTickSeen == 880U);
    Assert::AreEqual(2, static_cast<int>(received.frames.size()));
    for (std::size_t index = 0; index < 2; ++index)
    {
      // Exactly, not nearly: the server steps what the client predicted with.
      Assert::AreEqual(sent.frames[index].move.forward, received.frames[index].move.forward, 0.0f);
      Assert::AreEqual(sent.frames[index].move.right, received.frames[index].move.right, 0.0f);
      Assert::AreEqual(sent.frames[index].move.yawRadians, received.frames[index].move.yawRadians, 0.0f);
      Assert::AreEqual(sent.frames[index].move.pitchRadians, received.frames[index].move.pitchRadians, 0.0f);
      Assert::IsTrue(received.frames[index].move.buttons == sent.frames[index].move.buttons);
      Assert::IsTrue(received.frames[index].weapon == sent.frames[index].weapon);
      Assert::IsTrue(received.frames[index].viewTick == sent.frames[index].viewTick);
      Assert::AreEqual(sent.frames[index].viewFraction, received.frames[index].viewFraction, 0.0f);
    }
    Assert::IsTrue(EveryCutIsRefused<Game::InputMessage>(bytes));
  }

  TEST_METHOD(AViewFractionStaysBelowTheNextTick)
  {
    Game::InputMessage sent;
    Game::InputFrame frame;
    frame.viewTick = 5;
    frame.viewFraction = 1.0f;
    sent.frames.push_back(frame);
    frame.viewFraction = -3.0f;
    sent.frames.push_back(frame);
    std::vector<std::byte> bytes;
    Game::Encode(sent, bytes);
    Game::InputMessage received;
    Assert::IsTrue(Game::Decode(bytes, received));
    Assert::AreEqual(255.0f / 256.0f, received.frames[0].viewFraction, 0.0f);
    Assert::AreEqual(0.0f, received.frames[1].viewFraction, 0.0f);
  }

  TEST_METHOD(AnAimOffsetCrossesTheWireAndIsHeldToItsLimit)
  {
    Game::InputMessage sent;
    Game::InputFrame frame;
    frame.aimYawOffsetRadians = -0.0432f;
    frame.aimPitchOffsetRadians = 0.0117f;
    sent.frames.push_back(frame);
    frame.aimYawOffsetRadians = 3.0f; // behind the soldier's own back
    frame.aimPitchOffsetRadians = -3.0f;
    sent.frames.push_back(frame);
    std::vector<std::byte> bytes;
    Game::Encode(sent, bytes);
    Game::InputMessage received;
    Assert::IsTrue(Game::Decode(bytes, received));
    // To a thousandth of a degree: a centimeter at the far end of the autorifle's reach.
    Assert::AreEqual(-0.0432f, received.frames[0].aimYawOffsetRadians, 2.0e-5f);
    Assert::AreEqual(0.0117f, received.frames[0].aimPitchOffsetRadians, 2.0e-5f);
    Assert::AreEqual(Game::MAX_AIM_OFFSET_RADIANS, received.frames[1].aimYawOffsetRadians, 0.0f);
    Assert::AreEqual(-Game::MAX_AIM_OFFSET_RADIANS, received.frames[1].aimPitchOffsetRadians, 0.0f);
  }

  TEST_METHOD(EveryYawQuantizesToItself)
  {
    for (std::uint32_t step = 0; step < 65536; step += 7)
    {
      const float yawRadians = Game::Quantized({.yawRadians = static_cast<float>(step) * 9.58738e-5f}).yawRadians;
      const float again = Game::Quantized({.yawRadians = yawRadians}).yawRadians;
      Assert::AreEqual(yawRadians, again, 0.0f);
    }
  }

  TEST_METHOD(AnInputMessageHoldsOneToFourFrames)
  {
    Game::InputMessage message;
    std::vector<std::byte> bytes;
    Game::Encode(message, bytes);
    Game::InputMessage received;
    Assert::IsFalse(Game::Decode(bytes, received)); // none

    message.frames.resize(9);
    Game::Encode(message, bytes);
    Assert::IsTrue(Game::Decode(bytes, received));
    Assert::AreEqual(static_cast<int>(Game::MAX_INPUT_FRAMES), static_cast<int>(received.frames.size()));

    // A count that lies about what follows, and a weapon that does not exist.
    std::vector<std::byte> lying = bytes;
    lying[9] = std::byte{5};
    Assert::IsFalse(Game::Decode(lying, received));
    std::vector<std::byte> unknownWeapon = bytes;
    unknownWeapon[unknownWeapon.size() - 10] = std::byte{9}; // the weapon of the last frame, before its view time and aim
    Assert::IsFalse(Game::Decode(unknownWeapon, received));
    // A runner's blow is a weapon the server tells of and no player may ask for.
    unknownWeapon[unknownWeapon.size() - 10] = static_cast<std::byte>(Game::WeaponKind::Strike);
    Assert::IsFalse(Game::Decode(unknownWeapon, received));
    unknownWeapon[unknownWeapon.size() - 10] = static_cast<std::byte>(Game::WeaponKind::Autorifle);
    Assert::IsTrue(Game::Decode(unknownWeapon, received));
  }

  TEST_METHOD(AFullSnapshotFitsADatagramAndRoundTrips)
  {
    const Game::SnapshotMessage sent = FullSnapshot();
    std::vector<std::byte> bytes;
    Game::Encode(sent, bytes);
    Assert::IsTrue(bytes.size() <= Neuron::MAX_DATAGRAM_BYTES);

    Game::SnapshotMessage received;
    Assert::IsTrue(Game::Decode(bytes, received));
    Assert::IsTrue(received.serverTick == sent.serverTick && received.lastClientTickApplied == sent.lastClientTickApplied);
    Assert::AreEqual(7, static_cast<int>(received.ownId));
    // The client's own body is exact.
    Assert::AreEqual(sent.ownMotion.feet.x, received.ownMotion.feet.x, 0.0f);
    Assert::AreEqual(sent.ownMotion.feet.y, received.ownMotion.feet.y, 0.0f);
    Assert::AreEqual(sent.ownMotion.feet.z, received.ownMotion.feet.z, 0.0f);
    Assert::AreEqual(sent.ownMotion.velocity.y, received.ownMotion.velocity.y, 0.0f);
    Assert::AreEqual(sent.ownMotion.energyPoints, received.ownMotion.energyPoints, 0.0f);
    Assert::AreEqual(3, static_cast<int>(received.ownMotion.dashTicksLeft));
    Assert::IsTrue(received.ownMotion.grounded && received.ownMotion.buttonsLastTick == Game::Button::DASH);
    Assert::AreEqual(12.5f, received.ownVitals.shieldPoints, 0.0f);
    Assert::IsTrue(received.ownVitals.ticksSinceHit == 17U);
    Assert::IsTrue(received.standing == 8 && received.playerDeaths == 513);

    Assert::AreEqual(static_cast<int>(Game::MAX_SNAPSHOT_SOLDIERS), static_cast<int>(received.others.size()));
    const Game::SoldierView& view = received.others[3];
    Assert::AreEqual(103, static_cast<int>(view.id));
    Assert::AreEqual(3.0f, view.feet.x, 0.0f);
    Assert::AreEqual(1.0f, view.yawRadians, 1.0e-4f);
    Assert::AreEqual(-0.5f, view.pitchRadians, 1.0e-4f);
    Assert::AreEqual(1.0f, view.shieldPoints, 0.0f); // 0.2 rounds up: not broken yet
    Assert::AreEqual(110.0f, view.platingPoints, 0.0f);
    // The third is a runner halfway into a blow, and the fourth a soldier.
    Assert::IsTrue(view.weapon == Game::WeaponKind::Strike && !view.dashing);
    Assert::IsTrue(view.kind == Game::BodyKind::Runner);
    Assert::AreEqual(0.75f, view.windUp, 0.0f);
    Assert::IsTrue(received.others[4].dashing);
    Assert::IsTrue(received.others[4].kind == Game::BodyKind::Soldier && received.others[4].weapon == Game::WeaponKind::Autorifle);
    Assert::AreEqual(0.0f, received.others[5].windUp, 0.0f);

    // A kind or a weapon that does not exist is refused. The byte that holds both is the last but one of a view.
    std::vector<std::byte> unknownKind = bytes;
    unknownKind[unknownKind.size() - 2] = std::byte{0x20};
    Assert::IsFalse(Game::Decode(unknownKind, received));
    std::vector<std::byte> unknownWeapon = bytes;
    unknownWeapon[unknownWeapon.size() - 2] = std::byte{0x03};
    Assert::IsFalse(Game::Decode(unknownWeapon, received));

    Assert::IsTrue(EveryCutIsRefused<Game::SnapshotMessage>(bytes));
  }

  TEST_METHOD(ASnapshotThatIsNotANumberIsRefused)
  {
    Game::SnapshotMessage snapshot = FullSnapshot();
    snapshot.ownMotion.feet.y = std::numeric_limits<float>::quiet_NaN();
    std::vector<std::byte> bytes;
    Game::Encode(snapshot, bytes);
    Game::SnapshotMessage received;
    Assert::IsFalse(Game::Decode(bytes, received));

    snapshot = FullSnapshot();
    snapshot.others[0].feet.x = std::numeric_limits<float>::infinity();
    Game::Encode(snapshot, bytes);
    Assert::IsFalse(Game::Decode(bytes, received));
  }

  TEST_METHOD(EventsRoundTrip)
  {
    Game::EventsMessage sent;
    sent.serverTick = 55;
    sent.events.push_back({.kind = Game::CombatEventKind::Fired,
                           .source = 1,
                           .target = 1,
                           .weapon = Game::WeaponKind::PulseRifle,
                           .position = {1.0f, 2.0f, 3.0f},
                           .direction = {0.0f, 0.0f, 1.0f},
                           .onShield = true});
    sent.events.push_back({.kind = Game::CombatEventKind::Killed,
                           .source = 1,
                           .target = 2,
                           .weapon = Game::WeaponKind::Strike,
                           .position = {4.0f, 5.0f, 6.0f},
                           .direction = {1.0f, 0.0f, 0.0f},
                           .toHead = true});
    std::vector<std::byte> bytes;
    Game::Encode(sent, bytes);
    Game::EventsMessage received;
    Assert::IsTrue(Game::Decode(bytes, received));
    Assert::IsTrue(received.serverTick == 55U);
    Assert::AreEqual(2, static_cast<int>(received.events.size()));
    Assert::IsTrue(received.events[1].kind == Game::CombatEventKind::Killed && received.events[1].toHead);
    Assert::IsTrue(received.events[0].onShield && !received.events[0].toHead && !received.events[1].onShield);
    Assert::IsTrue(received.events[1].weapon == Game::WeaponKind::Strike);
    Assert::AreEqual(2, static_cast<int>(received.events[1].target));
    Assert::AreEqual(6.0f, received.events[1].position.z, 0.0f);
    Assert::AreEqual(1.0f, received.events[0].direction.z, 0.0f);
    Assert::IsTrue(EveryCutIsRefused<Game::EventsMessage>(bytes));

    std::vector<std::byte> unknownKind = bytes;
    unknownKind[6] = std::byte{77};
    Assert::IsFalse(Game::Decode(unknownKind, received));

    // The last byte of the last event holds its marks: one that says more than there is to say is refused.
    std::vector<std::byte> unknownMark = bytes;
    unknownMark.back() = std::byte{4};
    Assert::IsFalse(Game::Decode(unknownMark, received));
  }

  TEST_METHOD(PeekKindKnowsEveryMessageAndNothingElse)
  {
    std::vector<std::byte> bytes;
    Game::MessageKind kind = Game::MessageKind::Hello;
    Assert::IsFalse(Game::PeekKind(bytes, kind));
    Game::Encode(FullSnapshot(), bytes);
    Assert::IsTrue(Game::PeekKind(bytes, kind) && kind == Game::MessageKind::Snapshot);
    Game::Encode(Game::EventsMessage{}, bytes);
    Assert::IsTrue(Game::PeekKind(bytes, kind) && kind == Game::MessageKind::Events);
    bytes[0] = std::byte{0};
    Assert::IsFalse(Game::PeekKind(bytes, kind));
    Game::Encode(Game::BoardMessage{}, bytes);
    Assert::IsTrue(Game::PeekKind(bytes, kind) && kind == Game::MessageKind::Board);
    Game::Encode(Game::TakeOrderMessage{}, bytes);
    Assert::IsTrue(Game::PeekKind(bytes, kind) && kind == Game::MessageKind::TakeOrder);
    Game::Encode(Game::BuyModuleMessage{}, bytes);
    Assert::IsTrue(Game::PeekKind(bytes, kind) && kind == Game::MessageKind::BuyModule);
    Game::Encode(Game::PressOnMessage{}, bytes);
    Assert::IsTrue(Game::PeekKind(bytes, kind) && kind == Game::MessageKind::PressOn);
    bytes[0] = std::byte{10};
    Assert::IsFalse(Game::PeekKind(bytes, kind));
  }

  TEST_METHOD(ABoardSurvivesTheWire)
  {
    Game::BoardMessage sent;
    sent.board.offers = {Game::OrderOffer{.site = 4, .strength = 2, .reward = 200},
                         Game::OrderOffer{.site = 7, .strength = 5, .reward = 500},
                         Game::OrderOffer{.site = 0, .strength = 1, .reward = 100}};
    sent.board.offerCount = 3;
    sent.board.stage = Game::OrderStage::Homeward;
    sent.board.active = {.site = 2, .strength = 3, .reward = 300};
    sent.board.lastEnding = Game::OrderEnding::Failed;
    sent.board.completed = 12;
    sent.board.failed = 700;
    sent.board.money = 3000000000U;
    sent.board.lastPay = 450;
    sent.board.modules = Game::EVERY_MODULE;
    sent.board.hasFurther = true;
    sent.board.further = {.site = 6, .strength = 4, .reward = 600};
    sent.board.carried = 450;
    sent.board.pressOffers = 9;
    sent.board.pressesTaken = 4;

    std::vector<std::byte> bytes;
    Game::Encode(sent, bytes);
    Game::BoardMessage received;
    Assert::IsTrue(Game::Decode(bytes, received));
    Assert::IsTrue(received.board == sent.board);

    // An open board carries no order, and only the offers that stand.
    sent.board.stage = Game::OrderStage::None;
    sent.board.active = {};
    sent.board.offerCount = 1;
    sent.board.offers[1] = {};
    sent.board.offers[2] = {};
    Game::Encode(sent, bytes);
    Assert::IsTrue(Game::Decode(bytes, received));
    Assert::IsTrue(received.board == sent.board);
  }

  TEST_METHOD(ABoardThatIsCutShortOrOutOfRangeIsRefused)
  {
    Game::BoardMessage sent;
    sent.board.offers[0] = {.site = 1, .strength = 3, .reward = 300};
    sent.board.offerCount = 1;
    sent.board.stage = Game::OrderStage::Out;
    sent.board.active = {.site = 2, .strength = 4, .reward = 400};
    std::vector<std::byte> bytes;
    Game::Encode(sent, bytes);
    Game::BoardMessage received;
    Assert::IsTrue(Game::Decode(bytes, received));

    for (std::size_t length = 0; length < bytes.size(); ++length)
    {
      Assert::IsFalse(Game::Decode(std::span<const std::byte>(bytes).first(length), received));
    }
    std::vector<std::byte> longer = bytes;
    longer.push_back(std::byte{0});
    Assert::IsFalse(Game::Decode(longer, received));

    // The count of offers, the strength of the first, and the stage, each past what there is.
    std::vector<std::byte> broken = bytes;
    broken[1] = std::byte{4};
    Assert::IsFalse(Game::Decode(broken, received));
    broken = bytes;
    broken[4] = std::byte{6};
    Assert::IsFalse(Game::Decode(broken, received));
    broken[4] = std::byte{0};
    Assert::IsFalse(Game::Decode(broken, received));
    broken = bytes;
    broken[7] = std::byte{3};
    Assert::IsFalse(Game::Decode(broken, received));
  }

  TEST_METHOD(AskingForAnOrderSurvivesTheWire)
  {
    const Game::TakeOrderMessage sent{.offer = 2, .seen = {.site = 5, .strength = 4, .reward = 400}};
    std::vector<std::byte> bytes;
    Game::Encode(sent, bytes);
    Game::TakeOrderMessage received;
    Assert::IsTrue(Game::Decode(bytes, received));
    Assert::IsTrue(received.offer == 2 && received.seen == sent.seen);

    for (std::size_t length = 0; length < bytes.size(); ++length)
    {
      Assert::IsFalse(Game::Decode(std::span<const std::byte>(bytes).first(length), received));
    }
    // An offer the board has no place for.
    bytes[1] = std::byte{3};
    Assert::IsFalse(Game::Decode(bytes, received));
  }

  TEST_METHOD(ASnapshotCarriesTheModulesAndTheOverchargeCooldown)
  {
    std::vector<std::byte> bytes;
    Game::Encode(FullSnapshot(), bytes);
    Game::SnapshotMessage received;
    Assert::IsTrue(Game::Decode(bytes, received));
    Assert::IsTrue(received.ownMotion.modules == Game::ModuleBit(Game::ModuleKind::JumpJet));
    Assert::IsTrue(received.ownVitals.overchargeTicksLeft == 1199);
  }

  TEST_METHOD(AskingToBuyAModuleSurvivesTheWireAndAnUnknownModuleIsRefused)
  {
    std::vector<std::byte> bytes;
    Game::Encode(Game::BuyModuleMessage{.module = Game::ModuleKind::JumpJet}, bytes);
    Game::BuyModuleMessage received;
    Assert::IsTrue(Game::Decode(bytes, received));
    Assert::IsTrue(received.module == Game::ModuleKind::JumpJet);

    bytes.back() = std::byte{2};
    Assert::IsFalse(Game::Decode(bytes, received));
    bytes.pop_back();
    Assert::IsFalse(Game::Decode(bytes, received));
  }

  TEST_METHOD(PressingOnSurvivesTheWireWithTheOrderThatWasSeen)
  {
    std::vector<std::byte> bytes;
    const Game::OrderOffer seen{.site = 3, .strength = 5, .reward = 750};
    Game::Encode(Game::PressOnMessage{.seen = seen}, bytes);
    Game::PressOnMessage received;
    Assert::IsTrue(Game::Decode(bytes, received));
    Assert::IsTrue(received.seen == seen);
    bytes.pop_back();
    Assert::IsFalse(Game::Decode(bytes, received));
  }

  TEST_METHOD(ABoardWithoutAFurtherOrderCarriesNone)
  {
    Game::BoardMessage sent;
    sent.board.stage = Game::OrderStage::Out;
    sent.board.active = {.site = 2, .strength = 3, .reward = 450};
    sent.board.carried = 200;
    sent.board.pressOffers = 1;
    sent.board.pressesTaken = 1;
    std::vector<std::byte> without;
    Game::Encode(sent, without);
    Game::BoardMessage received;
    Assert::IsTrue(Game::Decode(without, received));
    Assert::IsTrue(received.board == sent.board);

    sent.board.hasFurther = true;
    sent.board.further = {.site = 1, .strength = 4, .reward = 600};
    std::vector<std::byte> with;
    Game::Encode(sent, with);
    Assert::IsTrue(with.size() > without.size());
    Assert::IsTrue(Game::Decode(with, received));
    Assert::IsTrue(received.board == sent.board);
  }
};

} // namespace GameCommonTests
