# ADR-029 — A bolt in flight hums, and strikes what it ends on

Accepted on 2026-12-22, with the code that implements it. Step 3 of three after [ADR-026](ADR-026-sound-in-three-dimensions.md) and [ADR-028](ADR-028-occlusion-and-reverb.md).

## Context

A pulse bolt flies at 120 m/s and had no sound between the shot and the hit. It is the one thing in the fight fast enough for a shift in pitch to be heard, and the one sound that tells a player a shot just missed. The owner decided on 2026-12-22 that bolts get a sound.

A bolt in flight is not on the wire. [ADR-025](ADR-025-combat-effects-and-sides.md) already flies each one on the client from the event that says it was fired, for its light.

## Decision

**The sound follows the bolt as it is drawn.** `Game::BoltSounds` reads `CombatEffects::Bolts()` once a frame and does not fly bolts a second time. What is heard is then where the light is, with the same head start over the server that ADR-025 gives the picture. For that each `CombatEffects::Bolt` gains a `serial`, counted up as bolts are made: two bolts of one soldier standing still are otherwise the same in every field.

**Other soldiers' bolts hum; the player's own do not.** Each bolt of another soldier that is in flight and within 45 m is a looping sound that moves with the bolt at the bolt's speed, so it is heard to come, pass and go, higher before and lower after. The player's own bolts only ever fly away from the ears.

**A bolt that ends on the ground or on cover strikes**, whoever fired it: one short sound at that place, delayed by its distance like any placed sound. A bolt that dies at its reach or stops on a soldier does not strike; the second already has its hit.

**The engine gains sounds that go on.** `SoundDevice::PlayLoopAt` starts a clip that plays round and round and returns a `SoundHandle`; `Move` and `Stop` take it. A handle is a voice and that voice's count, so it stops meaning anything the moment the voice is given to another sound.

**A hum is not delayed.** It starts at once and is where the bolt is now. A hum is heard within 45 m, where the delay would be at most 0.13 s, and a sound that trails its own light by that much reads as a fault.

**A hum can lose its voice and get one back.** It has the priority of a shield breaking. When there is no voice for it the game asks again each frame, and that is not counted as a sound refused.

**No hum is left hanging.** A hum that this frame's bolts do not name is stopped, and so is every hum in a frame where nothing was said about bolts at all, which is a frame that was not drawn.

## What this forecloses, and what it costs

- **Stopping a hum can click.** XAudio2 has no fade on stop. A hum ends under a hit or a strike, or out of hearing, which is where a click is least heard.
- **The hum is one clip for every bolt**, a quarter of a second made of tones that each fit a whole number of times, so that it runs round without a step.
- **Up to 24 hums**, as many as there are placed voices, each with its HRTF effect and its two rays. Not measured.

## What was verified, and what was not

- Which bolts hum, where, how fast, and when one strikes: 10 tests in `GameAppTests`. The hum's clip and the strike's: 3 more.
- The looping, the moving and the stopping in `SoundDevice` are not unit tested: they need a sound output.
- Nothing here has been heard.

## A number that moved

The decision on occlusion and reverb merged as ADR-027 minutes after the effect textures did under the same number. It is ADR-028 from this change on.
