#pragma once

#include "SoundClip.h"
#include "WindowsHeaders.h"

#include <xaudio2.h>

#include <wrl/client.h>

#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <vector>

namespace Neuron
{

/// The machine's sound output, through XAudio2 (ADR-021). It keeps the clips it is given and plays them
/// on a fixed number of voices; a clip asked for when every voice is busy takes the place of one that is playing.
///
/// A machine without a sound output is not a fault: the device is then silent, and every call does nothing.
/// One thread uses it.
class SoundDevice
{
public:
  /// How many clips sound at once.
  static constexpr std::size_t VOICE_COUNT = 24;

  SoundDevice();
  ~SoundDevice();

  SoundDevice(const SoundDevice&) = delete;
  SoundDevice& operator=(const SoundDevice&) = delete;
  SoundDevice(SoundDevice&&) = delete;
  SoundDevice& operator=(SoundDevice&&) = delete;

  /// True when there is nothing to play through.
  [[nodiscard]] bool IsSilent() const noexcept
  {
    return m_voices.empty();
  }

  /// Keep a clip for as long as the device lives. What comes back is what `Play` is asked for.
  [[nodiscard]] std::size_t AddClip(SoundClip _clip);

  /// Start a clip from its beginning. A clip that was never added plays nothing.
  void Play(std::size_t _clip, const SoundPlay& _play) noexcept;

  /// The volume of everything, from 0 to 1.
  void SetVolume(float _volume) noexcept;

private:
  // COM for this thread, for as long as the device lives.
  class ComScope
  {
  public:
    ComScope() noexcept;
    ~ComScope();
    ComScope(const ComScope&) = delete;
    ComScope& operator=(const ComScope&) = delete;
    ComScope(ComScope&&) = delete;
    ComScope& operator=(ComScope&&) = delete;

  private:
    bool m_entered = false;
  };

  // An XAudio2 voice is not reference counted: it is destroyed, once, by its owner.
  struct VoiceDestroyer
  {
    void operator()(IXAudio2Voice* _voice) const noexcept;
  };

  [[nodiscard]] bool TryStart() noexcept;
  [[nodiscard]] IXAudio2SourceVoice* TakeVoice() noexcept;

  // In the order they are made. They are destroyed the other way round: the voices before the clips
  // they read from, and everything before the engine.
  ComScope m_com;
  std::deque<SoundClip> m_clips; // a deque, so that a clip stays where it is when another is added
  Microsoft::WRL::ComPtr<IXAudio2> m_engine;
  std::unique_ptr<IXAudio2MasteringVoice, VoiceDestroyer> m_output;
  std::vector<std::unique_ptr<IXAudio2SourceVoice, VoiceDestroyer>> m_voices; // none when silent
  std::size_t m_nextVoice = 0;
  std::uint32_t m_outputChannels = 0;
};

} // namespace Neuron
