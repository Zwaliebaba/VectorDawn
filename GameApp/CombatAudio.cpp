#include "pch.h"

#include "CombatAudio.h"

#include "SoundOcclusion.h"
#include "WavFile.h"

#include <algorithm>
#include <optional>
#include <utility>

namespace Game
{

namespace
{

// The sound the code makes for a use that has no file. Music has none: without its file there is no music.
[[nodiscard]] Neuron::SoundClip MadeInCode(SoundUse _use)
{
  switch (_use)
  {
  case SoundUse::PulseRifleShot:
    return MakeCombatSound(CombatSound::PulseRifleShot);
  case SoundUse::AutorifleShot:
    return MakeCombatSound(CombatSound::AutorifleShot);
  case SoundUse::HitShield:
  case SoundUse::HitPlating:
    return MakeCombatSound(CombatSound::Hit);
  case SoundUse::ShieldBreak:
    return MakeCombatSound(CombatSound::ShieldBreak);
  case SoundUse::Death:
    return MakeCombatSound(CombatSound::Death);
  case SoundUse::BoltStrike:
    return MakeCombatSound(CombatSound::BoltStrike);
  case SoundUse::BoltHum:
    return MakeBoltHum();
  // Nothing in the code makes these: without their files they are not heard.
  case SoundUse::Music:
  case SoundUse::Footstep:
  case SoundUse::Dash:
  case SoundUse::RunnerStep:
  case SoundUse::RunnerWindUp:
  case SoundUse::RunnerStrike:
  case SoundUse::CaseLatched:
  case SoundUse::CaseReleased:
  case SoundUse::PrinterActivation:
  case SoundUse::GeneratorAttacked:
    break;
  }
  return {};
}

} // namespace

CombatAudio::CombatAudio(Neuron::SoundDevice& _device, const Arena& _arena, SoundTable _table, const std::filesystem::path& _directory)
  : m_device(&_device),
    m_arena(&_arena),
    m_table(std::move(_table)),
    m_dice(std::random_device{}())
{
  m_device->SetOcclusionProbe(
    [arena = &_arena](const DirectX::XMFLOAT3& _earsMeters, const DirectX::XMFLOAT3& _placeMeters)
    { return OcclusionBetween(*arena, DirectX::XMLoadFloat3(&_earsMeters), DirectX::XMLoadFloat3(&_placeMeters)); });
  for (std::size_t index = 0; index < SOUND_USE_COUNT; ++index)
  {
    AddClipsOf(static_cast<SoundUse>(index), _directory);
  }
  // The music goes round from the start, unheard until it is calm.
  const Clips& music = m_clips[static_cast<std::size_t>(SoundUse::Music)];
  if (!music.clips.empty())
  {
    m_device->PlayMusic(music.clips.front());
  }
}

void CombatAudio::AddClipsOf(SoundUse _use, const std::filesystem::path& _directory)
{
  Clips& clips = m_clips[static_cast<std::size_t>(_use)];
  for (const std::string& file : m_table.Of(_use).files)
  {
    std::optional<Neuron::SoundClip> clip = _directory.empty() ? std::nullopt : Neuron::LoadWav(_directory / file);
    if (!clip.has_value())
    {
      m_problems.push_back(file + ": not found, or not a WAV of 16 bits or float at 48 kHz");
    }
    else if (_use != SoundUse::Music && clip->channels != 1)
    {
      m_problems.push_back(file + ": has two channels, and a sound that is given a place has one");
    }
    else
    {
      clips.clips.push_back(m_device->AddClip(std::move(*clip)));
    }
  }
  if (clips.clips.empty())
  {
    Neuron::SoundClip made = MadeInCode(_use);
    if (!made.samples.empty())
    {
      clips.clips.push_back(m_device->AddClip(std::move(made)));
    }
  }
}

std::size_t CombatAudio::NextClipOf(SoundUse _use) noexcept
{
  Clips& clips = m_clips[static_cast<std::size_t>(_use)];
  if (clips.clips.empty())
  {
    return static_cast<std::size_t>(-1); // the device plays nothing for a clip it does not have
  }
  clips.last = NextVariant(clips.clips.size(), clips.last, static_cast<std::uint32_t>(m_dice()));
  return clips.clips[clips.last];
}

float CombatAudio::SpreadPitchOf(SoundUse _use, float _pitch) noexcept
{
  const float spread = m_table.Of(_use).pitchSpread;
  if (!(spread > 0.0f))
  {
    return _pitch;
  }
  // From -1 to 1.
  const float roll = static_cast<float>(m_dice() % 2001U) / 1000.0f - 1.0f;
  return _pitch * (1.0f + spread * roll);
}

void CombatAudio::Update(const Neuron::SoundListener& _listener, float _secondsPassed)
{
  m_listener = _listener;
  if (m_device->IsSilent())
  {
    return;
  }
  // A frame in which nobody said where the bolts are is a frame in which nothing is drawn: no hum is left hanging.
  if (!m_followedBolts)
  {
    StopHums();
  }
  m_followedBolts = false;
  m_device->SetListener(_listener);
  // The music is for when nobody is being fought: it goes with the first shot and returns when the shots have stopped.
  m_secondsSinceFight = std::min(m_secondsSinceFight + _secondsPassed, MUSIC_CALM_AFTER_SECONDS);
  m_musicLevel = MusicLevelAfter(m_musicLevel, IsCalmAfter(m_secondsSinceFight), _secondsPassed);
  m_device->SetMusicVolume(m_musicLevel * m_table.Of(SoundUse::Music).volume);
  m_device->Update(_secondsPassed);
}

void CombatAudio::Play(std::span<const CombatEvent> _events, SoldierId _own)
{
  if (m_device->IsSilent())
  {
    return;
  }
  if (!_events.empty())
  {
    m_secondsSinceFight = 0.0f;
  }
  CuesOf(_events, _own, m_listener, m_table, m_cues);
  PlayCues();
}

void CombatAudio::PlayCues()
{
  for (SoundCue& cue : m_cues)
  {
    const std::size_t clip = NextClipOf(cue.sound);
    if (cue.placed)
    {
      cue.emitter.pitch = SpreadPitchOf(cue.sound, cue.emitter.pitch);
      m_device->PlayAt(clip, cue.emitter);
    }
    else
    {
      cue.flat.pitch = SpreadPitchOf(cue.sound, cue.flat.pitch);
      m_device->Play(clip, cue.flat);
    }
  }
}

void CombatAudio::FollowBodies(std::span<const SoldierView> _bodies, SoldierId _own)
{
  // Followed also while the device is silent, so that nothing is heard late when it is not.
  m_bodySounds.Follow(_bodies, _own, m_listener, m_table, m_cues);
  if (!m_device->IsSilent())
  {
    PlayCues();
  }
}

void CombatAudio::FollowDanger(const OrderBoard& _board, SoldierId _own, bool _isAlive, float _secondsPassed)
{
  // Where the pack comes from is not on the wire yet (ADR-109), so its alarm is told of nothing and stays silent.
  m_dangerSounds.Follow({.board = &_board, .own = _own, .isAlive = _isAlive, .secondsPassed = _secondsPassed}, *m_arena, m_listener,
                        m_table, m_cues);
  if (!m_device->IsSilent())
  {
    PlayCues();
  }
}

void CombatAudio::FollowBolts(std::span<const CombatEffects::Bolt> _bolts, SoldierId _own)
{
  m_followedBolts = true;
  if (m_device->IsSilent())
  {
    return;
  }
  m_boltSounds.Follow(_bolts, _own, m_listener, m_table, m_boltChanges);
  for (Hum& hum : m_hums)
  {
    hum.named = false;
  }
  for (BoltSoundChange& change : m_boltChanges)
  {
    if (change.kind == BoltSoundKind::Strike)
    {
      change.emitter.pitch = SpreadPitchOf(SoundUse::BoltStrike, change.emitter.pitch);
      m_device->PlayAt(NextClipOf(SoundUse::BoltStrike), change.emitter);
      continue;
    }
    const auto known = std::find_if(m_hums.begin(), m_hums.end(), [&change](const Hum& _hum) { return _hum.serial == change.serial; });
    if (known != m_hums.end() && m_device->IsSounding(known->sound))
    {
      m_device->Move(known->sound, change.emitter);
      known->named = true;
      continue;
    }
    // New, or it lost its voice to something louder: ask for one. Without one it is asked for again next frame.
    const Neuron::SoundHandle sound = m_device->PlayLoopAt(NextClipOf(SoundUse::BoltHum), change.emitter);
    if (known != m_hums.end())
    {
      known->sound = sound;
      known->named = true;
    }
    else
    {
      m_hums.push_back({.serial = change.serial, .sound = sound, .named = true});
    }
  }
  // A hum that no bolt named has ended: the bolt hit, struck, died or flew out of hearing.
  for (const Hum& hum : m_hums)
  {
    if (!hum.named)
    {
      m_device->Stop(hum.sound);
    }
  }
  std::erase_if(m_hums, [](const Hum& _hum) { return !_hum.named; });
}

void CombatAudio::StopHums() noexcept
{
  for (const Hum& hum : m_hums)
  {
    m_device->Stop(hum.sound);
  }
  m_hums.clear();
}

} // namespace Game
