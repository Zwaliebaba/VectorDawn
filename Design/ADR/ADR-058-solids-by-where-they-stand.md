# ADR-058 — Solids are found by where they stand, and may be turned boxes and triangles

Accepted on 2026-12-23, with the code that implements it. It is the first part of the general collision of [the open world](../06-open-world.md), section 4 and phase 3, whose decision 3 allows turned buildings and collision with meshes. It changes how [ADR-008](ADR-008-computed-terrain.md)'s arena answers, and not what it answers.

## Context

`Game::Arena` kept its cover as a list of boxes along the axes, and every question read the whole list: what a character stands on, where it is pushed to, and how far a shot or a line of sight goes. The deployed land has 138 boxes. The capital alone is planned at about 600 buildings. A building could stand only square to the axes, because a box could be nothing else, and nothing that is no box could stop a shot.

## Decision

- **`Game::Solids` keeps what stands on the ground in squares of 16 m,** each with the solids that reach into it, in their order.
- **Three kinds of solid:** a box along the axes, a box turned about the vertical (`TurnedBox`, by its center, half sizes and yaw as ADR-007 has it), and a triangle (`SolidTriangle`), which stops a ray from either side.
- **A ray goes from square to square** as a line is drawn on a grid, asks the solids of each, and stops when what it has hit is nearer than the side it would leave the square by.
- **`Arena` asks `Solids`** for its rays and for the boxes near a character. `Arena::Cover()` is unchanged, and so is every answer: a test asks 40,000 places and rays of an arena of 400 boxes both ways and holds them equal to the last bit.
- **Pushing a character out of boxes stays a pass over the boxes in their order.** It reads the boxes within 2.35 m of where the character started. If a push ever carries it more than 2 m from there, the pass is done again over every box, which is what gives the same result in every case.

## What was measured

On 2026-12-23, on a cloud machine, with g++ 13 at `-O2`, over 400,000 places on the deployed land with its 138 boxes; two runs each. The program is not in the repository.

| | Reading every box | From the squares |
|---|---|---|
| A ray of 120 m, with the ground | 1.7 to 2.4 µs | 1.3 µs |
| Pushed clear, and the floor under it | 0.44 to 0.57 µs | 0.08 to 0.09 µs |

Both gave the same sum of answers. Most of a ray's time is its march over the ground, which this does not change.

## What it forecloses

- Relying on a query to read solids in the order of the whole list. Within a square they are in that order; a ray reads square after square.

## What it leaves open

- **Nothing in the game makes a turned box or a triangle yet.** The site kits place their blocks in quarter turns. They come with turned buildings and with the first bridge or deck.
- **People do not collide with turned boxes or triangles.** `FloorMeters` and `KeepClear` read boxes along the axes, as before. Standing on a deck and being stopped by a turned wall is the next part, and changes how movement feels there; the ground and the boxes of today keep their answers.
- **The squares are over where solids stand, not over the world's cells of 256 m.** Solids for each cell, loaded with it, come with the packs.
- **Where to go.** `WayField` does not know turned boxes or triangles either.
