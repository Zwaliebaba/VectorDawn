#include "pch.h"

#include "SoundDevice.h"

#include <objbase.h>

#include <algorithm>
#include <array>
#include <new>
#include <utility>

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "xaudio2.lib")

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
  if (!TryStart())
  {
    m_voices.clear();
    m_output.reset();
    m_engine.Reset();
  }
}

// Stop the engine before the voices go, so that none is destroyed while it is being mixed.
SoundDevice::~SoundDevice()
{
  if (m_engine != nullptr)
  {
    m_engine->StopEngine();
  }
}

bool SoundDevice::TryStart() noexcept
{
  if (FAILED(XAudio2Create(m_engine.GetAddressOf(), 0, XAUDIO2_DEFAULT_PROCESSOR)))
  {
    return false;
  }

  // The system's default output, at the channels and the rate it runs at.
  IXAudio2MasteringVoice* output = nullptr;
  if (FAILED(m_engine->CreateMasteringVoice(&output)))
  {
    return false;
  }
  m_output.reset(output);

  XAUDIO2_VOICE_DETAILS details{};
  m_output->GetVoiceDetails(&details);
  m_outputChannels = std::min<std::uint32_t>(details.InputChannels, XAUDIO2_MAX_AUDIO_CHANNELS);

  try
  {
    m_voices.reserve(VOICE_COUNT);
    for (std::size_t index = 0; index < VOICE_COUNT; ++index)
    {
      IXAudio2SourceVoice* voice = nullptr;
      if (FAILED(m_engine->CreateSourceVoice(&voice, &CLIP_FORMAT, 0, HIGHEST_SOUND_PITCH)))
      {
        return false;
      }
      m_voices.emplace_back(voice);
    }
  }
  catch (const std::bad_alloc&)
  {
    return false;
  }
  return true;
}

std::size_t SoundDevice::AddClip(SoundClip _clip)
{
  m_clips.push_back(std::move(_clip));
  return m_clips.size() - 1;
}

IXAudio2SourceVoice* SoundDevice::TakeVoice() noexcept
{
  // A voice that has played out, or else the one whose turn it is: with the voices taken in turn,
  // that is the one that has been playing longest.
  for (std::size_t tried = 0; tried < m_voices.size(); ++tried)
  {
    const std::size_t index = (m_nextVoice + tried) % m_voices.size();
    XAUDIO2_VOICE_STATE state{};
    m_voices[index]->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
    if (state.BuffersQueued == 0)
    {
      m_nextVoice = (index + 1) % m_voices.size();
      return m_voices[index].get();
    }
  }
  IXAudio2SourceVoice* const voice = m_voices[m_nextVoice].get();
  m_nextVoice = (m_nextVoice + 1) % m_voices.size();
  // Results are not looked at from here on: a sound that fails to play is a sound not heard, and nothing more.
  static_cast<void>(voice->Stop(0, XAUDIO2_COMMIT_NOW));
  static_cast<void>(voice->FlushSourceBuffers());
  return voice;
}

void SoundDevice::Play(std::size_t _clip, const SoundPlay& _play) noexcept
{
  if (m_voices.empty() || _clip >= m_clips.size() || m_clips[_clip].samples.empty())
  {
    return;
  }
  const SoundClip& clip = m_clips[_clip];
  IXAudio2SourceVoice* const voice = TakeVoice();

  // The first two channels of the output are the left and the right speaker. Any others stay silent.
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

  const XAUDIO2_BUFFER buffer{.Flags = XAUDIO2_END_OF_STREAM,
                              .AudioBytes = static_cast<UINT32>(clip.samples.size() * BYTES_PER_SAMPLE),
                              .pAudioData = reinterpret_cast<const BYTE*>(clip.samples.data()),
                              .PlayBegin = 0,
                              .PlayLength = 0,
                              .LoopBegin = 0,
                              .LoopLength = 0,
                              .LoopCount = 0,
                              .pContext = nullptr};
  static_cast<void>(voice->SetOutputMatrix(nullptr, 1, m_outputChannels, levels.data(), XAUDIO2_COMMIT_NOW));
  static_cast<void>(voice->SetVolume(std::clamp(_play.volume, 0.0f, 1.0f), XAUDIO2_COMMIT_NOW));
  static_cast<void>(voice->SetFrequencyRatio(std::clamp(_play.pitch, LOWEST_SOUND_PITCH, HIGHEST_SOUND_PITCH), XAUDIO2_COMMIT_NOW));
  if (SUCCEEDED(voice->SubmitSourceBuffer(&buffer, nullptr)))
  {
    static_cast<void>(voice->Start(0, XAUDIO2_COMMIT_NOW));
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
