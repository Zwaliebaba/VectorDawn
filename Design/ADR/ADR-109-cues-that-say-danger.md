# ADR-109: The case, the pack and a generator under attack are heard

Status: **proposed, 2026-12-28. It waits for the owner's approval of what each cue means, and for gate G0.** Built ahead on a branch for [VD-13](../07-multi-agent-implementation-plan.md); nothing of it is merged. It builds on [ADR-038](ADR-038-sound-files-and-their-table.md) and [ADR-039](ADR-039-the-sounds-of-bodies.md).

## Context

[ADR-096](ADR-096-the-gate-island.md) and [ADR-097](ADR-097-recover-orders.md) both end with "no sound": a generator that is being shut off is only seen, and the lift of a case and the pack it calls are not told at all.

## What is proposed

| Cue | When | Where | How it sounds |
|---|---|---|---|
| `CaseLatched` | The player's case locks onto the harness, at every lift | Flat | A short double click, the light stroke and then the heavy one |
| `CaseReleased` | The player puts it down | Flat | The same two the other way round and lower |
| `PrinterActivation` | The first lift of a Recover order releases the pack | At its fabricator | Low and slow: a relay drops, then two long passes, the second a fifth higher |
| `GeneratorAttacked` | A soldier begins to shut off a generator that runs, and every 1.6 s while it lasts | At the generator | Two notes that do not agree, twice over, sagging |

**They are read off two boards that follow each other** (`Game::DangerSounds`), once for each step of the client. There is a cue only when both boards are of the same order and the same soldier, and that soldier stands. So a board that is read or sent again is silent, and so are joining, reconnecting, taking an order, bringing one home and falling. A generator that was already being shut off when it was first seen does not warn.

**The first cue follows the server and not the key.** It is heard when the board says that the case is carried, one trip there and back after the press.

**A placed cue comes from over the top of what makes it,** where its mark floats. From inside, the walls of the machine itself would muffle it ([ADR-028](ADR-028-occlusion-and-reverb.md)).

**The runner's rasp and a breaking shield come first.** A warning has a priority of its own, over a shot and under both of them; `FALL_PRIORITY` moves from 2 to 3 for that, and no other order changes. The flat cues are quieter than the player's own shield breaking, so they cannot take its voice. They are louder than the flat echo of a shield the player breaks, and could take that one's when all eight flat voices are busy; the break itself, from where it happens, stays.

## What the client knows, and what it does not

- **The case:** `caseState` is on the board. Known.
- **The generator:** `feedsAtRisk` is on the board, and where the generators stand is in the land. Known, and already shown as a mark.
- **The pack:** that it is out can be told from the first lift. **Where from is not on the wire.** The server chooses the fabricator with its own numbers, and guessing it from the bodies that turn up would be a guess. So `PrinterActivation` is built and tested against the contract below, and **is not connected**: the game never plays it.

### The contract it needs

1. `OrderBoard` gains `bool packIsOut`, `float packXMeters` and `float packZMeters`: that the pack of this order was released, and from where.
2. The server sets all three in `OrderDirector::ReleasePack`, from the place it releases the pack at, and clears them in `LayCase` and `End`. They stay for as long as the order is out, so that putting the case down and lifting it again changes nothing.
3. On the wire, after `caseZMeters`: one byte, 0 or 1, and only after a 1 the two floats. One byte on most boards and nine on those of a pack that is out. The board goes out a few times a minute.
4. A decoder refuses a byte over 1, a place that is not a number, and a pack on a board that is not that of a Recover order that is out. `PROTOCOL_VERSION` goes from 16 to 17.
5. Tests: there and back with and without a pack, each refusal, every shorter message refused; set at the first lift and at the place of `PackPlaceOf`, the same after a second lift, gone after the order ends either way, and only on the board of the player whose order it is.
6. `CombatAudio::FollowDanger` then passes `.pack = {.isOut = _board.packIsOut, .xMeters = _board.packXMeters, .zMeters = _board.packZMeters}`.

**It tells nothing that was hidden.** On all five sites with a Recover order the fabricator is 69 to 262 m from the case, and a client is told of every body within 300 m ([ADR-061](ADR-061-a-grid-of-bodies-and-who-is-told.md)): the snapshot of the same tick already holds the runners.

## Figures

*Measured* with the game's own `OrderDirector` and simulation on the deployed land, built with g++ 13 in the cloud, 12 runs for each size of pack at difficulty 2. The shortest time from the first lift to the first blow, over all packs. "Walks" is a stand-in that carries the case home without shooting or dashing, straight at the hub until it is within 150 m of it and by the ways on foot from there.

| From | To the fabricator | The sound arrives after | First blow, stands still | First blow, walks | Warning left, walks | The same at difficulty 5 (4 runs) |
|---|---|---|---|---|---|---|
| Pad 2 | 69 m | 0.20 s | 8.3 s | 6.0 s | 5.8 s | 5.4 s |
| Pad 4 | 131 m | 0.38 s | 16.1 s | 10.6 s | 10.2 s | 9.8 s |
| Pad 5 | 109 m | 0.32 s | 12.8 s | 8.4 s | 8.1 s | 7.6 s |
| Pad 7 | 75 m | 0.22 s | 8.8 s | 5.5 s | 5.3 s | 4.9 s |
| Pad 8 | 262 m | 0.76 s | 32.4 s | 20.1 s | 19.3 s | 18.4 s |

The trip of the board to the client is not taken off. Today the first other sign of the pack that is heard is its feet, within 35 m, 2.5 s after the lift at pad 7.

**Masking.** 27 seconds were mixed offline from two encounters played by the same code: the lift at pad 5 with a pack of nine, and a generator attacked on the gate's island. Cues, distance, occlusion, delay, doppler, pan, filter and the choice of a voice are the game's, on its path without the head-related effect. No cue was refused a voice, and none took one from a rasp or a breaking shield.

- *The pack's cue and a rasp are never heard at once:* it is over 2.3 s after the lift at the latest, and no runner drew back sooner than 4.8 s at either difficulty.
- *A generator's cue and a rasp are not either:* only soldiers stand on that island.
- *Laid right on top of each other all the same,* a generator within 35 m is louder than the rasp of a runner 3 m away in one octave only, 500 to 1000 Hz, by 4 dB. The rasp is over it by 6 to 31 dB from 1 kHz up. That of a runner 12 m away is under it by 11 dB in that octave and by 2 dB in the next, and over it from 2 kHz up. The player's own doing, a shield breaking at 0.35, is under it in that octave by 16 dB and level or over it from 1 kHz up, where most of that sound is.
- *At pad 8,* 262 m off and behind a hill, the pack's cue is over the music by 5 dB from 1 to 2 kHz and under it everywhere else, so it may be missed there. At the other four it is over it in most bands.

## What it costs, and what it forecloses

- One contract to land, and until then no cue for the pack.
- The player learns of an attack on a generator without looking, which makes that order easier. How much is not measured.
- A lift and a release between two boards are not heard.

## Checked, and not

*Checked* with g++ 13 on Linux: 12 tests of the cues in `GameAppTests`, and the whole of that suite: 385 run, 384 passed. The one that fails, `ThePalettesStandTheSoldierInTheWorld`, is known to fail under g++ and to pass under MSVC. The older sounds are byte for byte what they were after `build.py` ran again.

*Not checked:* **nobody has heard any of the four, in the game or out of it.** `CombatAudio.cpp` and the call in `WinMain.cpp` were not built, which needs Windows. The head-related effect and the reverb are not in the mix. Nothing says yet that a player understands what a cue means.

## To undo it

Revert the one commit. Without the call in `WinMain.cpp` none of the cues is heard. After it, a cue is turned off by `"volume": 0` in `sounds.json`.
