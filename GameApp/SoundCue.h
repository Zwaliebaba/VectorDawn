#pragma once

#include <DirectXMath.h>

#include "CombatEvent.h"
#include "CombatSound.h"
#include "SoundClip.h"

#include <cstddef>
#include <span>
#include <vector>

namespace Game
{

/// Who is listening, and from where. The ears are the camera's; `own` is the player's soldier, whose
/// own sounds are heard in the middle and at full strength wherever the camera is.
struct SoundListener
{
  SoldierId own = 0;
  DirectX::XMFLOAT3 positionMeters{};
  float yawRadians = 0.0f; // 0 faces +Z; a positive yaw turns right, toward +X
};

/// One sound to start: which clip, and how it is to be played.
struct SoundCue
{
  CombatSound sound = CombatSound::Hit;
  Neuron::SoundPlay play;
};

// Starting values, to be tuned by ear.

/// A sound this far from the listener is half as loud as one beside them.
inline constexpr float HALF_VOLUME_METERS = 12.0f;
/// Past this a sound is not played at all.
inline constexpr float HEARING_METERS = 160.0f;
/// How far to one side the furthest sound is put. Less than one, so that no sound is in one ear alone.
inline constexpr float WIDEST_PAN = 0.8f;
/// The player's own shots, and the shots of others before distance takes its share.
inline constexpr float OWN_SHOT_VOLUME = 0.55f;
inline constexpr float OTHER_SHOT_VOLUME = 0.7f;
/// The tick that says a shot of the player's landed. A hit to the head plays it higher.
inline constexpr float HIT_CONFIRMED_VOLUME = 0.6f;
inline constexpr float HEAD_HIT_PITCH = 1.5f;
/// The same clip, lower, for a shot that landed on the player.
inline constexpr float HIT_TAKEN_VOLUME = 0.9f;
inline constexpr float HIT_TAKEN_PITCH = 0.6f;
/// A hit between two others, before distance.
inline constexpr float OTHER_HIT_VOLUME = 0.4f;
/// A shield breaking and a soldier dying, before distance. When it is the player's doing it is never quieter than the second.
inline constexpr float FALL_VOLUME = 1.0f;
inline constexpr float OWN_DOING_LEAST_VOLUME = 0.6f;
/// The most sounds one step starts. When a step holds more, the loudest are kept.
inline constexpr std::size_t MAX_CUES_PER_STEP = 12;

/// How much of a sound made `_meters` away is left.
[[nodiscard]] float VolumeAt(float _meters) noexcept;

/// Where between the speakers a sound at `_position` belongs, from -WIDEST_PAN on the left to WIDEST_PAN on the right.
[[nodiscard]] float XM_CALLCONV PanOf(const SoundListener& _listener, DirectX::FXMVECTOR _position) noexcept;

/// The sounds of one step's events, loudest first when there are too many. Replaces `_outCues`.
void CuesOf(std::span<const CombatEvent> _events, const SoundListener& _listener, std::vector<SoundCue>& _outCues);

} // namespace Game
