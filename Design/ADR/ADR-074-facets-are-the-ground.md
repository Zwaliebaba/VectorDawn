# ADR-074 — Facets are the ground

Accepted on 2026-12-23 by Stefan's decision. It reverses decision 2 of [the open world](../06-open-world.md) as it was taken that morning, and changes what [ADR-033](ADR-033-sculpted-ground.md) and [ADR-056](ADR-056-the-ground-in-tiles.md) rest on. No code comes with it: the steps that carry it out each get their own.

## Context

The landscape build makes triangles of about 11 m from the artist's lines and casts them onto a grid of heights 2 m apart. The game draws, walks on and shoots at that grid. The open world's review recommended drawing and colliding with the triangles themselves; the decision of the morning of 2026-12-23 kept the grid as the truth, and ADR-056 drew 2 km of it in tiles to see what that costs and how its distance versions look.

*Seen on 2026-12-23* on the x64 laptop, in the flight of ADR-056, by Stefan, with screenshots: the far land's own facets (20 to 82 m, drawn as a model) beside the same land on the grid. His words: the first is the one "which I like the most", the second is "more smooth, but not in line with the game art". The grid's creases and cliffs were stair-stepped along every facet edge that does not run with the grid.

*Measured* in the same run: the grid was not what cost time. The picture took 0.50 to 0.54 ms of GPU time in tiles and 0.60 to 0.62 ms as one mesh with the far land. The decision is about the look.

## Decision

- **The facets are the ground.** The triangles the build makes are what the game draws, what a body stands on and what a shot stops at. One shape is seen and walked on.
- **A grid of heights is still made from the facets, and is derived.** Path finding (`WayField`, ADR-034, ADR-070) reads it, and so will far shadows from horizon angles. Nothing is drawn from it and nothing stands on it.
- **Collision with the ground goes through the solids** of [ADR-058](ADR-058-solids-by-where-they-stand.md) and [ADR-062](ADR-062-standing-on-decks-and-against-turned-walls.md), which hold triangles by where they stand and already answer a ray and the floor under a point.
- **The facets travel in the pack** ([ADR-072](ADR-072-the-world-pack.md)), and the derived grid with them.
- **Cliffs stay meshes of their own** where they lean out or stand upright, as decision 3 allows.

## What follows, and is not done here

- The build exports its facets; today it keeps only the grid.
- A pipeline that draws them: [ADR-068](ADR-068-drawing-meshes-with-shared-corners.md)'s, which draws triangles with shared corners and a record per face.
- `Arena` asks the facets for the floor and for a ray, and the height grid stops being asked by anything that moves a body. Every test that stands somebody on a `Heightfield` is touched by that.
- The tiles of ADR-056, its flight and `WideGround.ground` are removed when the facets are drawn. What the experiment leaves: a record per face read by `SV_PrimitiveID` works on both machines, and the cost figures.
- The ground file of ADR-033 stays the file of the derived grid.

## Open

- **How large a facet is** was open when this was written and was **decided by Stefan later on 2026-12-23**: 11 m at the hub and at sites, where people fight; 20 to 44 m on open land between them; and a cliff's brink and foot are edges of the facets. He had seen a mock-up (Blender, from the build's own facets; not the game) in which facets of 11 m drawn as they are still read fairly smooth on a far hillside and made a ragged cliff. The mix itself has not been pictured yet.
- **Whether a switch between distance versions shows.** The experiment that was to answer it was on the grid, and ended unjudged.
- **How far the derived grid is from the facets at a crease**, and whether path finding or a far shadow shows it. Not measured.
- **The estimate.** Keeping the grid had taken about two months out of phase 3. They come back, and the total in section 6 has not been made again.
