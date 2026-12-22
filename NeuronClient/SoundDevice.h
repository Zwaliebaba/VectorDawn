#pragma once

#include "SoundClip.h"
#include "SoundSpace.h"
#include "SoundVoices.h"
#include "WindowsHeaders.h"

#include <xaudio2.h>
#include <xaudio2fx.h>
#include <xapo.h>
#include <hrtfapoapi.h>

#include <wrl/client.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace Neuron
{

/// What the device has had to do for want of voices, since it was made. For the record of a run.
struct SoundCounts
{
  std::uint32_t mostVoicesAtOnce = 0;
  std::uint32_t voicesTaken = 0;   // sounds cut short for a new one
  std::uint32_t soundsRefused = 0; // sounds never started
};

/// The machine's sound output, through XAudio2 (ADR-021, ADR-026). It keeps the clips it is given and plays
/// them two ways: flat, straight to both ears, and placed, from somewhere in the world. A placed sound is
/// heard when it has had time to arrive, from the direction it comes from, fainter, duller and shifted in
/// pitch as its distance and its movement say. On headphones the direction is made by a head-related effect
/// on each placed voice; without it, a placed sound is put between the left and the right. Something solid
/// in the way muffles a placed sound, and every placed sound feeds one reverb for the space of the open air.
///
/// A machine without a sound output is not a fault: the device is then silent, and every call does nothing.
/// One thread uses it.
class SoundDevice
{
public:
  /// How many clips sound at once, of each kind. A placed sound never takes a flat sound's voice.
  static constexpr std::size_t FLAT_VOICE_COUNT = 8;
  static constexpr std::size_t PLACED_VOICE_COUNT = 24;

  SoundDevice();
  ~SoundDevice();

  SoundDevice(const SoundDevice&) = delete;
  SoundDevice& operator=(const SoundDevice&) = delete;
  SoundDevice(SoundDevice&&) = delete;
  SoundDevice& operator=(SoundDevice&&) = delete;

  /// True when there is nothing to play through.
  [[nodiscard]] bool IsSilent() const noexcept
  {
    return m_flat.empty();
  }

  /// Keep a clip for as long as the device lives. What comes back is what `Play` and `PlayAt` are asked for.
  [[nodiscard]] std::size_t AddClip(SoundClip _clip);

  /// Start a clip from its beginning, at once and with no place. A clip that was never added plays nothing,
  /// and neither does one of two channels: only music has two, and music is not a sound among others.
  void Play(std::size_t _clip, const SoundPlay& _play) noexcept;

  /// Play a clip of one or two channels round and round under everything else, as it was made: no place,
  /// no reverb, no change of pitch (ADR-038). It starts silent; `SetMusicVolume` brings it up. There is one
  /// music at a time, and asking again while one plays does nothing.
  void PlayMusic(std::size_t _clip) noexcept;

  /// How loud the music is, from 0 to 1. At 0 it goes on unheard, so that it is not at its start each time it returns.
  void SetMusicVolume(float _volume) noexcept;

  /// Where the ears are. Set it before `Update`, once a frame.
  void SetListener(const SoundListener& _listener) noexcept
  {
    m_listener = _listener;
  }

  /// Make a sound in the world. It starts when it has had time to reach the ears from where it was made.
  void PlayAt(std::size_t _clip, const SoundEmitter& _emitter);

  /// Start a clip in the world that plays round and round until it is stopped. It starts at once: a sound
  /// that is moved every frame is where it is now, not where it was when its sound set out. What comes back
  /// is no sound at all when there was no voice for it, and asking again a frame later is the thing to do.
  [[nodiscard]] SoundHandle PlayLoopAt(std::size_t _clip, const SoundEmitter& _emitter);

  /// Where a looping sound is now. Nothing happens for a sound that has stopped or lost its voice.
  void Move(SoundHandle _sound, const SoundEmitter& _emitter) noexcept;
  void Stop(SoundHandle _sound) noexcept;
  [[nodiscard]] bool IsSounding(SoundHandle _sound) const noexcept;

  /// Once a frame: start the sounds that have arrived, and put every placed sound where it now is for the ears.
  void Update(float _secondsPassed);

  /// How much stands between the ears and a place, from 0 for a clear path to 1. The device does not know
  /// what is solid, so whoever does hands it this; without one nothing is ever in the way. It is asked with
  /// where the ears are and then where the sound is, both in meters.
  using OcclusionProbe = std::function<float(const DirectX::XMFLOAT3&, const DirectX::XMFLOAT3&)>;
  void SetOcclusionProbe(OcclusionProbe _probe)
  {
    m_probe = std::move(_probe);
  }

  /// Whether direction is made for headphones. It cannot be switched on where the effect is not to be had.
  void SetHeadRelated(bool _on) noexcept
  {
    m_headRelated = _on && m_canBeHeadRelated;
  }
  [[nodiscard]] bool IsHeadRelated() const noexcept
  {
    return m_headRelated;
  }

  /// The volume of everything, from 0 to 1.
  void SetVolume(float _volume) noexcept;

  [[nodiscard]] const SoundCounts& Counts() const noexcept
  {
    return m_counts;
  }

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

  // A voice for a sound in the world. The effect that gives it a direction sits on a voice of its own,
  // which the playing voice feeds; `head` is declared first so that it is destroyed last.
  struct PlacedVoice
  {
    std::unique_ptr<IXAudio2SubmixVoice, VoiceDestroyer> head; // none without the effect
    Microsoft::WRL::ComPtr<IXAPOHrtfParameters> place;         // none without the effect
    std::unique_ptr<IXAudio2SourceVoice, VoiceDestroyer> voice;
    SoundEmitter emitter;
    float occlusion = 0.0f;       // as it sounds now
    float occlusionTarget = 0.0f; // as it was last measured
  };

  [[nodiscard]] bool TryStart();
  [[nodiscard]] bool TryAddPlacedVoice();
  void TryAddReverb(std::uint32_t _samplesPerSecond);
  [[nodiscard]] std::optional<std::size_t> StartPlaced(std::size_t _clip, const SoundEmitter& _emitter, float _loudness, bool _looped);
  [[nodiscard]] float OcclusionOf(const SoundEmitter& _emitter) const;
  void Place(PlacedVoice& _placed) noexcept;
  void NoteWhoIsBusy() noexcept;

  // In the order they are made. They are destroyed the other way round: the voices before the clips
  // they read from, and everything before the engine.
  ComScope m_com;
  std::deque<SoundClip> m_clips; // a deque, so that a clip stays where it is when another is added
  Microsoft::WRL::ComPtr<IXAudio2> m_engine;
  std::unique_ptr<IXAudio2MasteringVoice, VoiceDestroyer> m_output;
  std::vector<std::unique_ptr<IXAudio2SourceVoice, VoiceDestroyer>> m_flat; // none when silent
  std::unique_ptr<IXAudio2SubmixVoice, VoiceDestroyer> m_reverb;            // none where it could not be made
  std::unique_ptr<IXAudio2SourceVoice, VoiceDestroyer> m_music;             // none until music is asked for
  std::vector<PlacedVoice> m_placed;
  std::array<VoiceUse, FLAT_VOICE_COUNT> m_flatUse{};
  std::array<VoiceUse, PLACED_VOICE_COUNT> m_placedUse{};
  WaitingSounds m_waiting;
  std::vector<WaitingSound> m_due;
  OcclusionProbe m_probe;
  SoundListener m_listener;
  SoundCounts m_counts;
  double m_nowSeconds = 0.0;
  float m_secondsSinceProbe = 0.0f;
  std::uint64_t m_started = 0;
  std::uint32_t m_outputChannels = 0;
  bool m_canBeHeadRelated = false;
  bool m_headRelated = false;
};

} // namespace Neuron
