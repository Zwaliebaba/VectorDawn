#include "pch.h"

#include "WavFile.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <optional>
#include <span>
#include <utility>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace NeuronClientTests
{

namespace
{

template <typename T> void Put(std::vector<std::byte>& _bytes, T _value)
{
  const std::size_t at = _bytes.size();
  _bytes.resize(at + sizeof(T));
  std::memcpy(_bytes.data() + at, &_value, sizeof(T));
}

void PutLetters(std::vector<std::byte>& _bytes, const char* _letters)
{
  for (std::size_t index = 0; index < 4; ++index)
  {
    _bytes.push_back(static_cast<std::byte>(_letters[index]));
  }
}

struct Shape
{
  std::uint16_t kind = 1;
  std::uint16_t channels = 1;
  std::uint32_t samplesPerSecond = Neuron::SOUND_SAMPLES_PER_SECOND;
  std::uint16_t bitsPerSample = 16;
  bool noteBeforeData = false; // a chunk of odd length that a reader has to step over
};

void PutHead(std::vector<std::byte>& _bytes, const Shape& _shape)
{
  PutLetters(_bytes, "RIFF");
  Put<std::uint32_t>(_bytes, 0); // readers do not need it
  PutLetters(_bytes, "WAVE");
  PutLetters(_bytes, "fmt ");
  Put<std::uint32_t>(_bytes, 16);
  Put<std::uint16_t>(_bytes, _shape.kind);
  Put<std::uint16_t>(_bytes, _shape.channels);
  Put<std::uint32_t>(_bytes, _shape.samplesPerSecond);
  Put<std::uint32_t>(_bytes, _shape.samplesPerSecond * _shape.channels * _shape.bitsPerSample / 8U);
  Put<std::uint16_t>(_bytes, static_cast<std::uint16_t>(_shape.channels * _shape.bitsPerSample / 8U));
  Put<std::uint16_t>(_bytes, _shape.bitsPerSample);
  if (_shape.noteBeforeData)
  {
    PutLetters(_bytes, "LIST");
    Put<std::uint32_t>(_bytes, 3);
    Put<std::uint32_t>(_bytes, 0); // three bytes and the one that belongs to nothing
  }
  PutLetters(_bytes, "data");
}

[[nodiscard]] std::vector<std::byte> WavOf(const Shape& _shape, std::initializer_list<std::int16_t> _samples)
{
  std::vector<std::byte> bytes;
  PutHead(bytes, _shape);
  Put<std::uint32_t>(bytes, static_cast<std::uint32_t>(_samples.size() * 2));
  for (const std::int16_t sample : _samples)
  {
    Put(bytes, sample);
  }
  return bytes;
}

// The clip in bytes that have to be a WAV file. The test fails here when they are not.
[[nodiscard]] Neuron::SoundClip ClipIn(const std::vector<std::byte>& _bytes)
{
  std::optional<Neuron::SoundClip> clip = Neuron::ReadWav(_bytes);
  Assert::IsTrue(clip.has_value());
  return std::move(clip).value_or(Neuron::SoundClip{});
}

} // namespace

TEST_CLASS(WavFileTests)
{
public:
  TEST_METHOD(SixteenBitSamplesComeOutFromMinusOneToOne)
  {
    const Neuron::SoundClip clip = ClipIn(WavOf({}, {0, 16384, -32768, 32767}));
    Assert::IsTrue(clip.channels == 1 && clip.samples.size() == 4);
    Assert::AreEqual(0.0f, clip.samples[0]);
    Assert::AreEqual(0.5f, clip.samples[1]);
    Assert::AreEqual(-1.0f, clip.samples[2]);
    Assert::IsTrue(clip.samples[3] < 1.0f && clip.samples[3] > 0.9999f);
  }

  TEST_METHOD(TwoChannelsStayTwoWithTheLeftFirst)
  {
    const Neuron::SoundClip clip = ClipIn(WavOf({.channels = 2}, {16384, -16384, 8192, -8192}));
    Assert::IsTrue(clip.channels == 2 && clip.samples.size() == 4);
    Assert::AreEqual(0.5f, clip.samples[0]);
    Assert::AreEqual(-0.5f, clip.samples[1]);
  }

  TEST_METHOD(HalfAMomentAtTheEndIsLeftOut)
  {
    const Neuron::SoundClip clip = ClipIn(WavOf({.channels = 2}, {1, 2, 3}));
    Assert::IsTrue(clip.samples.size() == 2);
  }

  TEST_METHOD(FloatSamplesAreTakenAsTheyAre)
  {
    std::vector<std::byte> bytes;
    PutHead(bytes, {.kind = 3, .bitsPerSample = 32});
    Put<std::uint32_t>(bytes, 8);
    Put(bytes, 0.25f);
    Put(bytes, -0.75f);
    const Neuron::SoundClip clip = ClipIn(bytes);
    Assert::IsTrue(clip.samples.size() == 2);
    Assert::AreEqual(0.25f, clip.samples[0]);
    Assert::AreEqual(-0.75f, clip.samples[1]);
  }

  TEST_METHOD(AChunkBeforeTheSamplesIsSteppedOver)
  {
    const Neuron::SoundClip clip = ClipIn(WavOf({.noteBeforeData = true}, {16384, 0}));
    Assert::IsTrue(clip.samples.size() == 2);
    Assert::AreEqual(0.5f, clip.samples[0]);
  }

  TEST_METHOD(AnotherRateDepthOrChannelCountIsRefused)
  {
    Assert::IsFalse(Neuron::ReadWav(WavOf({.samplesPerSecond = 44100}, {1, 2})).has_value());
    Assert::IsFalse(Neuron::ReadWav(WavOf({.bitsPerSample = 8}, {1, 2})).has_value());
    Assert::IsFalse(Neuron::ReadWav(WavOf({.channels = 6}, {1, 2, 3, 4, 5, 6})).has_value());
    Assert::IsFalse(Neuron::ReadWav(WavOf({.kind = 2}, {1, 2})).has_value());
    Assert::IsFalse(Neuron::ReadWav(WavOf({.channels = 0}, {1, 2})).has_value());
  }

  TEST_METHOD(BytesThatAreNotAWholeWavFileAreRefused)
  {
    const std::vector<std::byte> whole = WavOf({}, {1, 2, 3, 4});
    Assert::IsTrue(Neuron::ReadWav(whole).has_value());
    // Cut anywhere, it is refused or shorter, and never read past its end.
    for (std::size_t length = 0; length < whole.size(); ++length)
    {
      const auto clip = Neuron::ReadWav(std::span<const std::byte>(whole.data(), length));
      Assert::IsFalse(clip.has_value());
    }
    std::vector<std::byte> notRiff = whole;
    notRiff[0] = static_cast<std::byte>('X');
    Assert::IsFalse(Neuron::ReadWav(notRiff).has_value());
    Assert::IsFalse(Neuron::ReadWav(WavOf({}, {})).has_value());
  }

  TEST_METHOD(SamplesBeforeAnyFormatAreRefused)
  {
    std::vector<std::byte> bytes;
    PutLetters(bytes, "RIFF");
    Put<std::uint32_t>(bytes, 0);
    PutLetters(bytes, "WAVE");
    PutLetters(bytes, "data");
    Put<std::uint32_t>(bytes, 4);
    Put<std::uint32_t>(bytes, 0);
    Assert::IsFalse(Neuron::ReadWav(bytes).has_value());
  }

  TEST_METHOD(AFileThatIsNotThereGivesNothing)
  {
    Assert::IsFalse(Neuron::LoadWav("no-such-folder/no-such-file.wav").has_value());
  }
};

} // namespace NeuronClientTests
