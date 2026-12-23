# ADR-059 — A snapshot is what changed, in rounded values, since one the client holds

Accepted on 2026-12-23, with the code that implements it. It is the third step of the server for many players ([the open world](../06-open-world.md), section 4 and decision 10), after the sessions of [ADR-055](ADR-055-a-session-for-each-client.md) and the 300 m rule of [ADR-061](ADR-061-a-grid-of-bodies-and-who-is-told.md).

## Context

A snapshot carried every other body whole, 21 bytes each, and at most 40 of them ([ADR-009](ADR-009-transport-seam-and-wire-protocol.md)). A client within 300 m of a few players and their garrisons is told of more than 40 bodies, and the far ones were left out for as long as nearer ones stood. A snapshot must stay one datagram of 1100 bytes: it is sent every tick, and one split over several is lost when any of them is.

## Decision

- **A snapshot is written against one the client has said it holds.** Every `Input` already carries the newest server tick the client has seen (`lastServerTickSeen`); the server keeps the highest it was told. Each end remembers its last 32 snapshots (`KEPT_SNAPSHOT_STATES`). The server builds on the one of that tick when it still has it and it is at most 30 ticks old (`MAX_BASELINE_AGE_TICKS`), one second, and writes a snapshot that builds on nothing otherwise. The snapshot says how many ticks back its ground is; a client that does not hold that one drops the snapshot, and its next input tells the server what it does hold.
- **The client's own body stays exact**, 63 bytes with the standing of the fight, in every snapshot. Prediction is corrected against it ([ADR-016](ADR-016-client-prediction-and-view.md)), and a rounded value there would be corrected for every tick.
- **Every other body is rounded before anything is compared** (`SnapshotRecord`): its place to 1/64 m on each axis in 24 bits, which is 131 km either way; its turn to one of 4096 steps; its pitch to a byte; shield and plating to whole points rounded up, so that zero means dead and nothing else does; its weapon, kind and dash in one byte; its wind-up in one. Both ends hold the rounded values, so what one writes as a change is exactly what the other applies.
- **Four lists follow the own body**, each of places in the snapshot built on, in the order of the bodies' numbers, written as the gap to the one before: the bodies that left, the bodies passed over this time, the bodies that changed, and the bodies that are new. A changed body is one byte that says which parts changed and then each part as the difference, in as few bytes as it needs. A new body is written whole, 18 bytes. **A body that did not change is not written at all.**
- **Protocol version 12**, as it reached main. `Encode` and `Decode` of a snapshot left `Protocol.h` for `SnapshotEncoder` and `SnapshotDecoder`, which hold the remembered snapshots; one of each belongs to a session and to a client.
- **When everything does not fit, the most pressing goes first.** A body presses by the ticks since the client was last told of it, times a weight for its distance: whole up to 30 m, falling to a quarter at 130 m and beyond. A body passed over keeps the values the client holds and the tick they are of, and a body not yet told of waits in a list of its own with its ticks counted, so neither can be passed over forever. Leaving is always written.
- **Each body carries the tick its values are of** (`SoldierView::sampleTick`), and the client blends each body between its own two samples around the moment it draws. A body told of every third tick moves evenly instead of standing for two ticks and jumping.
- **A client is told of at most 255 other bodies** (`MAX_SNAPSHOT_BODIES`), the nearest. Before it was 40.
- **The decoder refuses anything no server writes**: a list that names a place twice or beyond the end, a body that is both changed and gone, a number already held, a value out of its range, bytes left over. A test changes every byte of real snapshots in turn and asks only that nothing but a whole snapshot comes out.

## What it forecloses

- A snapshot larger than one datagram. With 255 bodies in a clump, all walking and turning, a body waits up to three ticks to be told of again (a test holds it under six).
- Telling apart shield or plating by less than a point, or a place by less than 16 mm, on another body. A hit is decided on the server from exact values; what a client draws of another body is off by at most 8 mm on an axis.
- A client that does not send input. What it holds is only known from its inputs, so it is sent whole snapshots, which with many bodies near are the pressing ones only.

## What it leaves open

- **Events are now most of what a client is sent.** They go whole and reliably, 29 to 31 bytes each, and in a crowded fight they are two thirds of the bytes. Rounding them as bodies are rounded is the next saving.
- **The cost of writing.** Sorting, comparing and choosing for 200 clients of 799 bodies each is the largest part of a step after the ways on foot. Nothing shares work between clients that stand together.
- **Regions going dormant, and what is hidden behind ground**, as ADR-061 left them.
- **Velocity.** A client blends between samples and does not run ahead of the last one.

## Figures

*Measured* on 2026-12-23 as in ADR-061: the same throwaway program, machine and build, every player within 25 m of the start, now with clients that say what they hold three ticks late. 600 ticks.

| Players | Bodies | To one client, before | To one client | Of which events | Step, median | Step, 99th percentile |
|---|---|---|---|---|---|---|
| 1 | 10 | 8 KB/s | 3.9 KB/s | 0.5 KB/s | | |
| 60 | 180 | 49 KB/s | 43.3 KB/s | 20.1 KB/s | 3.3 ms | 65 ms |
| 200 | 800 | 104 KB/s | 101 KB/s | 75.6 KB/s | 27 ms | 284 ms |

The largest datagram was 1087 bytes. Read the rows with care: before, a client at 60 players was told of 40 of 179 bodies and at 200 of 40 of 799; now of 179 and of 255. *Calculated*, taking the events before as what they are now: the bytes for bodies fell from 29 to 23 KB/s at 60 players for 4.5 times the bodies, and the datagram is full at 200 either way. The median step rose from 1.0 to 3.3 ms and from 15 to 27 ms, which is the writing. Under a profiler the ways on foot still take 4.5 of 5.6 seconds at 60 players and 10.2 of 14.7 at 200. The open world's target of a step under 20 ms at 200 players is not met in this worst case, by the ways first and by the writing second.

## What was and was not checked

- `SnapshotTests.cpp`: rounding and back within a step; a first snapshot is whole and a second of a standing crowd is the own body and four empty lists; one body moving costs a few bytes; bodies come, go and return under a reused number; 255 bodies in one datagram and in a crowd of 255 that does not fit nobody waits more than five ticks; when not everybody fits the nearest come first and the rest follow; a client that holds nothing is sent whole snapshots; a network that loses, delays and reorders leaves the client with exactly what the server rounded, for every snapshot it takes; every byte of real snapshots changed in turn.
- `GameServerTests.cpp`: with more near than a datagram carries the nearest are told first, and a snapshot after the client's first input is written as changes. `GameClientTests.cpp`: the stand-in server writes the same snapshots, and a walker is drawn within half a step of the wire.
- Not checked here: `ServerHost.cpp` and its tests, which only Windows builds; the running game; the figures on Windows.
