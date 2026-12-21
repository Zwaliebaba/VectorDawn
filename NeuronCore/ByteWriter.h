#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace Neuron
{

/// Appends fixed-size values to a byte buffer, little-endian. Both platforms this tree builds for are
/// little-endian, so a value is written as it lies in memory (ADR-009).
class ByteWriter
{
public:
  explicit ByteWriter(std::vector<std::byte>& _outBytes) noexcept
    : m_bytes(_outBytes)
  {
  }

  void WriteU8(std::uint8_t _value)
  {
    Append(&_value, sizeof(_value));
  }
  void WriteU16(std::uint16_t _value)
  {
    Append(&_value, sizeof(_value));
  }
  void WriteU32(std::uint32_t _value)
  {
    Append(&_value, sizeof(_value));
  }
  void WriteI8(std::int8_t _value)
  {
    Append(&_value, sizeof(_value));
  }
  void WriteI16(std::int16_t _value)
  {
    Append(&_value, sizeof(_value));
  }
  void WriteFloat(float _value)
  {
    Append(&_value, sizeof(_value));
  }

private:
  void Append(const void* _value, std::size_t _count)
  {
    const std::size_t at = m_bytes.size();
    m_bytes.resize(at + _count);
    std::memcpy(m_bytes.data() + at, _value, _count);
  }

  std::vector<std::byte>& m_bytes;
};

} // namespace Neuron
