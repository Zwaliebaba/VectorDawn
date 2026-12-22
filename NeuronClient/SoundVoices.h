#pragma once

#include "SoundSpace.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace Neuron
{

// Who gets a voice when there are not enough, and the sounds that are still on their way (ADR-026).
// Bookkeeping only: nothing here touches the sound output.

/// What a voice is doing, as far as the choice of one goes.
struct VoiceUse
{
  bool busy = false;
  std::uint8_t priority = 0;
  float loudness = 0.0f;   // as heard: after distance
  std::uint64_t order = 0; // counts up with every sound started; the lowest is the oldest
};

/// The voice a new sound gets: a free one, or else the least of the busy ones that the new sound may take,
/// which is the lowest priority, then the quietest, then the oldest. A voice of a higher priority is never
/// taken, and neither is one of the same priority that is louder than the new sound: then there is no voice,
/// and the new sound is the one not heard.
[[nodiscard]] inline std::optional<std::size_t> ChooseVoice(std::span<const VoiceUse> _voices, std::uint8_t _priority,
                                                            float _loudness) noexcept
{
  std::optional<std::size_t> least;
  for (std::size_t index = 0; index < _voices.size(); ++index)
  {
    const VoiceUse& voice = _voices[index];
    if (!voice.busy)
    {
      return index;
    }
    if (!least.has_value())
    {
      least = index;
      continue;
    }
    const VoiceUse& other = _voices[*least];
    if (voice.priority != other.priority)
    {
      if (voice.priority < other.priority)
      {
        least = index;
      }
    }
    else if (voice.loudness != other.loudness)
    {
      if (voice.loudness < other.loudness)
      {
        least = index;
      }
    }
    else if (voice.order < other.order)
    {
      least = index;
    }
  }
  if (!least.has_value())
  {
    return std::nullopt;
  }
  const VoiceUse& taken = _voices[*least];
  if (taken.priority > _priority || (taken.priority == _priority && taken.loudness > _loudness))
  {
    return std::nullopt;
  }
  return least;
}

/// A sound that goes on until it is stopped, for whoever started it to move and to stop. It stops being
/// that sound's the moment its voice is given to another.
struct SoundHandle
{
  std::uint32_t voice = 0;
  std::uint64_t order = 0; // the voice's count when the sound started; zero is no sound at all
};

/// A sound that has been made and not yet heard, because sound takes time to arrive.
struct WaitingSound
{
  std::size_t clip = 0;
  SoundEmitter emitter;
  double dueSeconds = 0.0; // on the device's clock
  float loudness = 0.0f;   // as it will be heard, from where the ears were when it was made
};

/// The sounds on their way. It holds a fixed number; when one more arrives, the quietest of them all,
/// the new one included, is the one that is dropped.
class WaitingSounds
{
public:
  static constexpr std::size_t MOST = 64;

  /// False when the sound was the one dropped.
  bool Add(const WaitingSound& _sound)
  {
    if (m_sounds.size() < MOST)
    {
      m_sounds.push_back(_sound);
      return true;
    }
    const auto quietest = std::min_element(m_sounds.begin(), m_sounds.end(),
                                           [](const WaitingSound& _a, const WaitingSound& _b) { return _a.loudness < _b.loudness; });
    if (quietest->loudness >= _sound.loudness)
    {
      return false;
    }
    *quietest = _sound;
    return true;
  }

  /// Move every sound whose time has come to `_outDue`, earliest first, and leave the rest waiting.
  void TakeDue(double _nowSeconds, std::vector<WaitingSound>& _outDue)
  {
    _outDue.clear();
    const auto firstDue = std::stable_partition(m_sounds.begin(), m_sounds.end(),
                                                [_nowSeconds](const WaitingSound& _sound) { return _sound.dueSeconds > _nowSeconds; });
    _outDue.assign(firstDue, m_sounds.end());
    m_sounds.erase(firstDue, m_sounds.end());
    std::stable_sort(_outDue.begin(), _outDue.end(),
                     [](const WaitingSound& _a, const WaitingSound& _b) { return _a.dueSeconds < _b.dueSeconds; });
  }

  [[nodiscard]] std::size_t Count() const noexcept
  {
    return m_sounds.size();
  }

private:
  std::vector<WaitingSound> m_sounds;
};

} // namespace Neuron
