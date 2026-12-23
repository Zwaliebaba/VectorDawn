# ADR-008 — The MVP's terrain is a computed heightfield

Accepted on 2026-12-21, with the first simulation code. *Since 2026-12-23 the ground is always read from a file and this arena is gone ([ADR-057](ADR-057-the-land-is-the-only-ground.md)). `Heightfield`, the boxes and the marched ray stay as they are written here.*

## Context

[The MVP](../03-mvp.md), section 5, proposes a heightfield at a spacing of about two meters, collided on the server and drawn on the client from the same data, and leaves the file format to an ADR.

## Decision

- **The ground is `Game::Heightfield`: a grid of heights, two flat triangles per cell**, split along the diagonal from the near-left corner to the far-right one. Height queries, ray tests and the mesh the client draws all use that same split, so a shot lands on the surface the player sees.
- **There is no terrain file.** `Game::MakeMvpArena()` computes the one chunk, 125 cells of two meters on a side, and places the cover boxes from a table in the same function. The server and the client call the same code, so they cannot hold different ground, and nothing has to be loaded, versioned or sent.
- **Cover is axis-aligned boxes.** A character collides with them as an upright cylinder and can stand on one it is above.
- **A ray against the ground is marched** at half the grid spacing and then bisected. It is not an exact triangle walk.

## What it forecloses

Nothing lasting. A chunk that is authored, not computed, needs a file format and a baker, and this ADR is replaced when the first piece of Tessel is built in the Loop step.

## What it leaves open

- Rotated cover, and anything that is not a box.
- An exact ray walk over the grid, if the march ever misses something that matters or costs too much. Neither has been measured.
