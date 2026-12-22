# ADR-021 — Sound is XAudio2, and the MVP's sounds are made in code

Accepted on 2026-12-21, with the code that implements it. Partly superseded by [ADR-026](ADR-026-sound-in-three-dimensions.md): where a sound is placed, how it fades with distance, and how voices are shared.

## Context

[The MVP](../03-mvp.md) asks for gunfire and hit sounds, and its governing question is whether the gunfight feels good; a fight without sound cannot answer it. R14 closes the dependency list to the Windows SDK and three packages, and makes third-party content the owner's call, with a licence that travels with the bytes. There is no sound in the tree yet and no asset pipeline to bring one in.

[ADR-016](ADR-016-client-prediction-and-view.md) gives the client the fight as `Game::CombatEvent`s, each there for one step.

## Decision

**The engine**

- **`Neuron::SoundDevice` in `NeuronClient` plays sound through XAudio2 2.9**, which the Windows SDK installs and Windows 10 ships. No package is added. `SoundDevice.cpp` names `xaudio2.lib` and `ole32.lib` itself, as `GraphicsDevice.cpp` names its libraries, so no project file changes for it.
- **A clip is one channel of 32-bit float samples at 48,000 a second, held whole in memory** (`Neuron::SoundClip`). There is no streaming, no file format and no decoder.
- **Twenty-four voices, taken in turn.** A clip asked for when all are busy takes the place of the one that has played longest. Each playing has a volume, a place between the left and right speaker at equal power, and a pitch from a quarter to twice the clip's own.
- **A machine with nothing to play through is not a fault.** The device is then silent and every call does nothing, so the game starts on a virtual machine, on a CI runner, and with the headphones unplugged. The same goes for a call that fails later: a sound not heard is the whole of the damage. An output that is unplugged while the game runs is not found again until the game is started again.
- The device starts COM on its thread and ends it again, unless the thread already runs COM another way.
- One thread uses the device. XAudio2 mixes on a thread of its own.

**The game**

- **The MVP's five sounds are made in code** by `Game::MakeCombatSound` in `GameApp`: the pulse rifle's shot, the autorifle's shot, a hit, a shield breaking and a death. Each is a few sine tones and filtered hiss under an envelope. No recorded or licensed sound is in the tree, so nothing waits on a licence.
- They are made once, at start-up. Measured under clang on Linux, from the code as committed: 0.20, 0.16, 0.06, 0.50 and 0.80 seconds long, 1.72 seconds and 330 kilobytes in all.
- The hiss comes from a fixed seed, so a clip is the same on every run of one build. It is not promised to be the same bit for bit on another compiler: `sin` and `exp` are the library's.
- **`Game::CuesOf` turns a step's events into sounds, and touches no device**, so it is unit tested. The rules it holds:
  - The player's own shots, the hits they land and the hits they take are in the middle and are not quieter with distance. The camera of a third-person view is not where the soldier is, and the player's own rifle must not sound off to one side.
  - A hit the player lands is confirmed however far off, and higher for a hit to the head. A hit the player takes is the same clip, lower.
  - Everything else is half as loud at 12 meters, is not played past 160, and is put to the side it comes from, never wholly in one ear.
  - A shield the player breaks, and a soldier the player kills, is never quieter than a set least: that a shield went is the moment to change weapons.
  - A step starts at most twelve sounds, and keeps the loudest.
- **`Game::CombatAudio` is the part that needs a device**: it makes the clips, hands them over, and plays each step's cues.
- Every volume and distance above is a starting value in `SoundCue.h`, to be tuned by ear.

## What it forecloses

Nothing that a later ADR cannot reopen. What is not there today, and would each be a decision:

- Recorded sounds, and with them a file format, a loader and the owner's approval of a licence.
- Music, voices, and anything long enough to need streaming.
- Sound in three dimensions past left and right: height, behind against in front, reverberation, walls that muffle.
- A limiter. Many loud sounds at once can clip. The volumes are starting values, and nothing checks what they add up to.

## What it leaves open

- **Footsteps, the dash, bolts passing and bolts striking the ground.** None of them is an event the server sends. The first two can be made on the client from the snapshot; the last two need the protocol's owner.
- **Whether the sounds are any good.** They were written to tests of their shape, which is a falling tone, a crack over a thump, a tick, and were not heard by whoever wrote them: the machine they were written on has no sound output. `Design/` holds nothing about how the game should sound.
- A volume setting. `SoundDevice::SetVolume` is there and nothing calls it.
