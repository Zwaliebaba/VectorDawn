#include "pch.h"

#include "SoundVoices.h"

#include <cstddef>
#include <optional>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace NeuronClientTests
{

namespace
{

[[nodiscard]] Neuron::VoiceUse Busy(std::uint8_t _priority, float _loudness, std::uint64_t _order)
{
  return {.busy = true, .priority = _priority, .loudness = _loudness, .order = _order};
}

[[nodiscard]] std::optional<std::size_t> Choose(const std::vector<Neuron::VoiceUse>& _voices, std::uint8_t _priority, float _loudness)
{
  return Neuron::ChooseVoice(_voices, _priority, _loudness);
}

[[nodiscard]] Neuron::WaitingSound Waiting(double _dueSeconds, float _loudness, std::size_t _clip = 0)
{
  return {.clip = _clip, .dueSeconds = _dueSeconds, .loudness = _loudness};
}

} // namespace

TEST_CLASS(SoundVoicesTests)
{
public:
  TEST_METHOD(AFreeVoiceIsTakenBeforeAnyBusyOne)
  {
    const std::vector<Neuron::VoiceUse> voices{Busy(0, 0.1f, 1), {}, Busy(0, 0.2f, 2)};
    Assert::IsTrue(Choose(voices, 3, 1.0f) == std::optional<std::size_t>(1));
  }

  TEST_METHOD(TheLowestPriorityGivesWay)
  {
    const std::vector<Neuron::VoiceUse> voices{Busy(2, 0.1f, 1), Busy(0, 0.9f, 2), Busy(1, 0.1f, 3)};
    Assert::IsTrue(Choose(voices, 1, 0.5f) == std::optional<std::size_t>(1));
  }

  TEST_METHOD(AmongEqualsTheQuietestGivesWay)
  {
    const std::vector<Neuron::VoiceUse> voices{Busy(1, 0.6f, 1), Busy(1, 0.2f, 2), Busy(1, 0.4f, 3)};
    Assert::IsTrue(Choose(voices, 1, 0.5f) == std::optional<std::size_t>(1));
  }

  TEST_METHOD(AmongEquallyLoudTheOldestGivesWay)
  {
    const std::vector<Neuron::VoiceUse> voices{Busy(1, 0.3f, 7), Busy(1, 0.3f, 4), Busy(1, 0.3f, 9)};
    Assert::IsTrue(Choose(voices, 1, 0.3f) == std::optional<std::size_t>(1));
  }

  TEST_METHOD(AHigherPriorityIsNeverTaken)
  {
    const std::vector<Neuron::VoiceUse> voices{Busy(2, 0.01f, 1), Busy(3, 0.01f, 2)};
    Assert::IsFalse(Choose(voices, 1, 1.0f).has_value());
  }

  TEST_METHOD(ANewSoundQuieterThanAllItsEqualsIsTheOneNotHeard)
  {
    const std::vector<Neuron::VoiceUse> voices{Busy(1, 0.6f, 1), Busy(1, 0.5f, 2)};
    Assert::IsFalse(Choose(voices, 1, 0.4f).has_value());
    Assert::IsTrue(Choose(voices, 2, 0.4f) == std::optional<std::size_t>(1));
  }

  TEST_METHOD(NoVoicesIsNoVoice)
  {
    Assert::IsFalse(Choose({}, 3, 1.0f).has_value());
  }

  TEST_METHOD(ASoundWaitsUntilItsTime)
  {
    Neuron::WaitingSounds waiting;
    std::vector<Neuron::WaitingSound> due;
    Assert::IsTrue(waiting.Add(Waiting(1.0, 0.5f)));
    waiting.TakeDue(0.99, due);
    Assert::AreEqual(std::size_t{0}, due.size());
    Assert::AreEqual(std::size_t{1}, waiting.Count());
    waiting.TakeDue(1.0, due);
    Assert::AreEqual(std::size_t{1}, due.size());
    Assert::AreEqual(std::size_t{0}, waiting.Count());
  }

  TEST_METHOD(DueSoundsComeEarliestFirstAndTheRestStay)
  {
    Neuron::WaitingSounds waiting;
    std::vector<Neuron::WaitingSound> due;
    Assert::IsTrue(waiting.Add(Waiting(0.5, 0.5f, 1)));
    Assert::IsTrue(waiting.Add(Waiting(2.0, 0.5f, 2)));
    Assert::IsTrue(waiting.Add(Waiting(0.2, 0.5f, 3)));
    waiting.TakeDue(1.0, due);
    Assert::AreEqual(std::size_t{2}, due.size());
    Assert::AreEqual(std::size_t{3}, due[0].clip);
    Assert::AreEqual(std::size_t{1}, due[1].clip);
    Assert::AreEqual(std::size_t{1}, waiting.Count());
  }

  TEST_METHOD(WhenTooManyWaitTheQuietestIsDropped)
  {
    Neuron::WaitingSounds waiting;
    std::vector<Neuron::WaitingSound> due;
    for (std::size_t index = 0; index < Neuron::WaitingSounds::MOST; ++index)
    {
      Assert::IsTrue(waiting.Add(Waiting(1.0, index == 5 ? 0.1f : 0.5f, index)));
    }
    // Quieter than everything that waits: it is the one dropped.
    Assert::IsFalse(waiting.Add(Waiting(1.0, 0.05f, 100)));
    // Louder than the quietest: that one goes.
    Assert::IsTrue(waiting.Add(Waiting(1.0, 0.3f, 101)));
    Assert::AreEqual(Neuron::WaitingSounds::MOST, waiting.Count());
    waiting.TakeDue(1.0, due);
    bool keptNew = false;
    bool keptQuietest = false;
    for (const Neuron::WaitingSound& sound : due)
    {
      keptNew = keptNew || sound.clip == 101;
      keptQuietest = keptQuietest || sound.clip == 5;
    }
    Assert::IsTrue(keptNew);
    Assert::IsFalse(keptQuietest);
  }
};

} // namespace NeuronClientTests
