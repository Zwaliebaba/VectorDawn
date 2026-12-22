# ADR-027 — Cover and ground muffle sound, and the open air has a reverb

Accepted on 2026-12-22, with the code that implements it. Step 2 of three after [ADR-026](ADR-026-sound-in-three-dimensions.md).

## Context

ADR-026 places a sound by direction and distance. A shot fired behind a box still sounded as if it were in the open, and every sound was dry. The owner decided on 2026-12-22 that cover and ground muffle sound, and that the MVP gets one outdoor reverb; the second against the recommendation put to him.

## Decision

**The game measures what is in the way; the engine applies it.** `Neuron::SoundDevice` knows nothing solid (R9). It is handed an `OcclusionProbe`, a function from the ears and a place to a number from 0 to 1, and `Game::CombatAudio` gives it one that asks the `Arena`.

**Two rays.** `Game::OcclusionBetween` casts one ray from the ears to the sound and one to a point half a meter above it, with `Arena::RayMeters`, which tests the ground and the cover. Neither blocked is 0, one is a half, both is 1. Each ray stops 0.3 m short of the sound, so that a hit on the face of cover is not hidden by that cover.

**Thirty times a second, and eased.** The device asks for each sounding placed voice at most every thirtieth of a second, and moves the applied value toward the measured one over 60 ms. A sound that starts behind something starts muffled, with nothing to ease from.

**What full occlusion does.** The sound that comes straight to the ears is half as loud, and its low-pass cutoff is a quarter of what distance alone gives it. What is sent to the reverb is not made quieter: behind cover a shot is heard more through the space around it.

**One reverb.** XAudio2's own reverb effect (`xaudio2fx.h`, the same library) on one voice that every placed voice feeds, started from the SDK's `XAUDIO2FX_I3DL2_PRESET_PLAIN` and giving out reverb only. How much of a sound goes to it rises with distance, from 0.15 within the full distance to 0.6 at the silent one, so a far sound is more of the space around it. Flat sounds send nothing. Where the reverb cannot be made the fight is heard dry.

## What this forecloses, and what it costs

- **Up to 48 rays, thirty times a second**, against the heightfield and the cover. Not measured; it belongs in the run record of ADR-023.
- **Not modelled**: sound bending around an edge, how thick the cover is, soldiers as obstacles.
- **The reverb is dulled with the direct sound**, because the low-pass sits on the voice before both. A filter for each send would undo that and is left out.
- **The HRTF effect's own surroundings stay on "outdoors"**, so there are two sources of room sound. If they fight, the effect's is the one to turn down.

## What was verified, and what was not

- The measure is unit tested against level ground, a wall, a wall just high enough, and a ridge in the ground: 8 tests in `GameAppTests`. The gain, the cutoff, the easing and the send are 3 more tests in `NeuronClientTests`.
- `XAudio2CreateReverb`, `ReverbConvertI3DL2ToNative`, the preset and `WetDryMix` are written from memory; the cloud machine's headers do not have them. The Windows build is the check.
- That the reverb takes two channels in and gives two out at the output's rate is from memory.
- Nothing here has been heard. Every number above is a starting value.
