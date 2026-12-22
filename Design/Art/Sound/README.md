# Sounds and music (.wav)

The sounds of [the MVP](../../03-mvp.md)'s fight and the music for the hub and the walk out, written to `VectorDawn/Assets/Sounds` by
[`tools/build.py`](tools/build.py). **The game does not load them yet.** It still makes its sounds in code
([ADR-021](../../ADR/ADR-021-sound.md)); the loader and its ADR belong to the code.

The owner decided on 2026-12-22 (*Decided*): sounds are WAV files in `Assets/Sounds`; the style is printed machines; music plays in the hub
and on the walk out and is silent in fights. The rest of this page is *Proposed*.

## Style

Printed, not built, as in the [style guide](../Style/README.md). Clean and hard-edged, with no recorded gunfire and no rumble for its own sake.

- **Energy is a tone, metal is a clank.** A bolt falls in pitch, a shield rings like glass, a slug cracks, and plating answers like a struck slab.
  Bolts break shields and slugs break plating, so a player should hear which layer a shot met.
- **The tonal sounds sit near D**, the key of the music.
- **Misprints are printing errors:** one sound repeated, with a copy missing. None is in this set.

## Files

Effects are one channel, music is two. All are 48 kHz and 16-bit PCM. Effects are dry, because the engine adds direction, distance and reverb.

| File | Length | What it is | In the code today |
|---|---|---|---|
| `PulseShot1`–`3` | 0.34 s | The pulse rifle | `PulseRifleShot` |
| `AutorifleShot1`–`3` | 0.30 s | The autorifle | `AutorifleShot` |
| `HitShield1`–`3` | 0.22 s | A shot landing on a shield | `Hit`, for both layers |
| `HitPlating1`–`3` | 0.20 s | A shot landing on plating | `Hit`, for both layers |
| `ShieldBreak` | 0.85 s | A shield giving way | `ShieldBreak` |
| `Death` | 1.15 s | A frame losing power, then falling | `Death` |
| `BoltStrike1`–`3` | 0.24 s | A bolt ending on ground or cover | `BoltStrike` |
| `BoltHum` | 0.50 s, loop | A bolt in flight | `MakeBoltHum` |
| `Footstep1`–`4` | 0.24 s | A boot on paving | Nothing |
| `Dash` | 0.45 s | The dash | Nothing |
| `MusicCalm` | 85.3 s, loop | Hub and walk out | Nothing |

**Numbered files are versions of one sound.** Play a random one, never the same twice running. The autorifle fires ten times a second, and one
clip repeated at that rate sounds like a machine and not like shots.

**The two loops run round without a seam.** Play them whole, from the first sample to the last. The music lasts about as long as the longest run from
the hub to a site, 79 seconds in [the first outing](../../04-first-outing.md).

## What the code needs

- A WAV reader, and a clip with two channels for the music. `Neuron::SoundClip` holds one channel.
- Which layer a shot met. `CombatEvent` does not say it, so the two hit sounds cannot be told apart yet.
- A fade of the music, out when a fight starts and in when it is over.
- The music is 16 MB as 16-bit and 33 MB as float samples in memory. Streaming it is a choice for the loader's ADR.

## Changing them

    pip install numpy scipy
    python Design/Art/Sound/tools/build.py

The seeds are fixed, and two runs on one machine gave identical files. A new file also goes into `VectorDawn.vcxproj` and its `.filters`.

## What was and was not checked

Peaks, frequency balance, and that the two loops close were measured. **Whoever made them cannot hear them.** Whether they are good is for the owner's ears,
and none has been played in the game.
