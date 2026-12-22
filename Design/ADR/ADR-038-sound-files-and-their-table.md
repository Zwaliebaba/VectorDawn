# ADR-038 — Sounds are files, and a table says which is played for what

Accepted on 2026-12-22, with the code that implements it. It builds on [ADR-021](ADR-021-sound.md), which made every sound in code, and on the three decisions about sound in space ([ADR-026](ADR-026-sound-in-three-dimensions.md), [ADR-028](ADR-028-occlusion-and-reverb.md), [ADR-029](ADR-029-bolts-that-can-be-heard.md)).

## Context

`VectorDawn/Assets/Sounds` holds 23 effects and one piece of music as WAV files, made by `Design/Art/Sound/tools/build.py`. The game did not read them. The owner asked on 2026-12-22 that it does, and for a `sounds.json` that says which sound is used for what, with its settings.

## Decision

**`Assets/Sounds/sounds.json` maps each use to its files.** A use is something the code plays: `PulseRifleShot`, `AutorifleShot`, `HitShield`, `HitPlating`, `ShieldBreak`, `Death`, `BoltStrike`, `BoltHum`, `Music`. For each the table gives:

| Setting | Meaning |
|---|---|
| `files` | One or more `.wav` in the same folder. With several, one is picked each time and never the same twice running. |
| `volume` | Multiplied onto what the moment calls for, 0 to 2. The player's own shot is quieter than another's either way. |
| `pitch`, `pitchSpread` | The playing speed, 0.5 to 2, and how much each playing strays from it at random, up to 0.25. |
| `fullMeters`, `silentMeters` | How far the sound carries when it has a place. |

**What the table does not hold, and why.**

- *Whether a sound runs round.* That is what the code does with it: a bolt's hum has to run round and a shot must not. A switch in the table could only break one of them.
- *An equalizer.* The tone of a sound is made where the sound is made, in `build.py`, where it can be measured and heard on its own. The game already filters every placed sound by distance and by what stands in the way; a second filter for each sound on top would be work for the mixer on every voice, and two places to look when a sound is dull.
- *When a sound is heard, and its priority.* Those are rules of the game.

**Nothing in the table can stop the game.** A person edits it. Every mistake is collected as one line and written into the run report (`%TEMP%\VectorDawn-last-run.txt`); what cannot be read stays as the code has it. A use with no file that can be read is the sound ADR-021 made in code. Without the file of the music there is no music.

**A file is named, never pointed at.** A name is letters, digits, `_`, `-` and `.`, ends in `.wav` and does not start with a point. Nothing in the table leads out of the folder.

**The WAV reader takes what the tool writes and little more:** 16-bit whole numbers or 32-bit float, one or two channels, 48 kHz. Anything else is refused and reported; the game does not resample. A sound of the fight must have one channel, because it is given its place when played.

**JSON is read by a small reader of our own, `Neuron::ParseJson`, in NeuronCore.** About 300 lines: the whole of JSON as the standard has it, strict, no comments, nesting limited to 32. A package would have needed its own decision (R14), and `Windows.Data.Json` in the Windows SDK cannot be run by the tests that are built off Windows. A member named `note` is allowed anywhere in the table, since JSON has no comments.

**A hit says which layer it met.** `CombatEvent` gains `onShield`, set by the server when the shield took any of the hit. It shares the byte that held `toHead`; the protocol is version 7. Without it the two hit sounds could not be told apart, and the design wants a player to hear which layer a shot met.

**Music plays while nobody is being fought.** A client is not told that there is a fight, and "no enemy stands" is not it: the garrison of an order stands, asleep, for the whole walk out ([ADR-037](ADR-037-orders-and-the-terminal.md)). What the client does know is when something of a fight last happened. The music runs round from the start at no volume, goes in 1.5 seconds with the first shot, hit or fall of anyone, and comes up over 5 seconds once 8 seconds have passed without one. It has its own voice with two channels, no place, no reverb and no change of pitch. It is held whole in memory.

**AGENTS.md and the checker** now allow `sounds.json` beside the `.wav` in `Assets/Sounds`.

## What this forecloses, and what it costs

- **33 MB of memory for the music**, 85 seconds of two channels as float samples, read at startup. Streaming it is the answer when there is more than one piece.
- **The table is read once.** A change needs a restart.
- **Calm is a guess from silence.** A player who fires at nothing stops the music; a pause of 8 seconds in a fight brings it back. Whether that is wanted is for the owner's ears.
- **Random choices are not repeatable**: which file plays and how its pitch strays differ from run to run. Nothing depends on them.

## What was verified, and what was not

- The JSON reader (8 tests), the WAV reader (9), the table and its mistakes, the choice of files, the fade of the music and the layer of a hit (15), the wire (protocol tests) and the server's flag (1 simulation test) pass under clang on Linux. One test reads the shipped `sounds.json` and checks that every file it names is there.
- All 24 shipped files were read by the new reader on Linux: 23 with one channel, the music with two.
- The playing of music and of files through XAudio2 has no unit test.
- **Nothing here has been heard.** Every volume is 1.0 except the music at 0.6, and every distance is the one the code had.

## Not in this change

Footsteps, the dash and sounds for the runner: the files are there (`Footstep1`–`4`, `Dash`), and nothing in the client yet says when a foot comes down. They follow in a change of their own.
