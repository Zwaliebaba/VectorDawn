# ADR-061 — A grid of bodies, and a client is told of those within 300 m

Accepted on 2026-12-23, with the code that implements it. It is the second step of the server for many players ([the open world](../06-open-world.md), section 4 and decision 10), after the sessions of [ADR-055](ADR-055-a-session-for-each-client.md).

## Context

Every session was sent every event of the fight and the first 40 bodies in the order they were made. With several players and their garrisons that is neither what a player needs nor something a link can carry, and the foundation asks for a server that never sends a client what it should not see. Decision 10 of the open world fixes the rule: a client is sent the bodies within 300 m.

## Decision

- **`Game::EntityGrid` sorts bodies into square cells of 32 m by their place on the map.** It holds numbers and places and no bodies. Its owner clears it, adds everybody and closes it once a tick; closing sorts the entries by cell, row by row, so that a row of cells is one run of the list. A question, everybody within a radius of a point, walks the rows the circle touches and tests the true distance. Height plays no part. There is no table of cells: the map's size is not built in, and an empty cell costs nothing.
- **The server fills the grid once a step**, after the fight has been stepped, with every body under its index among the simulation's soldiers.
- **`Game::Interest` decides whom one client is told of.** There is one in each session. A body comes in when it is within `INTEREST_METERS`, 300 m, of the client's own body, measured on the map, and stays until it is beyond `INTEREST_LEAVE_METERS`, 320 m, so that a body walking along the edge does not come and go with every step. The client's own body is never among them. They are held nearest first, and two at the same distance in the order of their numbers.
- **300 m is 2.5 times the longest reach of a weapon**, which is 120 m. A test holds that twice the reach of every weapon stays within it: nobody is shot by a body they were not told of, also when both walk toward each other during the flight.
- **A snapshot carries the nearest of those held**, still at most 40 (`MAX_SNAPSHOT_SOLDIERS`) until the snapshot itself changes. Before, the 40 were whoever was made first.
- **A client is told of an event that happened within the leaving distance of its own body, and of every event its own body fired, dealt or was hit by**, however far off. Events still go reliably, in batches of 64.
- **Whom a session held is remembered as one bit for every number a body can have**, 8 kilobytes a session. A sorted list of numbers did the same and cost a sort of all of them each tick for each session.

## What it forecloses

- Telling a client of a body beyond 320 m for any reason: a party member across the map, a target of an order, a spectator's view. Each needs its own rule on top of this one.
- Height as a reason to tell or not to tell. A body 250 m away and 200 m up is told of.

## What it leaves open

- **The simulation does not use the grid.** A step still looks at every pair of bodies to keep them apart and tests every shot against every body. See the figures below: at 800 bodies that is not what the step spends its time on.
- **The ways on foot are what a step with many players spends its time on**, and they are not part of this step. Each player's fight keeps a `WayField` of its own and leads it to its player every ten ticks. That is navigation, phase 10 of the open world.
- **Regions with no player near going dormant.** Every body in the fight today was stood up for a player and is led by that player's fight, so there is nothing yet that could sleep.
- **What is hidden behind ground and buildings.** A client is told of a body it cannot see when that body is near. The foundation's visibility filtering against wallhacks is a later rule on top of this one.
- **More than 40 bodies near one client.** The far ones of them wait until the snapshot is sent as deltas of quantized values, which is the next step. *Since [ADR-059](ADR-059-snapshots-of-what-changed.md) a client is told of up to 255.*

## Figures

*Measured* on 2026-12-23 with a throwaway program, not in the repository: the server stepped in one thread over loopback transports, built with g++ 13 at `-O2 -mavx2`, on a cloud machine with an Intel Xeon at 2.3 GHz. Every player on level ground 2 km wide with waves of its own, all of them within 25 m of the start, walking in circles and firing every third tick. That is the worst case for this step: everybody is told of everybody.

| Players | Bodies | Step, median | Step, 99th percentile | Longest step | Of the time in ways on foot | To one client |
|---|---|---|---|---|---|---|
| 1 | 10 | 0.01 ms | 0.8 ms | 41 ms | | 8 KB/s |
| 60 | 180 | 1.0 ms | 68 ms | 2.2 s | 94% | 49 KB/s |
| 200 | 800 | 15 ms | 271 ms | 9.1 s | 75% | 104 KB/s |

Over 600 ticks, 20 seconds of the fight. The longest step is the one in which every player's fight makes its ways for the first time; with waves that is the first step, and with orders the server makes them before anyone plays and copies them. The share of the ways is from a second build under a profiler, sampled over 300 ticks. In that build what is left for everything else at 200 players, sessions, the grid, who is told, the fight itself and the encoding, is about 14 ms a step, of which telling 200 clients of 799 bodies each is the largest part. The open world's targets are a step under 20 ms at the 99th percentile with 200 players and 600 awake AI, and under 35 KB/s to a client. Neither is met: the first waits on the ways, the second on the snapshot and on events, which are sent as 29 bytes each.

## What was and was not checked

- `EntityGridTests.cpp`: nobody is found in an empty grid or one that is not closed; a body is found within the radius and not beyond it; the distance told; cells on both sides of zero and of an edge; 800 bodies asked from 200 places give what asking everybody gives; clearing; places that are not numbers.
- `InterestTests.cpp`: the rule is 300 m and covers every weapon; nearest first and never the client itself; a body once told of stays until 320 m and one that left does not return at 310 m; the order at equal distance; which events are heard; a client without a body.
- `GameServerTests.cpp`: a client is not told of a soldier 400 m away until it has walked in; with 50 bodies near, the 40 nearest are told; a shot fired 330 m away is told to the one who fired it and not to the other player.
- Not checked: the running game, where one player with a garrison within 300 m sees no difference; and the same figures on Windows.
