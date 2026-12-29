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
  TEST_METHOD(AHelloOfAnotherVersionIsReadAsFarAsItsVersion)
  {
    // Whatever another version says after its number, short or long, this one hears the number.
    for (const std::size_t tail : {std::size_t{0}, std::size_t{3}, std::size_t{8}, std::size_t{40}})
    {
      std::vector<std::byte> bytes{std::byte{static_cast<unsigned char>(Game::MessageKind::Hello)},
                                   std::byte{static_cast<unsigned char>(Game::PROTOCOL_VERSION + 1)}};
      bytes.resize(bytes.size() + tail, std::byte{0x5A});
      Game::HelloMessage hello;
      Assert::IsTrue(Game::Decode(bytes, hello));
      Assert::AreEqual(Game::PROTOCOL_VERSION + 1, static_cast<int>(hello.version));
    }
    // A kind and no version is nothing.
    Game::HelloMessage hello;
    Assert::IsFalse(Game::Decode(std::vector<std::byte>{std::byte{static_cast<unsigned char>(Game::MessageKind::Hello)}}, hello));
  }

  TEST_METHOD(ARefusalRoundTripsAndOneOfAnotherVersionSaysSo)
  {
    std::vector<std::byte> bytes;
    Game::Encode(Game::RefusedMessage{.reason = Game::RefusalReason::OtherWorld}, bytes);
    Game::RefusedMessage refused;
    Assert::IsTrue(Game::Decode(bytes, refused));
    Assert::IsTrue(refused.reason == Game::RefusalReason::OtherWorld);
    Assert::AreEqual(static_cast<int>(Game::PROTOCOL_VERSION), static_cast<int>(refused.serverVersion));
    Assert::IsTrue(EveryCutIsRefused<Game::RefusedMessage>(bytes));

    // A reason this version does not know, from a server of this version, is refused.
    std::vector<std::byte> unknown = bytes;
    unknown[1] = std::byte{200};
    Assert::IsFalse(Game::Decode(unknown, refused));

    // From a server of another version it is that the versions differ, whatever else it holds.
    std::vector<std::byte> other = unknown;
    other[2] = std::byte{static_cast<unsigned char>(Game::PROTOCOL_VERSION + 1)};
    other.resize(other.size() + 7, std::byte{0x33});
    Assert::IsTrue(Game::Decode(other, refused));
    Assert::IsTrue(refused.reason == Game::RefusalReason::OtherVersion);
    Assert::AreEqual(Game::PROTOCOL_VERSION + 1, static_cast<int>(refused.serverVersion));
  }

  TEST_METHOD(HelloAndWelcomeRoundTrip)
  {
    std::vector<std::byte> bytes;
    Game::Encode(Game::HelloMessage{.world = 0x0123456789ABCDEFULL}, bytes);
    Game::HelloMessage hello{.version = 0};
    Assert::IsTrue(Game::Decode(bytes, hello));
    Assert::AreEqual(static_cast<int>(Game::PROTOCOL_VERSION), static_cast<int>(hello.version));
    Assert::IsTrue(hello.world == 0x0123456789ABCDEFULL);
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
    bytes.assign(1, std::byte{static_cast<unsigned char>(Game::MessageKind::Snapshot)});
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
    Game::Encode(Game::RefusedMessage{}, bytes);
    Assert::IsTrue(Game::PeekKind(bytes, kind) && kind == Game::MessageKind::Refused);
    // A refusal keeps its number in every version (ADR-063), so what comes later comes after it.
    Assert::IsTrue(bytes[0] == std::byte{10});
    Game::Encode(Game::HandleCaseMessage{}, bytes);
    Assert::IsTrue(Game::PeekKind(bytes, kind) && kind == Game::MessageKind::HandleCase);
    bytes[0] = std::byte{12};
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
    sent.board.gateTrips = Game::MOST_GATE_TRIPS;
    sent.board.feedsDone = 5;
    sent.board.feedsAtRisk = 4;
    sent.board.gateSite = 21;
    sent.board.workQuarters = 3;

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

  TEST_METHOD(AnOrderOnAnIslandIsReadAndMoreTripsThanThereAreAreNot)
  {
    Game::BoardMessage sent;
    sent.board.stage = Game::OrderStage::Out;
    sent.board.active = {.kind = Game::OrderKind::Restart, .site = 20, .strength = 4, .reward = 400};
    std::vector<std::byte> bytes;
    Game::Encode(sent, bytes);
    Game::BoardMessage received;
    Assert::IsTrue(Game::Decode(bytes, received));
    Assert::IsTrue(received.board == sent.board);

    sent.board.gateTrips = Game::MOST_GATE_TRIPS + 1;
    bytes.clear();
    Game::Encode(sent, bytes);
    Assert::IsFalse(Game::Decode(bytes, received));
  }

  TEST_METHOD(ARecoverOrderIsReadWithWhereItsCaseIs)
  {
    Game::BoardMessage sent;
    sent.board.offers[0] = {.kind = Game::OrderKind::Recover, .site = 4, .strength = 2, .reward = 200};
    sent.board.offerCount = 1;
    sent.board.stage = Game::OrderStage::Out;
    sent.board.active = {.kind = Game::OrderKind::Recover, .site = 1, .strength = 3, .reward = 300};
    sent.board.caseState = Game::CaseState::Down;
    sent.board.caseXMeters = -123.25f;
    sent.board.caseZMeters = 456.5f;
    std::vector<std::byte> bytes;
    Game::Encode(sent, bytes);
    Game::BoardMessage received;
    Assert::IsTrue(Game::Decode(bytes, received));
    Assert::IsTrue(received.board == sent.board);

    // A state there is none of, or a place that is no number, is refused.
    const std::size_t stateAt = bytes.size() - 10;
    Assert::IsTrue(bytes[stateAt] == std::byte{static_cast<unsigned char>(Game::CaseState::Down)});
    bytes[stateAt] = std::byte{static_cast<unsigned char>(Game::LAST_CASE_STATE) + 1};
    Assert::IsFalse(Game::Decode(bytes, received));
    sent.board.caseXMeters = std::numeric_limits<float>::quiet_NaN();
    Game::Encode(sent, bytes);
    Assert::IsFalse(Game::Decode(bytes, received));
    // And so is a kind of order there is none of.
    sent.board.caseXMeters = 0.0f;
    Game::Encode(sent, bytes);
    Assert::IsTrue(Game::Decode(bytes, received));
    bytes[2] = std::byte{static_cast<unsigned char>(Game::LAST_ORDER_KIND) + 1};
    Assert::IsFalse(Game::Decode(bytes, received));
  }

  TEST_METHOD(APackThatIsOutIsReadWithWhereItCameFrom)
  {
    Game::BoardMessage sent;
    sent.board.stage = Game::OrderStage::Out;
    sent.board.active = {.kind = Game::OrderKind::Recover, .site = 1, .strength = 3, .reward = 300};
    sent.board.caseState = Game::CaseState::Carried;
    std::vector<std::byte> without;
    Game::Encode(sent, without);
    sent.board.packIsOut = true;
    sent.board.packXMeters = 180.5f;
    sent.board.packZMeters = -70.25f;
    std::vector<std::byte> bytes;
    Game::Encode(sent, bytes);
    Assert::AreEqual(without.size() + 8, bytes.size()); // the place is sent only with a pack
    Game::BoardMessage received;
    Assert::IsTrue(Game::Decode(bytes, received));
    Assert::IsTrue(received.board == sent.board);
    for (std::size_t length = 0; length < bytes.size(); ++length)
    {
      Assert::IsFalse(Game::Decode(std::span(bytes).first(length), received));
    }
    // Neither yes nor no.
    without.back() = std::byte{2};
    Assert::IsFalse(Game::Decode(without, received));
    // A place that is no number, in either direction.
    for (float Game::OrderBoard::*const place : {&Game::OrderBoard::packXMeters, &Game::OrderBoard::packZMeters})
    {
      Game::BoardMessage broken = sent;
      broken.board.*place = std::numeric_limits<float>::infinity();
      Game::Encode(broken, bytes);
      Assert::IsFalse(Game::Decode(bytes, received));
    }
    // A pack without a case that calls it: another kind of order, and one that is no longer out.
    Game::BoardMessage clear = sent;
    clear.board.active.kind = Game::OrderKind::Clear;
    Game::Encode(clear, bytes);
    Assert::IsFalse(Game::Decode(bytes, received));
    Game::BoardMessage over = sent;
    over.board.stage = Game::OrderStage::Homeward;
    Game::Encode(over, bytes);
    Assert::IsFalse(Game::Decode(bytes, received));
  }

  TEST_METHOD(LiftingTheCaseAndPuttingItDownSurviveTheWire)
  {
    std::vector<std::byte> bytes;
    Game::HandleCaseMessage received;
    for (const bool lifts : {true, false})
    {
      Game::Encode(Game::HandleCaseMessage{.lifts = lifts}, bytes);
      received.lifts = !lifts;
      Assert::IsTrue(Game::Decode(bytes, received));
      Assert::IsTrue(received.lifts == lifts);
    }
    bytes.back() = std::byte{2};
    Assert::IsFalse(Game::Decode(bytes, received));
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
