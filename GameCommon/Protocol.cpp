#include "pch.h"

#include "Protocol.h"

#include "ByteReader.h"
#include "ByteWriter.h"

#include <algorithm>
#include <cmath>

using namespace DirectX;

namespace Game
{

namespace
{

constexpr float AXIS_STEPS = 127.0f;
constexpr float YAW_STEPS = 65536.0f;
constexpr float PITCH_STEPS = 32767.0f;
constexpr float FRACTION_STEPS = 256.0f;
constexpr std::uint8_t KNOWN_BUTTONS =
  static_cast<std::uint8_t>(Button::SPRINT | Button::JUMP | Button::DASH | Button::FIRE | Button::JET | Button::OVERCHARGE);

// A float that came off the wire and is not a number would poison every sum it meets.
[[nodiscard]] bool IsUsable(float _value) noexcept
{
  return std::isfinite(_value);
}

[[nodiscard]] bool IsUsable(const XMFLOAT3& _value) noexcept
{
  const XMVECTOR value = XMLoadFloat3(&_value);
  return !XMVector3IsNaN(value) && !XMVector3IsInfinite(value);
}

[[nodiscard]] std::int8_t AxisToWire(float _axis) noexcept
{
  const float clamped = IsUsable(_axis) ? std::clamp(_axis, -1.0f, 1.0f) : 0.0f;
  return static_cast<std::int8_t>(std::lround(clamped * AXIS_STEPS));
}

[[nodiscard]] float AxisFromWire(std::int8_t _wire) noexcept
{
  return std::max(static_cast<float>(_wire) / AXIS_STEPS, -1.0f);
}

[[nodiscard]] std::uint16_t YawToWire(float _yawRadians) noexcept
{
  if (!IsUsable(_yawRadians))
  {
    return 0;
  }
  float turns = std::fmod(_yawRadians, XM_2PI) / XM_2PI;
  if (turns < 0.0f)
  {
    turns += 1.0f;
  }
  return static_cast<std::uint16_t>(static_cast<std::uint32_t>(std::lround(turns * YAW_STEPS)) & 0xFFFFU);
}

[[nodiscard]] float YawFromWire(std::uint16_t _wire) noexcept
{
  return static_cast<float>(_wire) / YAW_STEPS * XM_2PI;
}

[[nodiscard]] std::int16_t PitchToWire(float _pitchRadians) noexcept
{
  const float clamped = IsUsable(_pitchRadians) ? std::clamp(_pitchRadians, -XM_PIDIV2, XM_PIDIV2) : 0.0f;
  return static_cast<std::int16_t>(std::lround(clamped / XM_PIDIV2 * PITCH_STEPS));
}

[[nodiscard]] float PitchFromWire(std::int16_t _wire) noexcept
{
  return std::max(static_cast<float>(_wire) / PITCH_STEPS, -1.0f) * XM_PIDIV2;
}

[[nodiscard]] std::uint8_t FractionToWire(float _fraction) noexcept
{
  const float clamped = IsUsable(_fraction) ? std::clamp(_fraction, 0.0f, 1.0f) : 0.0f;
  return static_cast<std::uint8_t>(std::min(std::floor(clamped * FRACTION_STEPS), FRACTION_STEPS - 1.0f));
}

[[nodiscard]] float FractionFromWire(std::uint8_t _wire) noexcept
{
  return static_cast<float>(_wire) / FRACTION_STEPS;
}

[[nodiscard]] std::int16_t AimOffsetToWire(float _offsetRadians) noexcept
{
  const float clamped = IsUsable(_offsetRadians) ? std::clamp(_offsetRadians, -MAX_AIM_OFFSET_RADIANS, MAX_AIM_OFFSET_RADIANS) : 0.0f;
  return static_cast<std::int16_t>(std::lround(clamped / MAX_AIM_OFFSET_RADIANS * PITCH_STEPS));
}

[[nodiscard]] float AimOffsetFromWire(std::int16_t _wire) noexcept
{
  return std::max(static_cast<float>(_wire) / PITCH_STEPS, -1.0f) * MAX_AIM_OFFSET_RADIANS;
}

[[nodiscard]] std::uint8_t PointsToWire(float _points) noexcept
{
  const float clamped = IsUsable(_points) ? std::clamp(_points, 0.0f, 255.0f) : 0.0f;
  return static_cast<std::uint8_t>(std::ceil(clamped));
}

void WriteFloat3(Neuron::ByteWriter& _writer, const XMFLOAT3& _value)
{
  _writer.WriteFloat(_value.x);
  _writer.WriteFloat(_value.y);
  _writer.WriteFloat(_value.z);
}

[[nodiscard]] XMFLOAT3 ReadFloat3(Neuron::ByteReader& _reader) noexcept
{
  const float x = _reader.ReadFloat();
  const float y = _reader.ReadFloat();
  const float z = _reader.ReadFloat();
  return {x, y, z};
}

void WriteMove(Neuron::ByteWriter& _writer, const MoveInput& _move)
{
  _writer.WriteI8(AxisToWire(_move.forward));
  _writer.WriteI8(AxisToWire(_move.right));
  _writer.WriteU16(YawToWire(_move.yawRadians));
  _writer.WriteI16(PitchToWire(_move.pitchRadians));
  _writer.WriteU8(static_cast<std::uint8_t>(_move.buttons & KNOWN_BUTTONS));
}

void WriteOffer(Neuron::ByteWriter& _writer, const OrderOffer& _offer)
{
  _writer.WriteU8(static_cast<std::uint8_t>(_offer.kind));
  _writer.WriteU8(_offer.site);
  _writer.WriteU8(_offer.strength);
  _writer.WriteU16(_offer.reward);
}

// False for an offer no server makes. Which sites there are is the arena's to say, not the wire's.
[[nodiscard]] bool ReadOffer(Neuron::ByteReader& _reader, OrderOffer& _outOffer) noexcept
{
  const std::uint8_t kind = _reader.ReadU8();
  _outOffer.kind = static_cast<OrderKind>(kind);
  _outOffer.site = _reader.ReadU8();
  _outOffer.strength = _reader.ReadU8();
  _outOffer.reward = _reader.ReadU16();
  return kind <= static_cast<std::uint8_t>(OrderKind::Clear) && _outOffer.strength >= WEAKEST_ORDER_STRENGTH &&
         _outOffer.strength <= STRONGEST_ORDER_STRENGTH;
}

[[nodiscard]] MoveInput ReadMove(Neuron::ByteReader& _reader) noexcept
{
  MoveInput move;
  move.forward = AxisFromWire(_reader.ReadI8());
  move.right = AxisFromWire(_reader.ReadI8());
  move.yawRadians = YawFromWire(_reader.ReadU16());
  move.pitchRadians = PitchFromWire(_reader.ReadI16());
  move.buttons = static_cast<std::uint8_t>(_reader.ReadU8() & KNOWN_BUTTONS);
  return move;
}

// The last weapon a player may ask for, and the last one the server may tell of.
constexpr WeaponKind LAST_PLAYER_WEAPON = WeaponKind::Autorifle;
constexpr WeaponKind LAST_WEAPON = WeaponKind::Strike;

// What one byte of a soldier's view holds: its weapon, its kind, and whether it is dashing.
// What one byte of an event says besides its kind.
constexpr std::uint8_t EVENT_TO_HEAD = 0x01U;
constexpr std::uint8_t EVENT_ON_SHIELD = 0x02U;
constexpr std::uint8_t VIEW_WEAPON_BITS = 0x0FU;
constexpr std::uint8_t VIEW_KIND_BITS = 0x70U;
constexpr std::uint8_t VIEW_KIND_SHIFT = 4;
constexpr std::uint8_t VIEW_DASHING_BIT = 0x80U;

[[nodiscard]] bool ReadWeapon(Neuron::ByteReader& _reader, WeaponKind _last, WeaponKind& _outWeapon) noexcept
{
  const std::uint8_t wire = _reader.ReadU8();
  _outWeapon = static_cast<WeaponKind>(wire);
  return wire <= static_cast<std::uint8_t>(_last);
}

[[nodiscard]] Neuron::ByteWriter Begin(std::vector<std::byte>& _outBytes, MessageKind _kind)
{
  _outBytes.clear();
  Neuron::ByteWriter writer(_outBytes);
  writer.WriteU8(static_cast<std::uint8_t>(_kind));
  return writer;
}

[[nodiscard]] bool IsKind(Neuron::ByteReader& _reader, MessageKind _kind) noexcept
{
  return _reader.ReadU8() == static_cast<std::uint8_t>(_kind) && _reader.Ok();
}

} // namespace

MoveInput Quantized(const MoveInput& _input) noexcept
{
  MoveInput quantized;
  quantized.forward = AxisFromWire(AxisToWire(_input.forward));
  quantized.right = AxisFromWire(AxisToWire(_input.right));
  quantized.yawRadians = YawFromWire(YawToWire(_input.yawRadians));
  quantized.pitchRadians = PitchFromWire(PitchToWire(_input.pitchRadians));
  quantized.buttons = static_cast<std::uint8_t>(_input.buttons & KNOWN_BUTTONS);
  return quantized;
}

bool PeekKind(std::span<const std::byte> _bytes, MessageKind& _outKind) noexcept
{
  if (_bytes.empty())
  {
    return false;
  }
  const auto wire = static_cast<std::uint8_t>(_bytes.front());
  _outKind = static_cast<MessageKind>(wire);
  return wire >= static_cast<std::uint8_t>(MessageKind::Hello) && wire <= static_cast<std::uint8_t>(MessageKind::PressOn);
}

void Encode(const HelloMessage& _message, std::vector<std::byte>& _outBytes)
{
  Neuron::ByteWriter writer = Begin(_outBytes, MessageKind::Hello);
  writer.WriteU8(_message.version);
}

bool Decode(std::span<const std::byte> _bytes, HelloMessage& _outMessage)
{
  Neuron::ByteReader reader(_bytes);
  if (!IsKind(reader, MessageKind::Hello))
  {
    return false;
  }
  _outMessage.version = reader.ReadU8();
  return reader.OkAndDone();
}

void Encode(const WelcomeMessage& _message, std::vector<std::byte>& _outBytes)
{
  Neuron::ByteWriter writer = Begin(_outBytes, MessageKind::Welcome);
  writer.WriteU8(_message.version);
  writer.WriteU16(_message.soldier);
  writer.WriteU32(_message.serverTick);
}

bool Decode(std::span<const std::byte> _bytes, WelcomeMessage& _outMessage)
{
  Neuron::ByteReader reader(_bytes);
  if (!IsKind(reader, MessageKind::Welcome))
  {
    return false;
  }
  _outMessage.version = reader.ReadU8();
  _outMessage.soldier = reader.ReadU16();
  _outMessage.serverTick = reader.ReadU32();
  return reader.OkAndDone();
}

void Encode(const InputMessage& _message, std::vector<std::byte>& _outBytes)
{
  Neuron::ByteWriter writer = Begin(_outBytes, MessageKind::Input);
  const std::size_t count = std::min(_message.frames.size(), MAX_INPUT_FRAMES);
  writer.WriteU32(_message.clientTick);
  writer.WriteU32(_message.lastServerTickSeen);
  writer.WriteU8(static_cast<std::uint8_t>(count));
  for (std::size_t index = 0; index < count; ++index)
  {
    WriteMove(writer, _message.frames[index].move);
    writer.WriteU8(static_cast<std::uint8_t>(_message.frames[index].weapon));
    writer.WriteU32(_message.frames[index].viewTick);
    writer.WriteU8(FractionToWire(_message.frames[index].viewFraction));
    writer.WriteI16(AimOffsetToWire(_message.frames[index].aimYawOffsetRadians));
    writer.WriteI16(AimOffsetToWire(_message.frames[index].aimPitchOffsetRadians));
  }
}

bool Decode(std::span<const std::byte> _bytes, InputMessage& _outMessage)
{
  Neuron::ByteReader reader(_bytes);
  if (!IsKind(reader, MessageKind::Input))
  {
    return false;
  }
  _outMessage.clientTick = reader.ReadU32();
  _outMessage.lastServerTickSeen = reader.ReadU32();
  const std::size_t count = reader.ReadU8();
  if (!reader.Ok() || count == 0 || count > MAX_INPUT_FRAMES)
  {
    return false;
  }
  _outMessage.frames.clear();
  for (std::size_t index = 0; index < count; ++index)
  {
    InputFrame frame;
    frame.move = ReadMove(reader);
    if (!ReadWeapon(reader, LAST_PLAYER_WEAPON, frame.weapon))
    {
      return false;
    }
    frame.viewTick = reader.ReadU32();
    frame.viewFraction = FractionFromWire(reader.ReadU8());
    frame.aimYawOffsetRadians = AimOffsetFromWire(reader.ReadI16());
    frame.aimPitchOffsetRadians = AimOffsetFromWire(reader.ReadI16());
    _outMessage.frames.push_back(frame);
  }
  return reader.OkAndDone();
}

void Encode(const SnapshotMessage& _message, std::vector<std::byte>& _outBytes)
{
  Neuron::ByteWriter writer = Begin(_outBytes, MessageKind::Snapshot);
  const std::size_t count = std::min(_message.others.size(), MAX_SNAPSHOT_SOLDIERS);
  writer.WriteU32(_message.serverTick);
  writer.WriteU32(_message.lastClientTickApplied);
  writer.WriteU16(_message.ownId);

  // The client's own body goes out exact: prediction is corrected against it, and a rounded value would be a correction every tick.
  const MotionState& motion = _message.ownMotion;
  WriteFloat3(writer, motion.feet);
  WriteFloat3(writer, motion.velocity);
  WriteFloat3(writer, motion.dashDirection);
  writer.WriteFloat(motion.energyPoints);
  writer.WriteU8(motion.dashTicksLeft);
  writer.WriteU8(motion.buttonsLastTick);
  writer.WriteU8(motion.grounded ? 1 : 0);
  writer.WriteU8(static_cast<std::uint8_t>(motion.modules & EVERY_MODULE));
  writer.WriteFloat(_message.ownVitals.shieldPoints);
  writer.WriteFloat(_message.ownVitals.platingPoints);
  writer.WriteU32(_message.ownVitals.ticksSinceHit);
  writer.WriteU16(_message.ownVitals.overchargeTicksLeft);
  writer.WriteU8(_message.standing);
  writer.WriteU16(_message.playerDeaths);

  writer.WriteU8(static_cast<std::uint8_t>(count));
  for (std::size_t index = 0; index < count; ++index)
  {
    const SoldierView& view = _message.others[index];
    writer.WriteU16(view.id);
    WriteFloat3(writer, view.feet);
    writer.WriteU16(YawToWire(view.yawRadians));
    writer.WriteI16(PitchToWire(view.pitchRadians));
    writer.WriteU8(PointsToWire(view.shieldPoints));
    writer.WriteU8(PointsToWire(view.platingPoints));
    writer.WriteU8(static_cast<std::uint8_t>((static_cast<std::uint8_t>(view.weapon) & VIEW_WEAPON_BITS) |
                                             ((static_cast<std::uint8_t>(view.kind) << VIEW_KIND_SHIFT) & VIEW_KIND_BITS) |
                                             (view.dashing ? VIEW_DASHING_BIT : 0U)));
    writer.WriteU8(FractionToWire(view.windUp));
  }
}

bool Decode(std::span<const std::byte> _bytes, SnapshotMessage& _outMessage)
{
  Neuron::ByteReader reader(_bytes);
  if (!IsKind(reader, MessageKind::Snapshot))
  {
    return false;
  }
  _outMessage.serverTick = reader.ReadU32();
  _outMessage.lastClientTickApplied = reader.ReadU32();
  _outMessage.ownId = reader.ReadU16();

  MotionState& motion = _outMessage.ownMotion;
  motion.feet = ReadFloat3(reader);
  motion.velocity = ReadFloat3(reader);
  motion.dashDirection = ReadFloat3(reader);
  motion.energyPoints = reader.ReadFloat();
  motion.dashTicksLeft = reader.ReadU8();
  motion.buttonsLastTick = reader.ReadU8();
  motion.grounded = reader.ReadU8() != 0;
  motion.modules = static_cast<ModuleSet>(reader.ReadU8() & EVERY_MODULE);
  _outMessage.ownVitals.shieldPoints = reader.ReadFloat();
  _outMessage.ownVitals.platingPoints = reader.ReadFloat();
  _outMessage.ownVitals.ticksSinceHit = reader.ReadU32();
  _outMessage.ownVitals.overchargeTicksLeft = reader.ReadU16();
  _outMessage.standing = reader.ReadU8();
  _outMessage.playerDeaths = reader.ReadU16();
  if (!IsUsable(motion.feet) || !IsUsable(motion.velocity) || !IsUsable(motion.dashDirection) || !IsUsable(motion.energyPoints) ||
      !IsUsable(_outMessage.ownVitals.shieldPoints) || !IsUsable(_outMessage.ownVitals.platingPoints))
  {
    return false;
  }

  const std::size_t count = reader.ReadU8();
  if (!reader.Ok() || count > MAX_SNAPSHOT_SOLDIERS)
  {
    return false;
  }
  _outMessage.others.clear();
  for (std::size_t index = 0; index < count; ++index)
  {
    SoldierView view;
    view.id = reader.ReadU16();
    view.feet = ReadFloat3(reader);
    view.yawRadians = YawFromWire(reader.ReadU16());
    view.pitchRadians = PitchFromWire(reader.ReadI16());
    view.shieldPoints = static_cast<float>(reader.ReadU8());
    view.platingPoints = static_cast<float>(reader.ReadU8());
    const std::uint8_t packed = reader.ReadU8();
    const auto weapon = static_cast<std::uint8_t>(packed & VIEW_WEAPON_BITS);
    const auto kind = static_cast<std::uint8_t>((packed & VIEW_KIND_BITS) >> VIEW_KIND_SHIFT);
    view.weapon = static_cast<WeaponKind>(weapon);
    view.kind = static_cast<BodyKind>(kind);
    view.dashing = (packed & VIEW_DASHING_BIT) != 0;
    view.windUp = FractionFromWire(reader.ReadU8());
    if (!IsUsable(view.feet) || weapon > static_cast<std::uint8_t>(LAST_WEAPON) || kind > static_cast<std::uint8_t>(LAST_BODY_KIND))
    {
      return false;
    }
    _outMessage.others.push_back(view);
  }
  return reader.OkAndDone();
}

void Encode(const EventsMessage& _message, std::vector<std::byte>& _outBytes)
{
  Neuron::ByteWriter writer = Begin(_outBytes, MessageKind::Events);
  const std::size_t count = std::min(_message.events.size(), MAX_EVENTS_PER_MESSAGE);
  writer.WriteU32(_message.serverTick);
  writer.WriteU8(static_cast<std::uint8_t>(count));
  for (std::size_t index = 0; index < count; ++index)
  {
    const CombatEvent& event = _message.events[index];
    writer.WriteU8(static_cast<std::uint8_t>(event.kind));
    writer.WriteU16(event.source);
    writer.WriteU16(event.target);
    writer.WriteU8(static_cast<std::uint8_t>(event.weapon));
    WriteFloat3(writer, event.position);
    WriteFloat3(writer, event.direction);
    writer.WriteU8(static_cast<std::uint8_t>((event.toHead ? EVENT_TO_HEAD : 0U) | (event.onShield ? EVENT_ON_SHIELD : 0U)));
  }
}

bool Decode(std::span<const std::byte> _bytes, EventsMessage& _outMessage)
{
  Neuron::ByteReader reader(_bytes);
  if (!IsKind(reader, MessageKind::Events))
  {
    return false;
  }
  _outMessage.serverTick = reader.ReadU32();
  const std::size_t count = reader.ReadU8();
  if (!reader.Ok() || count > MAX_EVENTS_PER_MESSAGE)
  {
    return false;
  }
  _outMessage.events.clear();
  for (std::size_t index = 0; index < count; ++index)
  {
    CombatEvent event;
    const std::uint8_t kind = reader.ReadU8();
    event.kind = static_cast<CombatEventKind>(kind);
    event.source = reader.ReadU16();
    event.target = reader.ReadU16();
    const bool weaponKnown = ReadWeapon(reader, LAST_WEAPON, event.weapon);
    event.position = ReadFloat3(reader);
    event.direction = ReadFloat3(reader);
    const std::uint8_t marks = reader.ReadU8();
    event.toHead = (marks & EVENT_TO_HEAD) != 0;
    event.onShield = (marks & EVENT_ON_SHIELD) != 0;
    if (kind > static_cast<std::uint8_t>(CombatEventKind::Killed) || !weaponKnown || marks > (EVENT_TO_HEAD | EVENT_ON_SHIELD) ||
        !IsUsable(event.position) || !IsUsable(event.direction))
    {
      return false;
    }
    _outMessage.events.push_back(event);
  }
  return reader.OkAndDone();
}

void Encode(const BoardMessage& _message, std::vector<std::byte>& _outBytes)
{
  Neuron::ByteWriter writer = Begin(_outBytes, MessageKind::Board);
  const OrderBoard& board = _message.board;
  const std::size_t count = std::min<std::size_t>(board.offerCount, BOARD_OFFERS);
  writer.WriteU8(static_cast<std::uint8_t>(count));
  for (std::size_t index = 0; index < count; ++index)
  {
    WriteOffer(writer, board.offers[index]);
  }
  writer.WriteU8(static_cast<std::uint8_t>(board.stage));
  if (board.stage != OrderStage::None)
  {
    WriteOffer(writer, board.active);
  }
  writer.WriteU8(static_cast<std::uint8_t>(board.lastEnding));
  writer.WriteU16(board.completed);
  writer.WriteU16(board.failed);
  writer.WriteU32(board.money);
  writer.WriteU16(board.lastPay);
  writer.WriteU8(static_cast<std::uint8_t>(board.modules & EVERY_MODULE));
  writer.WriteU8(board.hasFurther ? 1 : 0);
  if (board.hasFurther)
  {
    WriteOffer(writer, board.further);
  }
  writer.WriteU16(board.carried);
  writer.WriteU16(board.pressOffers);
  writer.WriteU16(board.pressesTaken);
}

bool Decode(std::span<const std::byte> _bytes, BoardMessage& _outMessage)
{
  Neuron::ByteReader reader(_bytes);
  if (!IsKind(reader, MessageKind::Board))
  {
    return false;
  }
  OrderBoard board;
  const std::size_t count = reader.ReadU8();
  if (!reader.Ok() || count > BOARD_OFFERS)
  {
    return false;
  }
  board.offerCount = static_cast<std::uint8_t>(count);
  for (std::size_t index = 0; index < count; ++index)
  {
    if (!ReadOffer(reader, board.offers[index]))
    {
      return false;
    }
  }
  const std::uint8_t stage = reader.ReadU8();
  if (!reader.Ok() || stage > static_cast<std::uint8_t>(OrderStage::Homeward))
  {
    return false;
  }
  board.stage = static_cast<OrderStage>(stage);
  if (board.stage != OrderStage::None && !ReadOffer(reader, board.active))
  {
    return false;
  }
  const std::uint8_t ending = reader.ReadU8();
  board.lastEnding = static_cast<OrderEnding>(ending);
  board.completed = reader.ReadU16();
  board.failed = reader.ReadU16();
  board.money = reader.ReadU32();
  board.lastPay = reader.ReadU16();
  board.modules = static_cast<ModuleSet>(reader.ReadU8() & EVERY_MODULE);
  const std::uint8_t hasFurther = reader.ReadU8();
  board.hasFurther = hasFurther == 1;
  if (!reader.Ok() || hasFurther > 1 || (board.hasFurther && !ReadOffer(reader, board.further)))
  {
    return false;
  }
  board.carried = reader.ReadU16();
  board.pressOffers = reader.ReadU16();
  board.pressesTaken = reader.ReadU16();
  if (ending > static_cast<std::uint8_t>(OrderEnding::Failed) || !reader.OkAndDone())
  {
    return false;
  }
  _outMessage.board = board;
  return true;
}

void Encode(const TakeOrderMessage& _message, std::vector<std::byte>& _outBytes)
{
  Neuron::ByteWriter writer = Begin(_outBytes, MessageKind::TakeOrder);
  writer.WriteU8(_message.offer);
  WriteOffer(writer, _message.seen);
}

bool Decode(std::span<const std::byte> _bytes, TakeOrderMessage& _outMessage)
{
  Neuron::ByteReader reader(_bytes);
  if (!IsKind(reader, MessageKind::TakeOrder))
  {
    return false;
  }
  _outMessage.offer = reader.ReadU8();
  const bool offerKnown = ReadOffer(reader, _outMessage.seen);
  return offerKnown && _outMessage.offer < BOARD_OFFERS && reader.OkAndDone();
}

void Encode(const BuyModuleMessage& _message, std::vector<std::byte>& _outBytes)
{
  Neuron::ByteWriter writer = Begin(_outBytes, MessageKind::BuyModule);
  writer.WriteU8(static_cast<std::uint8_t>(_message.module));
}

bool Decode(std::span<const std::byte> _bytes, BuyModuleMessage& _outMessage)
{
  Neuron::ByteReader reader(_bytes);
  if (!IsKind(reader, MessageKind::BuyModule))
  {
    return false;
  }
  const std::uint8_t module = reader.ReadU8();
  _outMessage.module = static_cast<ModuleKind>(module);
  return module <= static_cast<std::uint8_t>(ModuleKind::JumpJet) && reader.OkAndDone();
}

void Encode(const PressOnMessage& _message, std::vector<std::byte>& _outBytes)
{
  Neuron::ByteWriter writer = Begin(_outBytes, MessageKind::PressOn);
  WriteOffer(writer, _message.seen);
}

bool Decode(std::span<const std::byte> _bytes, PressOnMessage& _outMessage)
{
  Neuron::ByteReader reader(_bytes);
  if (!IsKind(reader, MessageKind::PressOn))
  {
    return false;
  }
  const bool offerKnown = ReadOffer(reader, _outMessage.seen);
  return offerKnown && reader.OkAndDone();
}

} // namespace Game
