#include "pch.h"

#include "WavFile.h"

#include <cstdint>
#include <cstring>
#include <fstream>
#include <system_error>
#include <vector>

namespace Neuron
{

namespace
{

constexpr std::size_t CHUNK_HEAD_BYTES = 8; // four letters and a length
constexpr std::size_t FORMAT_BYTES = 16;    // what of the format chunk is read
constexpr std::uint16_t FORMAT_WHOLE_NUMBERS = 1;
constexpr std::uint16_t FORMAT_FLOAT = 3;
constexpr float LARGEST_16_BIT = 32768.0f;

// A number as a WAV file writes it: the low byte first.
template <typename T> [[nodiscard]] T ReadAt(std::span<const std::byte> _bytes, std::size_t _at) noexcept
{
  T value{};
  std::memcpy(&value, _bytes.data() + _at, sizeof(T));
  return value;
}

[[nodiscard]] bool IsNamed(std::span<const std::byte> _bytes, std::size_t _at, const char* _letters) noexcept
{
  return std::memcmp(_bytes.data() + _at, _letters, 4) == 0;
}

struct Format
{
  std::uint16_t kind = 0;
  std::uint16_t channels = 0;
  std::uint32_t samplesPerSecond = 0;
  std::uint16_t bitsPerSample = 0;
};

[[nodiscard]] bool IsRead(const Format& _format) noexcept
{
  const bool wholeNumbers = _format.kind == FORMAT_WHOLE_NUMBERS && _format.bitsPerSample == 16;
  const bool floats = _format.kind == FORMAT_FLOAT && _format.bitsPerSample == 32;
  return (wholeNumbers || floats) && (_format.channels == 1 || _format.channels == 2) &&
         _format.samplesPerSecond == SOUND_SAMPLES_PER_SECOND;
}

} // namespace

std::optional<SoundClip> ReadWav(std::span<const std::byte> _bytes)
{
  constexpr std::size_t FILE_HEAD_BYTES = 12; // RIFF, a length, WAVE
  if (_bytes.size() < FILE_HEAD_BYTES || !IsNamed(_bytes, 0, "RIFF") || !IsNamed(_bytes, 8, "WAVE"))
  {
    return std::nullopt;
  }
  std::optional<Format> format;
  std::size_t at = FILE_HEAD_BYTES;
  while (_bytes.size() - at >= CHUNK_HEAD_BYTES)
  {
    const std::size_t length = ReadAt<std::uint32_t>(_bytes, at + 4);
    const std::size_t body = at + CHUNK_HEAD_BYTES;
    if (length > _bytes.size() - body)
    {
      return std::nullopt; // a chunk that says it is longer than the file
    }
    if (IsNamed(_bytes, at, "fmt "))
    {
      if (length < FORMAT_BYTES)
      {
        return std::nullopt;
      }
      format = Format{.kind = ReadAt<std::uint16_t>(_bytes, body),
                      .channels = ReadAt<std::uint16_t>(_bytes, body + 2),
                      .samplesPerSecond = ReadAt<std::uint32_t>(_bytes, body + 4),
                      .bitsPerSample = ReadAt<std::uint16_t>(_bytes, body + 14)};
    }
    else if (IsNamed(_bytes, at, "data"))
    {
      if (!format.has_value() || !IsRead(*format))
      {
        return std::nullopt;
      }
      const std::size_t bytesPerSample = format->bitsPerSample / 8U;
      // Only whole moments: a sample for every channel.
      const std::size_t count = length / bytesPerSample / format->channels * format->channels;
      if (count == 0 || count > MAX_WAV_SAMPLES)
      {
        return std::nullopt;
      }
      SoundClip clip{.samples = std::vector<float>(count), .channels = format->channels};
      if (format->kind == FORMAT_FLOAT)
      {
        std::memcpy(clip.samples.data(), _bytes.data() + body, count * sizeof(float));
      }
      else
      {
        for (std::size_t index = 0; index < count; ++index)
        {
          clip.samples[index] = static_cast<float>(ReadAt<std::int16_t>(_bytes, body + index * 2)) / LARGEST_16_BIT;
        }
      }
      return clip;
    }
    // A chunk of odd length is followed by one byte that belongs to nothing.
    const std::size_t step = length + (length & 1U);
    if (step > _bytes.size() - body)
    {
      return std::nullopt;
    }
    at = body + step;
  }
  return std::nullopt;
}

std::optional<SoundClip> LoadWav(const std::filesystem::path& _path)
{
  std::error_code problem;
  const std::uintmax_t size = std::filesystem::file_size(_path, problem);
  if (problem || size == 0 || size > MAX_WAV_SAMPLES * sizeof(float))
  {
    return std::nullopt;
  }
  std::ifstream file(_path, std::ios::binary);
  std::vector<std::byte> bytes(static_cast<std::size_t>(size));
  if (!file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size())))
  {
    return std::nullopt;
  }
  return ReadWav(bytes);
}

} // namespace Neuron
