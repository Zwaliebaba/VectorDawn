#include "pch.h"

#include "SnapshotRecord.h"

#include <algorithm>
#include <cmath>

using namespace DirectX;

namespace Game
{

namespace
{

constexpr std::int32_t MOST_PLACE_STEPS = 0x7FFFFF; // 24 bits with their sign: 131 km either way
constexpr float PITCH_STEPS = 127.0f;
constexpr float WIND_UP_STEPS = 256.0f;
constexpr std::uint8_t MARK_WEAPON_BITS = 0x0FU;
constexpr std::uint8_t MARK_KIND_BITS = 0x70U;
constexpr std::uint8_t MARK_KIND_SHIFT = 4;
constexpr std::uint8_t MARK_DASHING_BIT = 0x80U;
constexpr WeaponKind LAST_WEAPON = WeaponKind::Strike;
constexpr std::uint32_t MOST_COUNT_BYTES = 5;

[[nodiscard]] bool IsUsable(float _value) noexcept
{
  return std::isfinite(_value);
}

[[nodiscard]] bool IsUsable(const XMFLOAT3& _value) noexcept
{
  return IsUsable(_value.x) && IsUsable(_value.y) && IsUsable(_value.z);
}

[[nodiscard]] std::int32_t PlaceToWire(float _meters) noexcept
{
  if (!IsUsable(_meters))
  {
    return 0;
  }
  const float steps = std::round(_meters * PLACE_STEPS_PER_METER);
  return static_cast<std::int32_t>(std::clamp(steps, -static_cast<float>(MOST_PLACE_STEPS), static_cast<float>(MOST_PLACE_STEPS)));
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
  return static_cast<std::uint16_t>(static_cast<std::uint32_t>(std::lround(turns * static_cast<float>(YAW_STEPS))) % YAW_STEPS);
}

[[nodiscard]] std::uint8_t PointsToWire(float _points) noexcept
{
  const float clamped = IsUsable(_points) ? std::clamp(_points, 0.0f, 255.0f) : 0.0f;
  return static_cast<std::uint8_t>(std::ceil(clamped));
}

// A number with a sign as one without, the small ones of either sign first: 0, -1, 1, -2, 2.
[[nodiscard]] std::uint32_t Folded(std::int32_t _value) noexcept
{
  return (static_cast<std::uint32_t>(_value) << 1U) ^ static_cast<std::uint32_t>(_value >> 31);
}

[[nodiscard]] std::int32_t Unfolded(std::uint32_t _value) noexcept
{
  return static_cast<std::int32_t>(_value >> 1U) ^ -static_cast<std::int32_t>(_value & 1U);
}

[[nodiscard]] std::size_t CountBytes(std::uint32_t _value) noexcept
{
  std::size_t bytes = 1;
  while (_value >= 0x80U)
  {
    _value >>= 7U;
    ++bytes;
  }
  return bytes;
}

// How far a yaw has turned from another, the short way round: from half a turn back to just under half a turn on.
[[nodiscard]] std::int32_t TurnBetween(std::uint16_t _before, std::uint16_t _now) noexcept
{
  constexpr std::int32_t STEPS = static_cast<std::int32_t>(YAW_STEPS);
  const std::int32_t turn = (static_cast<std::int32_t>(_now) - static_cast<std::int32_t>(_before) + STEPS) % STEPS;
  return turn >= STEPS / 2 ? turn - STEPS : turn;
}

[[nodiscard]] bool IsPlace(std::int32_t _steps) noexcept
{
  return _steps >= -MOST_PLACE_STEPS && _steps <= MOST_PLACE_STEPS;
}

[[nodiscard]] bool AreMarks(std::uint8_t _marks) noexcept
{
  return (_marks & MARK_WEAPON_BITS) <= static_cast<std::uint8_t>(LAST_WEAPON) &&
         ((_marks & MARK_KIND_BITS) >> MARK_KIND_SHIFT) <= static_cast<std::uint8_t>(LAST_BODY_KIND);
}

void WritePlace(Neuron::ByteWriter& _writer, std::int32_t _steps)
{
  const auto bits = static_cast<std::uint32_t>(_steps);
  _writer.WriteU16(static_cast<std::uint16_t>(bits & 0xFFFFU));
  _writer.WriteU8(static_cast<std::uint8_t>((bits >> 16U) & 0xFFU));
}

[[nodiscard]] std::int32_t ReadPlace(Neuron::ByteReader& _reader) noexcept
{
  const std::uint32_t low = _reader.ReadU16();
  const std::uint32_t high = _reader.ReadU8();
  const std::uint32_t bits = low | (high << 16U);
  // The top bit of the three bytes is the sign.
  return static_cast<std::int32_t>(bits ^ 0x800000U) - 0x800000;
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

} // namespace

SnapshotRecord RecordOf(const SoldierView& _view, std::uint32_t _serverTick) noexcept
{
  SnapshotRecord record;
  record.id = _view.id;
  record.x = PlaceToWire(_view.feet.x);
  record.y = PlaceToWire(_view.feet.y);
  record.z = PlaceToWire(_view.feet.z);
  record.yaw = YawToWire(_view.yawRadians);
  const float pitch = IsUsable(_view.pitchRadians) ? std::clamp(_view.pitchRadians, -XM_PIDIV2, XM_PIDIV2) : 0.0f;
  record.pitch = static_cast<std::int8_t>(std::lround(pitch / XM_PIDIV2 * PITCH_STEPS));
  record.shield = PointsToWire(_view.shieldPoints);
  record.plating = PointsToWire(_view.platingPoints);
  record.marks = static_cast<std::uint8_t>((static_cast<std::uint8_t>(_view.weapon) & MARK_WEAPON_BITS) |
                                           ((static_cast<std::uint8_t>(_view.kind) << MARK_KIND_SHIFT) & MARK_KIND_BITS) |
                                           (_view.dashing ? MARK_DASHING_BIT : 0U));
  const float windUp = IsUsable(_view.windUp) ? std::clamp(_view.windUp, 0.0f, 1.0f) : 0.0f;
  record.windUp = static_cast<std::uint8_t>(std::min(std::floor(windUp * WIND_UP_STEPS), WIND_UP_STEPS - 1.0f));
  record.sampleTick = _serverTick;
  return record;
}

SoldierView ViewOf(const SnapshotRecord& _record) noexcept
{
  SoldierView view;
  view.id = _record.id;
  view.feet = {static_cast<float>(_record.x) / PLACE_STEPS_PER_METER, static_cast<float>(_record.y) / PLACE_STEPS_PER_METER,
               static_cast<float>(_record.z) / PLACE_STEPS_PER_METER};
  view.yawRadians = static_cast<float>(_record.yaw) / static_cast<float>(YAW_STEPS) * XM_2PI;
  view.pitchRadians = std::max(static_cast<float>(_record.pitch) / PITCH_STEPS, -1.0f) * XM_PIDIV2;
  view.shieldPoints = static_cast<float>(_record.shield);
  view.platingPoints = static_cast<float>(_record.plating);
  view.weapon = static_cast<WeaponKind>(_record.marks & MARK_WEAPON_BITS);
  view.kind = static_cast<BodyKind>((_record.marks & MARK_KIND_BITS) >> MARK_KIND_SHIFT);
  view.dashing = (_record.marks & MARK_DASHING_BIT) != 0;
  view.windUp = static_cast<float>(_record.windUp) / WIND_UP_STEPS;
  view.sampleTick = _record.sampleTick;
  return view;
}

std::uint8_t ChangedFields(const SnapshotRecord& _before, const SnapshotRecord& _now) noexcept
{
  std::uint8_t fields = 0;
  if (_before.x != _now.x || _before.z != _now.z)
  {
    fields |= SnapshotField::PLACE;
  }
  if (_before.y != _now.y)
  {
    fields |= SnapshotField::HEIGHT;
  }
  if (_before.yaw != _now.yaw)
  {
    fields |= SnapshotField::YAW;
  }
  if (_before.pitch != _now.pitch)
  {
    fields |= SnapshotField::PITCH;
  }
  if (_before.shield != _now.shield || _before.plating != _now.plating)
  {
    fields |= SnapshotField::VITALS;
  }
  if (_before.marks != _now.marks)
  {
    fields |= SnapshotField::MARKS;
  }
  if (_before.windUp != _now.windUp)
  {
    fields |= SnapshotField::WIND_UP;
  }
  return fields;
}

std::size_t ChangeBytes(const SnapshotRecord& _before, const SnapshotRecord& _now, std::uint8_t _fields) noexcept
{
  std::size_t bytes = 0;
  if ((_fields & SnapshotField::PLACE) != 0)
  {
    bytes += CountBytes(Folded(_now.x - _before.x)) + CountBytes(Folded(_now.z - _before.z));
  }
  if ((_fields & SnapshotField::HEIGHT) != 0)
  {
    bytes += CountBytes(Folded(_now.y - _before.y));
  }
  if ((_fields & SnapshotField::YAW) != 0)
  {
    bytes += CountBytes(Folded(TurnBetween(_before.yaw, _now.yaw)));
  }
  bytes += (_fields & SnapshotField::PITCH) != 0 ? 1 : 0;
  bytes += (_fields & SnapshotField::VITALS) != 0 ? 2 : 0;
  bytes += (_fields & SnapshotField::MARKS) != 0 ? 1 : 0;
  bytes += (_fields & SnapshotField::WIND_UP) != 0 ? 1 : 0;
  return bytes;
}

void WriteChange(Neuron::ByteWriter& _writer, const SnapshotRecord& _before, const SnapshotRecord& _now, std::uint8_t _fields)
{
  if ((_fields & SnapshotField::PLACE) != 0)
  {
    WriteCount(_writer, Folded(_now.x - _before.x));
    WriteCount(_writer, Folded(_now.z - _before.z));
  }
  if ((_fields & SnapshotField::HEIGHT) != 0)
  {
    WriteCount(_writer, Folded(_now.y - _before.y));
  }
  if ((_fields & SnapshotField::YAW) != 0)
  {
    WriteCount(_writer, Folded(TurnBetween(_before.yaw, _now.yaw)));
  }
  if ((_fields & SnapshotField::PITCH) != 0)
  {
    _writer.WriteI8(_now.pitch);
  }
  if ((_fields & SnapshotField::VITALS) != 0)
  {
    _writer.WriteU8(_now.shield);
    _writer.WriteU8(_now.plating);
  }
  if ((_fields & SnapshotField::MARKS) != 0)
  {
    _writer.WriteU8(_now.marks);
  }
  if ((_fields & SnapshotField::WIND_UP) != 0)
  {
    _writer.WriteU8(_now.windUp);
  }
}

bool ReadChange(Neuron::ByteReader& _reader, std::uint8_t _fields, SnapshotRecord& _record) noexcept
{
  bool ok = true;
  // A change is at most the whole range of a place: anything larger is not a place moving.
  const auto moved = [&_reader, &ok](std::int32_t _from)
  {
    const std::int32_t by = Unfolded(ReadCount(_reader, ok));
    ok = ok && by >= -2 * MOST_PLACE_STEPS && by <= 2 * MOST_PLACE_STEPS;
    return ok ? _from + by : _from;
  };
  if ((_fields & SnapshotField::PLACE) != 0)
  {
    _record.x = moved(_record.x);
    _record.z = moved(_record.z);
  }
  if ((_fields & SnapshotField::HEIGHT) != 0)
  {
    _record.y = moved(_record.y);
  }
  if ((_fields & SnapshotField::YAW) != 0)
  {
    constexpr std::int32_t STEPS = static_cast<std::int32_t>(YAW_STEPS);
    const std::int32_t turn = Unfolded(ReadCount(_reader, ok));
    ok = ok && turn >= -STEPS / 2 && turn < STEPS / 2;
    if (ok)
    {
      _record.yaw = static_cast<std::uint16_t>((static_cast<std::int32_t>(_record.yaw) + turn + STEPS) % STEPS);
    }
  }
  if ((_fields & SnapshotField::PITCH) != 0)
  {
    _record.pitch = _reader.ReadI8();
  }
  if ((_fields & SnapshotField::VITALS) != 0)
  {
    _record.shield = _reader.ReadU8();
    _record.plating = _reader.ReadU8();
  }
  if ((_fields & SnapshotField::MARKS) != 0)
  {
    _record.marks = _reader.ReadU8();
  }
  if ((_fields & SnapshotField::WIND_UP) != 0)
  {
    _record.windUp = _reader.ReadU8();
  }
  return ok && _reader.Ok() && IsPlace(_record.x) && IsPlace(_record.y) && IsPlace(_record.z) && AreMarks(_record.marks);
}

void WriteWhole(Neuron::ByteWriter& _writer, const SnapshotRecord& _record)
{
  _writer.WriteU16(_record.id);
  WritePlace(_writer, _record.x);
  WritePlace(_writer, _record.y);
  WritePlace(_writer, _record.z);
  _writer.WriteU16(_record.yaw);
  _writer.WriteI8(_record.pitch);
  _writer.WriteU8(_record.shield);
  _writer.WriteU8(_record.plating);
  _writer.WriteU8(_record.marks);
  _writer.WriteU8(_record.windUp);
}

bool ReadWhole(Neuron::ByteReader& _reader, SnapshotRecord& _outRecord) noexcept
{
  _outRecord.id = _reader.ReadU16();
  _outRecord.x = ReadPlace(_reader);
  _outRecord.y = ReadPlace(_reader);
  _outRecord.z = ReadPlace(_reader);
  _outRecord.yaw = _reader.ReadU16();
  _outRecord.pitch = _reader.ReadI8();
  _outRecord.shield = _reader.ReadU8();
  _outRecord.plating = _reader.ReadU8();
  _outRecord.marks = _reader.ReadU8();
  _outRecord.windUp = _reader.ReadU8();
  return _reader.Ok() && _outRecord.id != 0 && IsPlace(_outRecord.x) && IsPlace(_outRecord.y) && IsPlace(_outRecord.z) &&
         _outRecord.yaw < YAW_STEPS && AreMarks(_outRecord.marks);
}

void WriteCount(Neuron::ByteWriter& _writer, std::uint32_t _value)
{
  while (_value >= 0x80U)
  {
    _writer.WriteU8(static_cast<std::uint8_t>((_value & 0x7FU) | 0x80U));
    _value >>= 7U;
  }
  _writer.WriteU8(static_cast<std::uint8_t>(_value));
}

std::uint32_t ReadCount(Neuron::ByteReader& _reader, bool& _outOk) noexcept
{
  std::uint32_t value = 0;
  for (std::uint32_t byte = 0; byte < MOST_COUNT_BYTES; ++byte)
  {
    const std::uint8_t part = _reader.ReadU8();
    // The fifth byte has room for the four bits that are left, and nothing follows it.
    if (byte == MOST_COUNT_BYTES - 1 && part > 0x0FU)
    {
      break;
    }
    value |= static_cast<std::uint32_t>(part & 0x7FU) << (7U * byte);
    if ((part & 0x80U) == 0)
    {
      _outOk = _outOk && _reader.Ok();
      return value;
    }
  }
  _outOk = false;
  return 0;
}

void WriteOwn(Neuron::ByteWriter& _writer, const SnapshotMessage& _snapshot)
{
  // The client's own body goes out exact: prediction is corrected against it, and a rounded value would be a correction every tick.
  const MotionState& motion = _snapshot.ownMotion;
  _writer.WriteU16(_snapshot.ownId);
  WriteFloat3(_writer, motion.feet);
  WriteFloat3(_writer, motion.velocity);
  WriteFloat3(_writer, motion.dashDirection);
  _writer.WriteFloat(motion.energyPoints);
  _writer.WriteU8(motion.dashTicksLeft);
  _writer.WriteU8(motion.buttonsLastTick);
  _writer.WriteU8(motion.grounded ? 1 : 0);
  _writer.WriteU8(static_cast<std::uint8_t>(motion.modules & EVERY_MODULE));
  _writer.WriteU8(motion.carries ? 1 : 0);
  _writer.WriteFloat(_snapshot.ownVitals.shieldPoints);
  _writer.WriteFloat(_snapshot.ownVitals.platingPoints);
  _writer.WriteU32(_snapshot.ownVitals.ticksSinceHit);
  _writer.WriteU16(_snapshot.ownVitals.overchargeTicksLeft);
  _writer.WriteU8(_snapshot.standing);
  _writer.WriteU16(_snapshot.playerDeaths);
}

bool ReadOwn(Neuron::ByteReader& _reader, SnapshotMessage& _outSnapshot) noexcept
{
  MotionState& motion = _outSnapshot.ownMotion;
  _outSnapshot.ownId = _reader.ReadU16();
  motion.feet = ReadFloat3(_reader);
  motion.velocity = ReadFloat3(_reader);
  motion.dashDirection = ReadFloat3(_reader);
  motion.energyPoints = _reader.ReadFloat();
  motion.dashTicksLeft = _reader.ReadU8();
  motion.buttonsLastTick = _reader.ReadU8();
  motion.grounded = _reader.ReadU8() != 0;
  motion.modules = static_cast<ModuleSet>(_reader.ReadU8() & EVERY_MODULE);
  motion.carries = _reader.ReadU8() != 0;
  _outSnapshot.ownVitals.shieldPoints = _reader.ReadFloat();
  _outSnapshot.ownVitals.platingPoints = _reader.ReadFloat();
  _outSnapshot.ownVitals.ticksSinceHit = _reader.ReadU32();
  _outSnapshot.ownVitals.overchargeTicksLeft = _reader.ReadU16();
  _outSnapshot.standing = _reader.ReadU8();
  _outSnapshot.playerDeaths = _reader.ReadU16();
  // A float that came off the wire and is not a number would poison every sum it meets.
  return _reader.Ok() && IsUsable(motion.feet) && IsUsable(motion.velocity) && IsUsable(motion.dashDirection) &&
         IsUsable(motion.energyPoints) && IsUsable(_outSnapshot.ownVitals.shieldPoints) && IsUsable(_outSnapshot.ownVitals.platingPoints);
}

const std::vector<SnapshotRecord>* SnapshotStates::Find(std::uint32_t _serverTick) const noexcept
{
  for (const State& state : m_states)
  {
    if (state.held && state.serverTick == _serverTick)
    {
      return &state.bodies;
    }
  }
  return nullptr;
}

void SnapshotStates::Keep(std::uint32_t _serverTick, std::vector<SnapshotRecord>& _bodies)
{
  // The same tick again takes the place of what was kept for it; otherwise a free place, or the oldest.
  State* place = nullptr;
  for (State& state : m_states)
  {
    if (state.held && state.serverTick == _serverTick)
    {
      place = &state;
      break;
    }
  }
  if (place == nullptr && m_states.size() < KEPT_SNAPSHOT_STATES)
  {
    place = &m_states.emplace_back();
  }
  if (place == nullptr)
  {
    place = &*std::ranges::min_element(m_states, {}, &State::serverTick);
  }
  place->serverTick = _serverTick;
  place->held = true;
  place->bodies.swap(_bodies);
}

} // namespace Game
