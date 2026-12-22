#pragma once

#include <DirectXMath.h>

#include "CombatEvent.h"
#include "Protocol.h"
#include "SoundCue.h"
#include "SoundSpace.h"
#include "SoundTable.h"

#include <span>
#include <vector>

namespace Game
{

// What bodies sound like as they move (ADR-039): feet landing, a dash, and a runner drawing back for a blow.
// None of it is on the wire as an event. It is read off the bodies as they are drawn, one frame after another.

// Starting values, to be tuned by ear. The distances are what holds without a `sounds.json`.

/// How far a body goes between two feet landing.
inline constexpr float SOLDIER_STRIDE_METERS = 1.5f;
inline constexpr float RUNNER_STRIDE_METERS = 1.1f;
/// A body that moved further than this in one frame did not walk there: it was put there.
inline constexpr float FARTHEST_STEP_IN_A_FRAME_METERS = 3.0f;
/// A body that rises or falls this much faster than it goes forward is in the air, and no foot lands.
inline constexpr float STEEPEST_WALK = 1.0f;

inline constexpr Neuron::SoundFalloff FOOTSTEP_FALLOFF{.fullMeters = 2.0f, .silentMeters = 35.0f};
inline constexpr Neuron::SoundFalloff DASH_FALLOFF{.fullMeters = 3.0f, .silentMeters = 60.0f};
/// The wind-up is the warning that a blow is coming, so it carries further than the steps that brought it.
inline constexpr Neuron::SoundFalloff RUNNER_WIND_UP_FALLOFF{.fullMeters = 5.0f, .silentMeters = 70.0f};
inline constexpr Neuron::SoundFalloff RUNNER_STRIKE_FALLOFF{.fullMeters = 4.0f, .silentMeters = 60.0f};

/// The player's own feet and dash, flat, and everyone else's before distance.
inline constexpr float OWN_FOOTSTEP_VOLUME = 0.25f;
inline constexpr float OTHER_FOOTSTEP_VOLUME = 0.7f;
inline constexpr float OWN_DASH_VOLUME = 0.5f;
inline constexpr float OTHER_DASH_VOLUME = 0.8f;
inline constexpr float RUNNER_WIND_UP_VOLUME = 1.0f;

/// Follows the bodies from one frame to the next and says what is to be heard of their moving.
class BodySounds
{
public:
  /// The sounds of this frame, for the player whose soldier is `_own`. `_bodies` is everyone that is drawn,
  /// the player's own soldier among them. Replaces `_outCues`. A body seen for the first time makes no
  /// sound, and neither does one that has fallen.
  void Follow(std::span<const SoldierView> _bodies, SoldierId _own, const Neuron::SoundListener& _listener, const SoundTable& _table,
              std::vector<SoundCue>& _outCues);

private:
  struct Body
  {
    SoldierId id = 0;
    DirectX::XMFLOAT3 feet{};
    float metersSinceStep = 0.0f;
    bool dashing = false;
    bool windingUp = false;
    bool seen = false; // in this frame
  };

  std::vector<Body> m_bodies;
};

} // namespace Game
