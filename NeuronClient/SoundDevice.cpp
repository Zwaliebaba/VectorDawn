#include "pch.h"

#include "SoundDevice.h"

#include <objbase.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <new>
#include <optional>
#include <span>
#include <utility>

using namespace DirectX;

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "xaudio2.lib")
#pragma comment(lib, "hrtfapo.lib")

namespace Neuron
{

namespace
{

constexpr std::uint32_t BYTES_PER_SAMPLE = sizeof(float);
constexpr std::uint32_t BITS_PER_SAMPLE = BYTES_PER_SAMPLE * 8;

// One channel of 32-bit float samples: what a SoundClip holds.
constexpr WAVEFORMATEX CLIP_FORMAT{.wFormatTag = WAVE_FORMAT_IEEE_FLOAT,
                                   .nChannels = 1,
                                   .nSamplesPerSec = SOUND_SAMPLES_PER_SECOND,
                                   .nAvgBytesPerSec = SOUND_SAMPLES_PER_SECOND * BYTES_PER_SAMPLE,
                                   .nBlockAlign = BYTES_PER_SAMPLE,
                                   .wBitsPerSample = BITS_PER_SAMPLE,
                                   .cbSize = 0};

// What the head-related effect takes in, and what it gives out (ADR-026).
constexpr std::uint32_t HEAD_CHANNELS_IN = 1;
constexpr std::uint32_t HEAD_CHANNELS_OUT = 2;
// The effect has a fade of its own, which is none at this distance. Every sound is given to it this far
// away, in its own direction, and the fade of the falloff is ours to set.
constexpr float HEAD_UNITY_METERS = 1.0f;
// A sound that arrives sooner than this is started at once: a frame is longer.
constexpr float SOONEST_DELAY_SECONDS = 0.02f;
// The reverb takes two channels in and gives two out, and all that leaves it is reverb.
constexpr std::uint32_t REVERB_CHANNELS = 2;
constexpr float REVERB_WET_PERCENT = 100.0f;
// How loud the reverb is against everything else. A starting value.
constexpr float REVERB_VOLUME = 0.5f;
// What stands in the way is measured this often, however fast the frames come.
constexpr float PROBE_SECONDS = 1.0f / 30.0f;
// The changes of one frame take hold together.
constexpr UINT32 FRAME_CHANGES = 1;

[[nodiscard]] XAUDIO2_BUFFER WholeOf(const SoundClip& _clip, bool _looped = false) noexcept
{
  return {.Flags = XAUDIO2_END_OF_STREAM,
          .AudioBytes = static_cast<UINT32>(_clip.samples.size() * BYTES_PER_SAMPLE),
          .pAudioData = reinterpret_cast<const BYTE*>(_clip.samples.data()),
          .PlayBegin = 0,
          .PlayLength = 0,
          .LoopBegin = 0,
          .LoopLength = 0,
          .LoopCount = _looped ? static_cast<UINT32>(XAUDIO2_LOOP_INFINITE) : 0U,
          .pContext = nullptr};
}

[[nodiscard]] bool IsPlaying(IXAudio2SourceVoice& _voice) noexcept
{
  XAUDIO2_VOICE_STATE state{};
  _voice.GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
  return state.BuffersQueued != 0;
}

[[nodiscard]] bool IsANumber(const XMFLOAT3& _value) noexcept
{
  return std::isfinite(_value.x) && std::isfinite(_value.y) && std::isfinite(_value.z);
}

} // namespace

SoundDevice::ComScope::ComScope() noexcept
  : m_entered(SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)))
{
  // A failure here is a thread that already runs COM another way, which serves XAudio2 as well.
}

SoundDevice::ComScope::~ComScope()
{
  if (m_entered)
  {
    CoUninitialize();
  }
}

void SoundDevice::VoiceDestroyer::operator()(IXAudio2Voice* _voice) const noexcept
{
  _voice->DestroyVoice();
}

SoundDevice::SoundDevice()
{
  bool started = false;
  try
  {
    started = TryStart();
  }
  catch (const std::bad_alloc&)
  {
    started = false;
  }
  if (!started)
  {
    m_placed.clear();
    m_reverb.reset();
    m_flat.clear();
    m_output.reset();
    m_engine.Reset();
    m_canBeHeadRelated = false;
  }
  m_headRelated = m_canBeHeadRelated;
}

// Stop the engine before the voices go, so that none is destroyed while it is being mixed.
SoundDevice::~SoundDevice()
{
  if (m_engine != nullptr)
  {
    m_engine->StopEngine();
  }
}

bool SoundDevice::TryStart()
{
  // The head-related effect works on 1024 samples at a time, and the engine has to be told so when it is made.
  // Where that is refused the engine runs as it always did, and placed sounds go between left and right.
  bool inLongBlocks = SUCCEEDED(XAudio2Create(m_engine.GetAddressOf(), XAUDIO2_1024_QUANTUM, XAUDIO2_DEFAULT_PROCESSOR));
  if (!inLongBlocks && FAILED(XAudio2Create(m_engine.ReleaseAndGetAddressOf(), 0, XAUDIO2_DEFAULT_PROCESSOR)))
  {
    return false;
  }

  // The effect gives two channels at its own rate, so that is what the output is asked to be. Windows
  // takes it from there to whatever the machine has.
  IXAudio2MasteringVoice* output = nullptr;
  if (inLongBlocks && FAILED(m_engine->CreateMasteringVoice(&output, HEAD_CHANNELS_OUT, SOUND_SAMPLES_PER_SECOND)))
  {
    output = nullptr;
    inLongBlocks = false;
  }
  if (output == nullptr && FAILED(m_engine->CreateMasteringVoice(&output)))
  {
    return false;
  }
  m_output.reset(output);

  XAUDIO2_VOICE_DETAILS details{};
  m_output->GetVoiceDetails(&details);
  m_outputChannels = std::min<std::uint32_t>(details.InputChannels, XAUDIO2_MAX_AUDIO_CHANNELS);
  m_canBeHeadRelated = inLongBlocks && m_outputChannels == HEAD_CHANNELS_OUT && details.InputSampleRate == SOUND_SAMPLES_PER_SECOND;

  m_flat.reserve(FLAT_VOICE_COUNT);
  for (std::size_t index = 0; index < FLAT_VOICE_COUNT; ++index)
  {
    IXAudio2SourceVoice* voice = nullptr;
    if (FAILED(m_engine->CreateSourceVoice(&voice, &CLIP_FORMAT, 0, HIGHEST_SOUND_PITCH)))
    {
      return false;
    }
    m_flat.emplace_back(voice);
  }
  TryAddReverb(details.InputSampleRate);
  m_placed.reserve(PLACED_VOICE_COUNT);
  for (std::size_t index = 0; index < PLACED_VOICE_COUNT; ++index)
  {
    if (!TryAddPlacedVoice())
    {
      return false;
    }
  }
  return true;
}

// One reverb for the open air, on a voice of its own that every placed voice feeds. Where it cannot be
// made the fight is heard dry, and nothing else changes.
void SoundDevice::TryAddReverb(std::uint32_t _samplesPerSecond)
{
  Microsoft::WRL::ComPtr<IUnknown> effect;
  if (FAILED(XAudio2CreateReverb(effect.GetAddressOf(), 0)))
  {
    return;
  }
  XAUDIO2_EFFECT_DESCRIPTOR descriptor{.pEffect = effect.Get(), .InitialState = TRUE, .OutputChannels = REVERB_CHANNELS};
  const XAUDIO2_EFFECT_CHAIN chain{.EffectCount = 1, .pEffectDescriptors = &descriptor};
  IXAudio2SubmixVoice* reverb = nullptr;
  if (FAILED(m_engine->CreateSubmixVoice(&reverb, REVERB_CHANNELS, _samplesPerSecond, 0, 0, nullptr, &chain)))
  {
    return;
  }
  m_reverb.reset(reverb);

  // Open ground: the header's own description of a plain, as a place to start from.
  const XAUDIO2FX_REVERB_I3DL2_PARAMETERS plain = XAUDIO2FX_I3DL2_PRESET_PLAIN;
  XAUDIO2FX_REVERB_PARAMETERS parameters{};
  ReverbConvertI3DL2ToNative(&plain, &parameters);
  parameters.WetDryMix = REVERB_WET_PERCENT;
  static_cast<void>(m_reverb->SetEffectParameters(0, &parameters, sizeof(parameters), XAUDIO2_COMMIT_NOW));
  static_cast<void>(m_reverb->SetVolume(REVERB_VOLUME, XAUDIO2_COMMIT_NOW));
}

bool SoundDevice::TryAddPlacedVoice()
{
  PlacedVoice placed;
  if (m_canBeHeadRelated)
  {
    // One effect for each voice, on a voice of its own that takes one channel in and gives two out.
    Microsoft::WRL::ComPtr<IXAPO> effect;
    if (FAILED(CreateHrtfApo(nullptr, effect.GetAddressOf())) || FAILED(effect.As(&placed.place)))
    {
      m_canBeHeadRelated = false;
    }
    else
    {
      static_cast<void>(placed.place->SetEnvironment(HrtfEnvironment::Outdoors));
      XAUDIO2_EFFECT_DESCRIPTOR descriptor{.pEffect = effect.Get(), .InitialState = TRUE, .OutputChannels = HEAD_CHANNELS_OUT};
      const XAUDIO2_EFFECT_CHAIN chain{.EffectCount = 1, .pEffectDescriptors = &descriptor};
      IXAudio2SubmixVoice* head = nullptr;
      if (FAILED(m_engine->CreateSubmixVoice(&head, HEAD_CHANNELS_IN, SOUND_SAMPLES_PER_SECOND, 0, 0, nullptr, &chain)))
      {
        m_canBeHeadRelated = false;
      }
      else
      {
        placed.head.reset(head);
      }
    }
    if (!m_canBeHeadRelated)
    {
      // Without the effect on every voice there is no telling which sound would get a direction. None does.
      placed.place.Reset();
      for (PlacedVoice& earlier : m_placed)
      {
        earlier.place.Reset();
      }
    }
  }

  // Each placed voice feeds the output, for left and right, its effect when it has one, and the reverb.
  // Of the first two only one is given any of the sound at a time.
  std::array<XAUDIO2_SEND_DESCRIPTOR, 3> sends{};
  UINT32 sendCount = 0;
  sends[sendCount++] = {.Flags = 0, .pOutputVoice = m_output.get()};
  if (placed.head != nullptr)
  {
    sends[sendCount++] = {.Flags = 0, .pOutputVoice = placed.head.get()};
  }
  if (m_reverb != nullptr)
  {
    sends[sendCount++] = {.Flags = 0, .pOutputVoice = m_reverb.get()};
  }
  const XAUDIO2_VOICE_SENDS sendList{.SendCount = sendCount, .pSends = sends.data()};
  IXAudio2SourceVoice* voice = nullptr;
  if (FAILED(m_engine->CreateSourceVoice(&voice, &CLIP_FORMAT, XAUDIO2_VOICE_USEFILTER, HIGHEST_SOUND_PITCH, nullptr, &sendList, nullptr)))
  {
    return false;
  }
  placed.voice.reset(voice);
  m_placed.push_back(std::move(placed));
  return true;
}

std::size_t SoundDevice::AddClip(SoundClip _clip)
{
  m_clips.push_back(std::move(_clip));
  return m_clips.size() - 1;
}

void SoundDevice::NoteWhoIsBusy() noexcept
{
  for (std::size_t index = 0; index < m_flat.size(); ++index)
  {
    m_flatUse[index].busy = IsPlaying(*m_flat[index]);
  }
  std::uint32_t busy = 0;
  for (std::size_t index = 0; index < m_placed.size(); ++index)
  {
    m_placedUse[index].busy = IsPlaying(*m_placed[index].voice);
    busy += m_placedUse[index].busy ? 1U : 0U;
  }
  for (std::size_t index = 0; index < m_flat.size(); ++index)
  {
    busy += m_flatUse[index].busy ? 1U : 0U;
  }
  m_counts.mostVoicesAtOnce = std::max(m_counts.mostVoicesAtOnce, busy);
}

void SoundDevice::Play(std::size_t _clip, const SoundPlay& _play) noexcept
{
  if (m_flat.empty() || _clip >= m_clips.size() || m_clips[_clip].samples.empty() || m_clips[_clip].channels != 1)
  {
    return;
  }
  NoteWhoIsBusy();
  const float volume = std::clamp(_play.volume, 0.0f, 1.0f);
  const std::optional<std::size_t> chosen = ChooseVoice(std::span<const VoiceUse>(m_flatUse.data(), m_flat.size()), 0, volume);
  if (!chosen.has_value())
  {
    ++m_counts.soundsRefused;
    return;
  }
  IXAudio2SourceVoice* const voice = m_flat[*chosen].get();
  // Results are not looked at from here on: a sound that fails to play is a sound not heard, and nothing more.
  if (m_flatUse[*chosen].busy)
  {
    ++m_counts.voicesTaken;
    static_cast<void>(voice->Stop(0, XAUDIO2_COMMIT_NOW));
    static_cast<void>(voice->FlushSourceBuffers());
  }
  m_flatUse[*chosen] = {.busy = true, .priority = 0, .loudness = volume, .order = ++m_started};

  // The first two channels of the output are the left and the right. Any others stay silent.
  const StereoGains gains = GainsOf(_play.pan);
  std::array<float, XAUDIO2_MAX_AUDIO_CHANNELS> levels{};
  if (m_outputChannels == 1)
  {
    levels[0] = 1.0f;
  }
  else
  {
    levels[0] = gains.left;
    levels[1] = gains.right;
  }
  const XAUDIO2_BUFFER buffer = WholeOf(m_clips[_clip]);
  static_cast<void>(voice->SetOutputMatrix(nullptr, 1, m_outputChannels, levels.data(), XAUDIO2_COMMIT_NOW));
  static_cast<void>(voice->SetVolume(volume, XAUDIO2_COMMIT_NOW));
  static_cast<void>(voice->SetFrequencyRatio(std::clamp(_play.pitch, LOWEST_SOUND_PITCH, HIGHEST_SOUND_PITCH), XAUDIO2_COMMIT_NOW));
  if (SUCCEEDED(voice->SubmitSourceBuffer(&buffer, nullptr)))
  {
    static_cast<void>(voice->Start(0, XAUDIO2_COMMIT_NOW));
  }
}

void SoundDevice::PlayAt(std::size_t _clip, const SoundEmitter& _emitter)
{
  // A place that is not a number would silence more than this one sound once it reached the mixer.
  if (m_placed.empty() || _clip >= m_clips.size() || m_clips[_clip].samples.empty() || m_clips[_clip].channels != 1 ||
      !IsANumber(_emitter.positionMeters) || !IsANumber(_emitter.velocityMetersPerSecond))
  {
    return;
  }
  const float loudness = LoudnessOf(m_listener, _emitter);
  if (!(loudness > 0.0f))
  {
    return;
  }
  const float delaySeconds = DelaySecondsAt(MetersFrom(m_listener, XMLoadFloat3(&_emitter.positionMeters)));
  if (delaySeconds < SOONEST_DELAY_SECONDS)
  {
    NoteWhoIsBusy();
    static_cast<void>(StartPlaced(_clip, _emitter, loudness, false));
    static_cast<void>(m_engine->CommitChanges(FRAME_CHANGES));
    return;
  }
  if (!m_waiting.Add(
        {.clip = _clip, .emitter = _emitter, .dueSeconds = m_nowSeconds + static_cast<double>(delaySeconds), .loudness = loudness}))
  {
    ++m_counts.soundsRefused;
  }
}

SoundHandle SoundDevice::PlayLoopAt(std::size_t _clip, const SoundEmitter& _emitter)
{
  if (m_placed.empty() || _clip >= m_clips.size() || m_clips[_clip].samples.empty() || m_clips[_clip].channels != 1 ||
      !IsANumber(_emitter.positionMeters) || !IsANumber(_emitter.velocityMetersPerSecond))
  {
    return {};
  }
  const float loudness = LoudnessOf(m_listener, _emitter);
  if (!(loudness > 0.0f))
  {
    return {};
  }
  NoteWhoIsBusy();
  const std::optional<std::size_t> voice = StartPlaced(_clip, _emitter, loudness, true);
  static_cast<void>(m_engine->CommitChanges(FRAME_CHANGES));
  if (!voice.has_value())
  {
    return {};
  }
  return {.voice = static_cast<std::uint32_t>(*voice), .order = m_placedUse[*voice].order};
}

bool SoundDevice::IsSounding(SoundHandle _sound) const noexcept
{
  return _sound.order != 0 && _sound.voice < m_placed.size() && m_placedUse[_sound.voice].order == _sound.order;
}

void SoundDevice::Move(SoundHandle _sound, const SoundEmitter& _emitter) noexcept
{
  if (IsSounding(_sound) && IsANumber(_emitter.positionMeters) && IsANumber(_emitter.velocityMetersPerSecond))
  {
    m_placed[_sound.voice].emitter = _emitter;
  }
}

void SoundDevice::Stop(SoundHandle _sound) noexcept
{
  if (!IsSounding(_sound))
  {
    return;
  }
  IXAudio2SourceVoice& voice = *m_placed[_sound.voice].voice;
  static_cast<void>(voice.Stop(0, XAUDIO2_COMMIT_NOW));
  static_cast<void>(voice.FlushSourceBuffers());
  m_placedUse[_sound.voice] = {};
}

std::optional<std::size_t> SoundDevice::StartPlaced(std::size_t _clip, const SoundEmitter& _emitter, float _loudness, bool _looped)
{
  const std::optional<std::size_t> chosen =
    ChooseVoice(std::span<const VoiceUse>(m_placedUse.data(), m_placed.size()), _emitter.priority, _loudness);
  if (!chosen.has_value())
  {
    // A looping sound is asked for again every frame until it has a voice, and is counted as refused never.
    m_counts.soundsRefused += _looped ? 0U : 1U;
    return std::nullopt;
  }
  PlacedVoice& placed = m_placed[*chosen];
  if (m_placedUse[*chosen].busy)
  {
    ++m_counts.voicesTaken;
    static_cast<void>(placed.voice->Stop(0, XAUDIO2_COMMIT_NOW));
    static_cast<void>(placed.voice->FlushSourceBuffers());
  }
  m_placedUse[*chosen] = {.busy = true, .priority = _emitter.priority, .loudness = _loudness, .order = ++m_started};
  placed.emitter = _emitter;
  // A sound that starts behind something starts muffled: there is nothing to ease from.
  placed.occlusionTarget = OcclusionOf(_emitter);
  placed.occlusion = placed.occlusionTarget;
  Place(placed);
  const XAUDIO2_BUFFER buffer = WholeOf(m_clips[_clip], _looped);
  if (SUCCEEDED(placed.voice->SubmitSourceBuffer(&buffer, nullptr)))
  {
    static_cast<void>(placed.voice->Start(0, FRAME_CHANGES));
  }
  return chosen;
}

float SoundDevice::OcclusionOf(const SoundEmitter& _emitter) const
{
  if (!m_probe)
  {
    return 0.0f;
  }
  const float occlusion = m_probe(m_listener.positionMeters, _emitter.positionMeters);
  return occlusion >= 0.0f ? std::min(occlusion, 1.0f) : 0.0f; // and nothing for what is not a number
}

void SoundDevice::Place(PlacedVoice& _placed) noexcept
{
  const SoundEmitter& emitter = _placed.emitter;
  const XMVECTOR position = XMLoadFloat3(&emitter.positionMeters);
  const float meters = MetersFrom(m_listener, position);
  const float volume = std::clamp(emitter.volume * GainAt(emitter.falloff, meters), 0.0f, 1.0f);
  const float pitch = std::clamp(emitter.pitch * DopplerOf(m_listener, emitter), LOWEST_SOUND_PITCH, HIGHEST_SOUND_PITCH);
  const XAUDIO2_FILTER_PARAMETERS filter{
    .Type = LowPassFilter,
    .Frequency = FilterFrequencyOf(OccludedCutoffHertzOf(CutoffHertzAt(emitter.falloff, meters), _placed.occlusion)),
    .OneOverQ = 1.0f};
  // What comes straight to the ears is quieter behind something. What comes by the space around is not.
  const float direct = OcclusionGainOf(_placed.occlusion);

  // All of the direct sound goes one way: to the effect, which gives it a direction, or between left and right.
  std::array<float, XAUDIO2_MAX_AUDIO_CHANNELS> levels{};
  float toHead = 0.0f;
  if (m_headRelated && _placed.place != nullptr)
  {
    XMFLOAT3 place = HeadSpaceOf(m_listener, position);
    const float length = std::sqrt(place.x * place.x + place.y * place.y + place.z * place.z);
    if (length > 0.01f)
    {
      const float scale = HEAD_UNITY_METERS / length;
      place = {place.x * scale, place.y * scale, place.z * scale};
    }
    else
    {
      place = {0.0f, 0.0f, -HEAD_UNITY_METERS}; // on top of the ears is as good as straight ahead
    }
    const HrtfPosition where{.x = place.x, .y = place.y, .z = place.z};
    static_cast<void>(_placed.place->SetSourcePosition(&where));
    toHead = direct;
  }
  else if (m_outputChannels == 1)
  {
    levels[0] = direct;
  }
  else
  {
    const StereoGains gains = GainsOf(PanOf(m_listener, position));
    levels[0] = gains.left * direct;
    levels[1] = gains.right * direct;
  }
  IXAudio2SourceVoice& voice = *_placed.voice;
  static_cast<void>(voice.SetOutputMatrix(m_output.get(), 1, m_outputChannels, levels.data(), FRAME_CHANGES));
  if (_placed.head != nullptr)
  {
    static_cast<void>(voice.SetOutputMatrix(_placed.head.get(), 1, HEAD_CHANNELS_IN, &toHead, FRAME_CHANGES));
  }
  if (m_reverb != nullptr)
  {
    const float send = ReverbSendAt(emitter.falloff, meters);
    const std::array<float, REVERB_CHANNELS> toReverb{send, send};
    static_cast<void>(voice.SetOutputMatrix(m_reverb.get(), 1, REVERB_CHANNELS, toReverb.data(), FRAME_CHANGES));
  }
  static_cast<void>(voice.SetVolume(volume, FRAME_CHANGES));
  static_cast<void>(voice.SetFrequencyRatio(pitch, FRAME_CHANGES));
  static_cast<void>(voice.SetFilterParameters(&filter, FRAME_CHANGES));
}

void SoundDevice::Update(float _secondsPassed)
{
  if (m_placed.empty())
  {
    return;
  }
  if (_secondsPassed > 0.0f)
  {
    m_nowSeconds += static_cast<double>(_secondsPassed);
  }
  NoteWhoIsBusy();
  m_secondsSinceProbe += std::max(_secondsPassed, 0.0f);
  const bool probes = m_secondsSinceProbe >= PROBE_SECONDS;
  if (probes)
  {
    m_secondsSinceProbe = 0.0f;
  }
  for (std::size_t index = 0; index < m_placed.size(); ++index)
  {
    if (m_placedUse[index].busy)
    {
      PlacedVoice& placed = m_placed[index];
      if (probes)
      {
        placed.occlusionTarget = OcclusionOf(placed.emitter);
      }
      placed.occlusion = EaseToward(placed.occlusion, placed.occlusionTarget, _secondsPassed);
      Place(m_placed[index]);
      m_placedUse[index].loudness = LoudnessOf(m_listener, m_placed[index].emitter);
    }
  }
  m_waiting.TakeDue(m_nowSeconds, m_due);
  for (const WaitingSound& due : m_due)
  {
    // Whether it is heard is judged now, from where the ears are now.
    const float loudness = LoudnessOf(m_listener, due.emitter);
    if (loudness > 0.0f)
    {
      static_cast<void>(StartPlaced(due.clip, due.emitter, loudness, false));
    }
  }
  static_cast<void>(m_engine->CommitChanges(FRAME_CHANGES));
}

void SoundDevice::PlayMusic(std::size_t _clip) noexcept
{
  if (m_flat.empty() || m_music != nullptr || _clip >= m_clips.size())
  {
    return;
  }
  const SoundClip& clip = m_clips[_clip];
  if (clip.samples.empty() || (clip.channels != 1 && clip.channels != 2))
  {
    return;
  }
  const WAVEFORMATEX format{.wFormatTag = WAVE_FORMAT_IEEE_FLOAT,
                            .nChannels = static_cast<WORD>(clip.channels),
                            .nSamplesPerSec = SOUND_SAMPLES_PER_SECOND,
                            .nAvgBytesPerSec = SOUND_SAMPLES_PER_SECOND * BYTES_PER_SAMPLE * clip.channels,
                            .nBlockAlign = static_cast<WORD>(BYTES_PER_SAMPLE * clip.channels),
                            .wBitsPerSample = BITS_PER_SAMPLE,
                            .cbSize = 0};
  IXAudio2SourceVoice* voice = nullptr;
  if (FAILED(m_engine->CreateSourceVoice(&voice, &format, XAUDIO2_VOICE_NOPITCH)))
  {
    return;
  }
  m_music.reset(voice);
  const XAUDIO2_BUFFER buffer = WholeOf(clip, true);
  static_cast<void>(m_music->SetVolume(0.0f, XAUDIO2_COMMIT_NOW));
  if (FAILED(m_music->SubmitSourceBuffer(&buffer, nullptr)) || FAILED(m_music->Start(0, XAUDIO2_COMMIT_NOW)))
  {
    m_music.reset();
  }
}

void SoundDevice::SetMusicVolume(float _volume) noexcept
{
  if (m_music != nullptr)
  {
    static_cast<void>(m_music->SetVolume(std::clamp(_volume, 0.0f, 1.0f), XAUDIO2_COMMIT_NOW));
  }
}

void SoundDevice::SetVolume(float _volume) noexcept
{
  if (m_output != nullptr)
  {
    static_cast<void>(m_output->SetVolume(std::clamp(_volume, 0.0f, 1.0f), XAUDIO2_COMMIT_NOW));
  }
}

} // namespace Neuron
