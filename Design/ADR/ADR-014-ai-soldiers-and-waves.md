# ADR-014 — AI soldiers and waves sit outside the simulation and play it as the player does

Accepted on 2026-12-21, with the code that implements it.

## Context

[The MVP](../03-mvp.md), section 7, asks for an AI soldier that uses the player's body, weapons and damage rules, moves to a position, shoots with a reaction delay and an aim error so that its bolts can be dodged, and falls back when its shield breaks. Section 3 asks for waves that do not end, and for a player that reappears in place. [Combat and the arena](../02-combat-and-arena.md) has decided that an AI soldier's shots go through the same server test as the player's.

`Game::Simulation` already treats every soldier alike: it takes a `SoldierCommand` for each one and knows nothing of who sent it.

## Decision

- **An AI soldier is a mind beside the simulation, and not a kind of soldier inside it.** `Game::SoldierAi` reads the arena, its own soldier and its target, and answers with a `SoldierCommand`, the same record the player's input becomes. It has no other way to act, so it cannot move, shoot or take damage by any rule the player does not share, and no change to the fight can favor one of them by accident.
- **`Game::WaveDirector` runs the fight through `Simulation::Spawn`, `Restore` and `Command` and nothing else.** It is stepped once before each `Simulation::Step`. It sends the waves, thinks for each standing soldier, and restores the player three seconds after it falls. It lives in `GameLogic`, on the server only.
- **A soldier aims from an old picture of its target.** It keeps the target's last positions, takes the one from `reactionTicks` ago, and aims at where the target would be now, and by the time a bolt lands, had it kept going. The speed is taken from the positions and not from the target's own velocity. A turn or a dash therefore makes it miss until its picture catches up. The aim error is an angle added on top, drawn again every few ticks.
- **It sees through one ray** from its shot origin to the middle of the target, against the ground and the cover. It does not fire without that line, and it holds its first shot until it has had the line for `reactionTicks`.
- **Moving to a position is a straight walk**, with a sidestep when it is stopped by cover. There is no path finding. Its position while fighting is a point on a ring around the target, picked again every two seconds.
- **Falling back is one run for each time the shield breaks**: a dash and a sprint straight away from the target, without firing, until it is 40 meters off or five seconds have passed. It then fights from the wider ring until its shield is back.
- **A wave is a number of soldiers, and the soldiers are kept.** Wave *n* holds `firstWaveSoldiers + (n - 1) * soldiersAddedPerWave`, at most `mostSoldiers`: 1, 2, 3 and so on up to 8 by default. A soldier that fought before is restored where it fell; a soldier new to the fight is spawned 45 meters from the player. The simulation never holds more than `mostSoldiers` AI soldiers, however long the fight lasts.
- **Chance comes from `Game::Random`, a PCG32 with a seed in the tuning.** Nothing draws from the standard library's engines or from a clock, so the same seed and the same player input give the same fight. This is not a decision that the simulation is deterministic in the sense of AGENTS.md R16; it uses `float` throughout, and that decision is still open.
- **Every number is a field of `SoldierAiTuning` or `WaveTuning`** with the starting value as its default, so that tuning in play is a change in one place.

## What it forecloses

- An AI soldier cannot be given anything the command does not carry. A behavior that needs more, such as a thrown item, first becomes something a player can do.
- Soldiers of a new wave do not arrive from the edge of the fight once the pool is full; they stand up where they fell, which can be next to the player. Moving them needs a way to place a soldier, which `Simulation` does not have. It is the first thing to revisit if a new wave feels unfair.

## What it leaves open

- Cover behavior, path finding and soldiers that work together, which the MVP defers.
- What the client is told about the wave. `WaveDirector` exposes the wave number, the soldiers standing and the player's deaths, and nothing is on the wire yet.
- The numbers. Measured in the unit tests with the defaults and no aim error, on level ground at 25 meters: a player that stands still dies 3.8 seconds after the soldier first sees it; in ten seconds 54 of 56 shots land on a player running steadily across the line of fire, and 20 of 69 on one that turns round every two thirds of a second.
