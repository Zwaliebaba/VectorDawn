#pragma once

#include "SoundClip.h"

#include <cstddef>
#include <cstdint>

namespace Game
{

/// The sounds of the fight. Each is one clip, made in code (ADR-021).
enum class CombatSound : std::uint8_t
{
  PulseRifleShot,
  AutorifleShot,
  Hit,
  ShieldBreak,
  Death
};

inline constexpr std::size_t COMBAT_SOUND_COUNT = 5;

/// Make a sound's clip. The same sound comes out the same every time on one build of the program;
/// it starts and ends in silence, and its loudest sample is the same for every sound of a kind.
[[nodiscard]] Neuron::SoundClip MakeCombatSound(CombatSound _sound);

} // namespace Game
