# Sounds and music (.wav)

The sounds of [the MVP](../../03-mvp.md)'s fight and the music for the hub and the walk out, written to `VectorDawn/Assets/Sounds` by
[`tools/build.py`](tools/build.py). The game reads them through `VectorDawn/Assets/Sounds/sounds.json`, which says which file is
played for what, how loud, how high and how far it carries ([ADR-038](../../ADR/ADR-038-sound-files-and-their-table.md)). A sound
without a file is still made in code ([ADR-021](../../ADR/ADR-021-sound.md)).

The owner decided on 2026-12-22 (*Decided*): sounds are WAV files in `Assets/Sounds`; the style is printed machines; music plays in the hub
and on the walk out and is silent in fights. The rest of this page is *Proposed*.

## Style

Printed, not built, as in the [style guide](../Style/README.md). Clean and hard-edged, with no recorded gunfire and no rumble for its own sake.

- **Energy is a tone, metal is a clank.** A bolt falls in pitch, a shield rings like glass, a slug cracks, and plating answers like a struck slab.
  Bolts break shields and slugs break plating, so a player should hear which layer a shot met.
- **The tonal sounds sit near D**, the key of the music.
- **Misprints are printing errors:** one sound repeated, with a copy missing. The runner is the first: its wind-up is one rasp five times, and the fourth is missing.

## Files

Effects are one channel, music is two. All are 48 kHz and 16-bit PCM. Effects are dry, because the engine adds direction, distance and reverb.

| File | Length | What it is | In `sounds.json` |
|---|---|---|---|
| `PulseShot1`–`3` | 0.34 s | The pulse rifle | `PulseRifleShot` |
| `AutorifleShot1`–`3` | 0.30 s | The autorifle | `AutorifleShot` |
| `HitShield1`–`3` | 0.22 s | A shot landing on a shield | `HitShield` |
| `HitPlating1`–`3` | 0.20 s | A shot landing on plating | `HitPlating` |
| `ShieldBreak` | 0.85 s | A shield giving way | `ShieldBreak` |
| `Death` | 1.15 s | A frame losing power, then falling | `Death` |
| `BoltStrike1`–`3` | 0.24 s | A bolt ending on ground or cover | `BoltStrike` |
| `BoltHum` | 0.50 s, loop | A bolt in flight | `BoltHum` |
| `Footstep1`–`4` | 0.24 s | A boot on paving | `Footstep` |
| `Dash` | 0.45 s | The dash | `Dash` |
| `RunnerStep1`–`3` | 0.16 s | A runner's foot: two hard points and a thin plate | `RunnerStep` |
| `RunnerWindUp` | 0.50 s | A runner drawing back: a rasp five times, rising, the fourth missing | `RunnerWindUp` |
| `RunnerStrike` | 0.26 s | The blow through the air, and its edge | `RunnerStrike` |
| `CaseLatched` | 0.24 s | The case locking onto the harness: the hook, then the bolt | `CaseLatched` |
| `CaseReleased` | 0.24 s | The same lock the other way round and lower | `CaseReleased` |
| `PrinterActivation` | 1.50 s | A fabricator waking up: a relay drops, then two long passes, the second a fifth higher | `PrinterActivation` |
| `GeneratorAttacked` | 0.66 s | A generator being shut off: two notes that do not agree, twice over, each sagging | `GeneratorAttacked` |
| `MusicCalm` | 85.3 s, loop | Hub and walk out | `Music` (while nobody is being fought) |

The last four before the music are *Proposed* and wait for the owner's approval ([ADR-109](../../ADR/ADR-109-cues-that-say-danger.md)). `PrinterActivation` is
not heard yet: the server does not say where the pack comes from.

**Numbered files are versions of one sound.** Play a random one, never the same twice running. The autorifle fires ten times a second, and one
clip repeated at that rate sounds like a machine and not like shots.

**The two loops run round without a seam.** Play them whole, from the first sample to the last. The music lasts about as long as the longest run from
the hub to a site, 79 seconds in [the first outing](../../04-first-outing.md).

## What the code still needs

- Feet that follow the animation: today a foot is heard for every stride covered ([ADR-039](../../ADR/ADR-039-the-sounds-of-bodies.md)).
- The music is 33 MB as float samples in memory. Streaming it is for when there is more than one piece.

## Changing them

    pip install numpy scipy
    python Design/Art/Sound/tools/build.py

The seeds are fixed, and two runs on one machine gave identical files. A new file also goes into `VectorDawn.vcxproj` and its `.filters`, and into `sounds.json`.

## What was and was not checked

Peaks, frequency balance, and that the two loops close were measured. **Whoever made them cannot hear them.** Whether they are good is for the owner's ears,
and none has been heard in the game.
