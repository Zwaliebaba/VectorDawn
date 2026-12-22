#pragma once

#include <DirectXMath.h>

#include "CombatEvent.h"
#include "SoundClip.h"
#include "SoundSpace.h"
#include "SoundTable.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace Game
{

/// One sound to start. It is either flat, for what the player's own soldier does and suffers, or placed
/// in the world, for everything else (ADR-026).
struct SoundCue
{
  SoundUse sound = SoundUse::HitPlating;
  bool placed = false;
  Neuron::SoundPlay flat;       // read when it is not placed
  Neuron::SoundEmitter emitter; // read when it is
};

// Starting values, to be tuned by ear. The distances are what holds without a `sounds.json` (ADR-038);
// the volumes and pitches are what the moment calls for, and the table's own are multiplied onto them.

/// How far each kind of sound carries. Gunfire says where the fight is, across the whole chunk; a shield
/// or a soldier going is worth hearing at a distance; a hit between two others is the detail of a fight nearby.
inline constexpr Neuron::SoundFalloff SHOT_FALLOFF{.fullMeters = 8.0f, .silentMeters = 250.0f};
inline constexpr Neuron::SoundFalloff FALL_FALLOFF{.fullMeters = 6.0f, .silentMeters = 150.0f};
inline constexpr Neuron::SoundFalloff HIT_FALLOFF{.fullMeters = 4.0f, .silentMeters = 60.0f};
/// Which sound keeps its voice when there are too many. A higher one wins.
inline constexpr std::uint8_t HIT_PRIORITY = 0;
inline constexpr std::uint8_t SHOT_PRIORITY = 1;
inline constexpr std::uint8_t FALL_PRIORITY = 2;
/// The player's own shots, and the shots of others before distance takes its share.
inline constexpr float OWN_SHOT_VOLUME = 0.55f;
inline constexpr float OTHER_SHOT_VOLUME = 0.9f;
/// The tick that says a shot of the player's landed. A hit to the head plays it higher.
inline constexpr float HIT_CONFIRMED_VOLUME = 0.6f;
inline constexpr float HEAD_HIT_PITCH = 1.5f;
/// The same clip, lower, for a shot that landed on the player.
inline constexpr float HIT_TAKEN_VOLUME = 0.9f;
inline constexpr float HIT_TAKEN_PITCH = 0.6f;
/// A hit between two others, before distance.
inline constexpr float OTHER_HIT_VOLUME = 0.6f;
/// A runner's blow, before distance.
inline constexpr float RUNNER_STRIKE_VOLUME = 0.9f;
/// A shield breaking and a soldier dying, before distance.
inline constexpr float FALL_VOLUME = 1.0f;
/// When it is the player's doing, the same sound is also heard flat, at once and this loud, however far off
/// it happened: it is the moment to change weapons.
inline constexpr float OWN_DOING_VOLUME = 0.35f;
/// The most sounds one step starts. When a step holds more, the player's own are kept, and then the loudest.
inline constexpr std::size_t MAX_CUES_PER_STEP = 12;
/// How high above the feet the ears are: the middle of the head.
inline constexpr float EAR_HEIGHT_METERS = 1.67f;

/// The ears of a soldier that stands at `_feet`, turned the way the camera looks. The camera hangs some
/// meters behind the soldier; sounds are placed around the body the player steers, not around the camera.
[[nodiscard]] Neuron::SoundListener XM_CALLCONV ListenerAt(DirectX::FXMVECTOR _feet, DirectX::FXMVECTOR _velocity, float _yawRadians,
                                                           float _pitchRadians) noexcept;

/// A check for the ears: one tick after another, first in a level circle around the head that starts ahead
/// and goes round by the right, then in an arc from ahead over the top to behind.
inline constexpr std::size_t CIRCLE_LEVEL_STOPS = 12;
inline constexpr std::size_t CIRCLE_OVERHEAD_STOPS = 5;
inline constexpr std::size_t CIRCLE_STOPS = CIRCLE_LEVEL_STOPS + CIRCLE_OVERHEAD_STOPS;
inline constexpr float CIRCLE_METERS = 4.0f;
inline constexpr float CIRCLE_STOP_SECONDS = 0.35f;

/// Where stop `_stop` of that check is for these ears.
[[nodiscard]] DirectX::XMFLOAT3 CircleStopAt(const Neuron::SoundListener& _listener, std::size_t _stop) noexcept;

/// The sounds of one step's events for the player whose soldier is `_own`, each as loud, as high and
/// carrying as far as `_table` says for its use. Replaces `_outCues`.
void CuesOf(std::span<const CombatEvent> _events, SoldierId _own, const Neuron::SoundListener& _listener, const SoundTable& _table,
            std::vector<SoundCue>& _outCues);

} // namespace Game
