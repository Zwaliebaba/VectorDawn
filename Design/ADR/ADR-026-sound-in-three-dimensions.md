# ADR-026 — Sound in three dimensions, for headphones

Accepted on 2026-12-22, with the code that implements it. Supersedes the parts of [ADR-021](ADR-021-sound.md) named below. Step 1 of three; occlusion with reverb, and bolts that can be heard, follow in ADRs of their own if they decide anything new.

## Context

ADR-021 put a sound between the left and the right speaker and faded it with distance, both worked out in `Game::CuesOf`. That says which side a shot is on and nothing more: not whether it is ahead or behind, not whether it is above.

The owner asked for 3D sound on XAudio2, and plays on stereo headphones. On two channels a channel-based mix, X3DAudio's included, can only do left and right. What tells ahead from behind on headphones is a head-related transfer function, and XAudio2 2.9 ships one in the Windows SDK: the HRTF effect of `hrtfapoapi.h`.

The owner decided seven points on 2026-12-22, each on its own card: the HRTF effect with plain stereo as fallback, accepting about 11 ms more delay; all three steps; the ears at the soldier's head with the camera's facing; occlusion against cover and ground; bolt sounds; sound delayed over distance; and one outdoor reverb. The last two went against the recommendation put to him.

## Decision

**The engine places sounds; the game says what sounds and where.** `Neuron::SoundDevice` gains a listener, `PlayAt(clip, SoundEmitter)` and `Update(seconds)`. The arithmetic is in `SoundSpace.h` and `SoundVoices.h`, which need no sound output and are tested everywhere. Nothing in `NeuronClient` names a soldier or an event (R9).

**Direction comes from the HRTF effect.** Each of 24 placed voices feeds a voice of its own that carries one effect instance, one channel in and two out, as Microsoft's sample does. The engine is created with `XAUDIO2_1024_QUANTUM` and the output is asked for as two channels at 48 kHz, which is what the effect requires. The effect is given each sound's direction in its own right-handed frame, `HeadSpaceOf`.

**Loudness over distance is ours, not the effect's.** The effect fades a sound with distance by a rule of its own. Every sound is handed to it one meter away in its true direction, where that rule does nothing, and the fade is `GainAt` over the emitter's `SoundFalloff`. One curve then holds on both paths.

**Plain stereo is the fallback.** Where the engine refuses the long blocks, the output is not two channels at 48 kHz, or an effect cannot be made, placed sounds are put between left and right by `PanOf`. The same path can be chosen while running (`SetHeadRelated`, F3 in the executable), to hear what the effect adds, and it is what speakers need.

**X3DAudio is not used.** With the effect taking direction, what was left for X3DAudio was the doppler ratio, a gain curve and a filter coefficient. Those are forty lines of arithmetic in `SoundSpace.cpp`, tested on any machine, and the same on both paths. The design put to the owner kept X3DAudio and said it could stand without it; this is the place that records it went.

**A far sound is duller.** Placed voices carry XAudio2's voice filter as a low-pass, from wide open within the full distance down to 1.8 kHz at the silent one.

**Sound takes time to arrive.** A placed sound starts `distance / 343` seconds after it is made, measured from where the ears were then, and keeps the place it was made at. It waits in a list of 64; the quietest is dropped when one more arrives. A sound under 20 ms away starts at once. Flat sounds are never delayed.

**Pitch follows movement.** `DopplerOf` is the classic ratio, kept between 0.5 and 2. Nothing moves fast enough to hear it until bolts have a sound.

**The player's own sounds stay flat.** Own shots, hits landed, hits taken, own shield and own death play on 8 flat voices, at once and in the middle, as ADR-021 said. A shield or a kill that is the player's doing is heard twice: placed, from where it happened and when it arrives, and flat, at once and quietly, because it is the cue to change weapons.

**Voices give way by importance.** A new sound takes a free voice, or else the busy one of the lowest priority, then the quietest as heard, then the oldest. It never takes a voice of a higher priority, and when it would itself be the quietest of its equals it is the one not played. A placed sound never takes a flat voice. `SoundDevice::Counts()` reports the most voices in use at once, voices taken and sounds refused.

**The ears are the soldier's.** `Game::ListenerAt` puts them 1.67 m above the feet, facing the way the camera looks.

## What is superseded in ADR-021

- Pan and distance fade computed in `Game::CuesOf`: now the engine's.
- 24 voices taken in turn by age: now 8 flat and 24 placed, taken by priority and loudness.
- "A shield the player breaks is never quieter than a set least": now the flat layer.
- "Sound in three dimensions past left and right" as a thing not there.

Everything else in ADR-021 stands: XAudio2 2.9 from the SDK, mono float clips at 48 kHz made in code, a silent device where there is no output, at most 12 new sounds a step.

## What this forecloses, and what it costs

- **Every sound is about 11 ms later**, the flat ones included: the engine mixes 1024 samples at a time and no longer 480.
- **Windows spatial sound must be off.** With Windows Sonic or Atmos for Headphones on, an already binaural mix is processed again.
- **Speakers get plain stereo.** Nothing drives a 5.1 or 7.1 layout.
- **A waiting sound starts on a frame**, so it can be one frame late.
- **Taking a voice can click.** XAudio2 has no fade on stop.
- **`hrtfapo.lib` is linked** beside `xaudio2.lib`. Both are the Windows SDK's (R14).

## What was verified, and what was not

- The arithmetic, the choice of a voice, the waiting list and the cues are unit tested: 27 tests in `NeuronClientTests`, 18 in `GameAppTests`.
- `XAUDIO2_1024_QUANTUM`, the output at two channels and 48 kHz, and the effect on a voice of its own are written from memory of Microsoft's sample. Microsoft's page for `XAudio2Create` does not list the flag. The first build on Windows is the check that it exists.
- The axes of the effect's frame are from memory: +X right, +Y up, -Z ahead. Microsoft's page says only that it is right-handed. The owner has checked them by ear, with a tick that went around the head and over it on F4, and that check is taken out again.
- That "one meter away" is where the effect's own fade is none is an assumption. If it is wrong every placed sound is evenly too loud or too quiet against the fallback, which F3 shows.
- Nothing here has been heard. Every volume, distance and cutoff is a starting value.
