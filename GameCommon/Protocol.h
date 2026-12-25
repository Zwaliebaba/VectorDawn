#pragma once

#include <DirectXMath.h>

#include "BodyKind.h"
#include "CombatEvent.h"
#include "Motion.h"
#include "Order.h"
#include "Vitals.h"
#include "Weapon.h"
#include "WorldHash.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace Game
{

// The wire protocol of the MVP (ADR-009). Every message starts with one byte that says what it is.
// Decoding trusts nothing: a message that is cut short, too long, or out of range is refused whole.

inline constexpr std::uint8_t PROTOCOL_VERSION = 16;

enum class MessageKind : std::uint8_t
{
  Hello = 1, // client to server, reliable: the first thing said
  Welcome,   // server to client, reliable: which soldier is yours
  Input,     // client to server, datagram, every tick
  Snapshot,  // server to client, datagram, every tick
  Events,    // server to client, reliable: what happened in a step
  Board,     // server to client, reliable: the offers and the order taken, whenever they change
  TakeOrder, // client to server, reliable: the player asks for an offer at the terminal
  BuyModule, // client to server, reliable: the player asks to buy a module at the terminal
  PressOn,   // client to server, reliable: the player takes the further order, from the field
  Refused,   // server to client, reliable: instead of a welcome, and why
  HandleCase // client to server, reliable: the player lifts the case of its order, or puts it down
};

/// What one tick's input becomes on the wire, and back. The client predicts with what comes back from
/// `Quantized`, not with what it read from the mouse, so that it steps the same input the server will.
[[nodiscard]] MoveInput Quantized(const MoveInput& _input) noexcept;

// The kind, the version and nothing before them: that much of a hello, and all of a refusal, stay as they
// are in every version to come, so that two ends of different versions can still say so (ADR-063). A hello
// of another version is read as far as its version and no further.
struct HelloMessage
{
  std::uint8_t version = PROTOCOL_VERSION;
  WorldHash world = NO_WORLD_HASH; // the files the client's world was read from
};

/// Why a server did not welcome a client.
enum class RefusalReason : std::uint8_t
{
  OtherVersion = 1, // the client's program speaks another version of the protocol
  OtherWorld        // the client's world was read from other files than the server's
};
inline constexpr RefusalReason LAST_REFUSAL_REASON = RefusalReason::OtherWorld;

struct RefusedMessage
{
  RefusalReason reason = RefusalReason::OtherVersion;
  std::uint8_t serverVersion = PROTOCOL_VERSION;
};

struct WelcomeMessage
{
  std::uint8_t version = PROTOCOL_VERSION;
  SoldierId soldier = 0;
  std::uint32_t serverTick = 0;
};

/// The input of one client tick.
struct InputFrame
{
  MoveInput move;
  WeaponKind weapon = WeaponKind::PulseRifle; // one a player carries: an input that names another is refused
  // The moment of the server's fight that the client was drawing the other soldiers at during this tick:
  // a server tick, and how far past it toward the next one, from 0 up to 1 in steps of 1/256. The server
  // tests an instant shot against where its targets were at that moment (ADR-015).
  std::uint32_t viewTick = 0;
  float viewFraction = 0.0f;
  // How far the shot leaves to the side of, and above, where `move` faces, so that it goes to the point
  // under the crosshair of a camera that is not where the weapon is (ADR-017). At most MAX_AIM_OFFSET_RADIANS each.
  float aimYawOffsetRadians = 0.0f;
  float aimPitchOffsetRadians = 0.0f;
};

/// The furthest a shot may leave from where the soldier faces: an eighth of a turn. More than a camera at
/// the shoulder ever needs, and little enough that nobody shoots behind their own back.
inline constexpr float MAX_AIM_OFFSET_RADIANS = 0.785398163f;

/// A datagram can be lost, so each one repeats the last few ticks. `frames[0]` is the input of `clientTick`,
/// `frames[1]` of the tick before, and so on.
inline constexpr std::size_t MAX_INPUT_FRAMES = 4;

struct InputMessage
{
  std::uint32_t clientTick = 0;
  std::uint32_t lastServerTickSeen = 0; // the newest snapshot the client held when it sent this: the server builds the next on it
  std::vector<InputFrame> frames;       // one to MAX_INPUT_FRAMES
};

/// Another soldier as a client needs it to draw one: where, facing where, and how hurt.
struct SoldierView
{
  SoldierId id = 0;
  DirectX::XMFLOAT3 feet{};
  float yawRadians = 0.0f;
  float pitchRadians = 0.0f;
  float shieldPoints = 0.0f;  // sent as whole points, rounded up, so a soldier at 0.2 does not read as broken
  float platingPoints = 0.0f; // likewise, so zero means dead
  WeaponKind weapon = WeaponKind::PulseRifle;
  bool dashing = false;
  BodyKind kind = BodyKind::Soldier;
  // How far a runner is into the wind-up of a blow: 0 while it is not striking, rising to 1 as the blow
  // lands, in steps of 1/256. It is what lets a player see a blow coming and dash away from it.
  float windUp = 0.0f;
  // The server tick these values are of. A snapshot's own tick, except for a body that is far off or
  // that did not fit: such a one is told of less often, and is then still as an earlier tick had it (ADR-059).
  std::uint32_t sampleTick = 0;
};

/// The world at one server tick, for one client: its own body exactly, for prediction to be corrected
/// against, and everyone else roughly, for drawing. It is not written to the wire as it stands here: a
/// `SnapshotEncoder` writes it as what changed since a snapshot the client holds, and a `SnapshotDecoder`
/// puts it together again (ADR-059).
struct SnapshotMessage
{
  std::uint32_t serverTick = 0;
  std::uint32_t lastClientTickApplied = 0; // the newest input of this client that `ownMotion` already includes
  SoldierId ownId = 0;
  MotionState ownMotion;
  Vitals ownVitals;
  // How the fight stands: how many of the garrison of this client's order still stand, and how often the
  // player has fallen.
  std::uint8_t standing = 0;
  std::uint16_t playerDeaths = 0;
  std::vector<SoldierView> others; // everybody the client is told of
};

inline constexpr std::size_t MAX_EVENTS_PER_MESSAGE = 64;

struct EventsMessage
{
  std::uint32_t serverTick = 0;
  std::vector<CombatEvent> events; // at most MAX_EVENTS_PER_MESSAGE
};

/// The board as the server holds it (ADR-037).
struct BoardMessage
{
  OrderBoard board;
};

/// The player asks for one of the offers. The server decides: it checks that the player stands at the
/// terminal, that no order is out, and that the offer still stands as the client saw it.
struct TakeOrderMessage
{
  std::uint8_t offer = 0; // which of the board's offers
  OrderOffer seen;        // what that offer was when it was chosen
};

/// The player asks to buy a module. The server decides: it checks that the player stands at the
/// terminal, does not own the module and has the money.
struct BuyModuleMessage
{
  ModuleKind module = ModuleKind::Overcharge;
};

/// The player presses on: it takes the further order the board offers. The server decides: it checks
/// that the order's site is cleared and that the further order is still the one the client saw.
struct PressOnMessage
{
  OrderOffer seen;
};

/// The player lifts the case of the Recover order that is out, or puts it down (ADR-097). The server decides: it
/// checks that there is such an order and that the player stands at the case, or carries it.
struct HandleCaseMessage
{
  bool lifts = true; // false puts it down
};

/// What kind of message a buffer claims to hold. False for an empty buffer or an unknown kind.
[[nodiscard]] bool PeekKind(std::span<const std::byte> _bytes, MessageKind& _outKind) noexcept;

// Encode replaces the contents of `_outBytes`. A message that holds more than its limit is cut to the limit.
void Encode(const HelloMessage& _message, std::vector<std::byte>& _outBytes);
void Encode(const WelcomeMessage& _message, std::vector<std::byte>& _outBytes);
void Encode(const RefusedMessage& _message, std::vector<std::byte>& _outBytes);
void Encode(const InputMessage& _message, std::vector<std::byte>& _outBytes);
void Encode(const EventsMessage& _message, std::vector<std::byte>& _outBytes);
void Encode(const BoardMessage& _message, std::vector<std::byte>& _outBytes);
void Encode(const TakeOrderMessage& _message, std::vector<std::byte>& _outBytes);
void Encode(const BuyModuleMessage& _message, std::vector<std::byte>& _outBytes);
void Encode(const PressOnMessage& _message, std::vector<std::byte>& _outBytes);
void Encode(const HandleCaseMessage& _message, std::vector<std::byte>& _outBytes);

// Decode returns false, and leaves `_outMessage` in no particular state, unless the buffer is exactly one valid message of that kind.
[[nodiscard]] bool Decode(std::span<const std::byte> _bytes, HelloMessage& _outMessage);
[[nodiscard]] bool Decode(std::span<const std::byte> _bytes, WelcomeMessage& _outMessage);
[[nodiscard]] bool Decode(std::span<const std::byte> _bytes, RefusedMessage& _outMessage);
[[nodiscard]] bool Decode(std::span<const std::byte> _bytes, InputMessage& _outMessage);
[[nodiscard]] bool Decode(std::span<const std::byte> _bytes, EventsMessage& _outMessage);
[[nodiscard]] bool Decode(std::span<const std::byte> _bytes, BoardMessage& _outMessage);
[[nodiscard]] bool Decode(std::span<const std::byte> _bytes, TakeOrderMessage& _outMessage);
[[nodiscard]] bool Decode(std::span<const std::byte> _bytes, BuyModuleMessage& _outMessage);
[[nodiscard]] bool Decode(std::span<const std::byte> _bytes, PressOnMessage& _outMessage);
[[nodiscard]] bool Decode(std::span<const std::byte> _bytes, HandleCaseMessage& _outMessage);

} // namespace Game
