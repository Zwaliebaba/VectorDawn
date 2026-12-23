# ADR-057 — The land is the only ground, and its orders are the only fight

Accepted on 2026-12-23, with the code that implements it. Stefan asked for it that day: "can you also remove the old arena, no dead code please".

## Context

The game had two grounds. The sculpted land ([ADR-033](ADR-033-sculpted-ground.md)) has a hub, sites and orders. The MVP's computed arena ([ADR-008](ADR-008-computed-terrain.md)) had none of them and was fought over in waves ([ADR-014](ADR-014-ai-soldiers-and-waves.md)). The game fell back to the arena when the files of the land were missing or refused, and no key led there any more. Everything that depended on which of the two was loaded existed twice: the server's fight, the HUD's top rows, the fog, the run report.

## Decision

- **The arena, the waves and everything only they used are gone**: `MakeMvpArena`, `WaveDirector` and its tuning, the HUD's rows for the wave, the soldiers standing and the deaths, `LooseCover`, and every branch for ground without a hub.
- **An arena always has a hub.** `Arena::Hub` returns it and no longer says whether there is one. `LoadLandscapeArena` refuses land whose places name no hub or no pad. `Arena` can still be made without places, which is what the tests of movement and shooting stand on.
- **Without the land the game says what is wrong and ends.** One message is for land that is not beside the executable, the other for land that is there and cannot be used. The same happens on F9: an export from Blender that is refused ends the game with that message, where it used to put the player in the arena.
- **The wave is off the wire**, which is protocol version 10. A snapshot still counts who stands of the garrison and how often the player fell.
- **A garrison gives way.** `WaveDirector` was the only one that set `Soldier::givesWay` ([ADR-035](ADR-035-bodies-give-way.md)), so in the game as it shipped the runners and riflemen of a site could stand in each other. `OrderDirector` sets it now for each body it stands up.

## What it forecloses

- A game on a machine whose copy of the land is damaged. It is as much a part of the game as the executable is.
- Trying a fight without a hub, short of a test. The kind of order that holds a place against waves ([the first outing](../04-first-outing.md), section 4) starts from nothing when it is built.

## What was and was not checked

- `GroundFileTests.cpp`: land without its ground, with half of it, without places, without a hub and without a pad is refused.
- `OrderDirectorTests.cpp`: the runners of a garrison crowd a standing player and never stand in each other. The test fails when `OrderDirector` does not make them give way.
- Not checked: the message box itself, which nobody has seen, and how the garrison feels in play now that it gives way.
