#include "pch.h"

#include "BoltSound.h"

#include "SoundCue.h"
#include "Weapon.h"

#include <algorithm>

using namespace DirectX;

namespace Game
{

void BoltSounds::Follow(std::span<const CombatEffects::Bolt> _bolts, SoldierId _own, const Neuron::SoundListener& _listener,
                        const SoundTable& _table, std::vector<BoltSoundChange>& _outChanges)
{
  const SoundSetting& humSetting = _table.Of(SoundUse::BoltHum);
  const SoundSetting& strikeSetting = _table.Of(SoundUse::BoltStrike);
  _outChanges.clear();
  m_flyingNow.clear();
  for (const CombatEffects::Bolt& bolt : _bolts)
  {
    const XMVECTOR direction = XMLoadFloat3(&bolt.direction);
    if (!bolt.spent)
    {
      m_flyingNow.push_back(bolt.serial);
      if (bolt.source == _own)
      {
        continue;
      }
      BoltSoundChange hum{.kind = BoltSoundKind::Hum,
                          .serial = bolt.serial,
                          .emitter = {.volume = BOLT_HUM_VOLUME * humSetting.volume,
                                      .pitch = humSetting.pitch,
                                      .falloff = humSetting.falloff,
                                      .priority = FALL_PRIORITY}};
      XMStoreFloat3(&hum.emitter.positionMeters, CombatEffects::BoltHead(bolt));
      XMStoreFloat3(&hum.emitter.velocityMetersPerSecond, XMVectorScale(direction, PULSE_RIFLE.boltMetersPerSecond));
      if (Neuron::LoudnessOf(_listener, hum.emitter) > 0.0f)
      {
        _outChanges.push_back(hum);
      }
      continue;
    }
    // Spent. It strikes if it flew a frame ago and has reached the end the arena gave it.
    const bool flew = std::find(m_flying.begin(), m_flying.end(), bolt.serial) != m_flying.end();
    if (flew && bolt.endsOnSurface && !(bolt.drawnMeters < bolt.endMeters))
    {
      BoltSoundChange strike{.kind = BoltSoundKind::Strike,
                             .serial = bolt.serial,
                             .emitter = {.volume = BOLT_STRIKE_VOLUME * strikeSetting.volume,
                                         .pitch = strikeSetting.pitch,
                                         .falloff = strikeSetting.falloff,
                                         .priority = HIT_PRIORITY}};
      XMStoreFloat3(&strike.emitter.positionMeters, XMVectorAdd(XMLoadFloat3(&bolt.origin), XMVectorScale(direction, bolt.endMeters)));
      if (Neuron::LoudnessOf(_listener, strike.emitter) > 0.0f)
      {
        _outChanges.push_back(strike);
      }
    }
  }
  m_flying.swap(m_flyingNow);
}

} // namespace Game
