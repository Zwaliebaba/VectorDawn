#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

namespace Neuron
{

/// Reads what a `ByteWriter` wrote. The bytes come off the network, so nothing here trusts them: a read
/// past the end gives zero and marks the reader failed, and the caller checks `Ok()` once at the end.
class ByteReader
{
public:
  explicit ByteReader(std::span<const std::byte> _bytes) noexcept
    : m_bytes(_bytes)
  {
  }

  [[nodiscard]] std::uint8_t ReadU8() noexcept
  {
    return Read<std::uint8_t>();
  }
  [[nodiscard]] std::uint16_t ReadU16() noexcept
  {
    return Read<std::uint16_t>();
  }
  [[nodiscard]] std::uint32_t ReadU32() noexcept
  {
    return Read<std::uint32_t>();
  }
  [[nodiscard]] std::int8_t ReadI8() noexcept
  {
    return Read<std::int8_t>();
  }
  [[nodiscard]] std::int16_t ReadI16() noexcept
  {
    return Read<std::int16_t>();
  }
  [[nodiscard]] float ReadFloat() noexcept
  {
    return Read<float>();
  }

  /// True while every read so far was inside the buffer.
  [[nodiscard]] bool Ok() const noexcept
  {
    return !m_failed;
  }

  /// True when every read was inside the buffer and nothing is left over.
  [[nodiscard]] bool OkAndDone() const noexcept
  {
    return !m_failed && m_at == m_bytes.size();
  }

private:
  template <typename T> [[nodiscard]] T Read() noexcept
  {
    T value{};
    if (m_failed || m_bytes.size() - m_at < sizeof(T))
    {
      m_failed = true;
      return value;
    }
    std::memcpy(&value, m_bytes.data() + m_at, sizeof(T));
    m_at += sizeof(T);
    return value;
  }

  std::span<const std::byte> m_bytes;
  std::size_t m_at = 0;
  bool m_failed = false;
};

} // namespace Neuron
