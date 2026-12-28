# ADR-086: The river flows as streaks that drift down its line

Accepted on 2026-12-23, and replaced on 2026-12-28 by [ADR-106](ADR-106-the-river-runs-through-its-facets.md). Stefan asked that day for water that moves, the falls first and then the river, and after walking the hub wrote: "the water is not flowing yet". The falls are [ADR-084](ADR-084-the-water-of-the-falls-moves.md); this is the river, and it is made the same way.

## What is decided

- **The river is told to the game as its middle line,** in the pack, as a part of its own, kind 10: downstream, for each point x, z, half the river's width and the height of its water, four floats. It is the line the landscape build already cut the bed along (`river_levels`), in steps of 4 m. A point without a width, water that climbs, or a single point refuses the pack.
- **The water itself stays the still model** `River.cmo` ([ADR-053](ADR-053-the-river.md)). What moves lies on it.
- **The game lays streaks on it,** two more of the models of `Game::MakeFallPieceVertices`: a flat, long shard of 1.6 by 0.36 m, 0.12 m thick, in white water and in its shade. It lies at the height of the water, half under it.
- **A streak drifts down the line and comes again at its start** (`Game::FallWater::At`), by the time alone, as the falls do. There are 1.2 to a meter of river. Each keeps its own place between the banks, within 0.7 of the half width, and its own speed: 1.6 to 2.8 m/s in the middle and down to 45% of that at the banks. Its length lies the way the river goes there. It grows over its first 4 m and is gone over its last 4.
- **They are drawn with the falls' water,** through `Neuron::MovingCopies`. Nothing new is on the GPU.
- **They stop nothing and throw no shadow.**

## Why

- **Streaks and not a moving surface.** A surface that moves needs a pipeline of its own or a texture that scrolls, and the style has neither smooth textures nor soft water. Faceted pieces that drift are the same language as the fall's slabs.
- **Faster in the middle** is what makes it read as a current and not as a belt.
- **One line for the whole river** is what the build has. The width in the pack is the bed's, and the streaks stay well inside it, so none lies on a bank.

## Measured and checked

*Measured on 2026-12-23,* on the deployed land: the line has 38 points over 154 m, the water comes down 7.4 m on it, and it carries 185 streaks of 12 triangles.

*Checked* with g++ 13: 10 tests of the water and 13 of the pack. Among them: on a river with a bend every streak is between the banks, at the height of the water and turned the way the river goes; a fiftieth of a second later each is farther down, those in the middle faster than those at the banks; on the deployed land the water of every point of the line stands over its bed by less than a meter, and every streak lies over the bed.

*Not checked:* anything drawn. Nobody has seen the river flow. How many streaks, how fast and how large is open until Stefan has looked.

## Left open

- **A streak lies level,** because a copy turns only about the upright axis (ADR-078). Where the river comes down steeply, one end of it is a few centimeters in the water and the other over it.
- **Where the line bends, a streak turns at once.** The line bends little between two points 4 m apart.
- **The river ends at the edge of its model;** nothing carries it on to the sea.
- **The sea's swell** is [ADR-090](ADR-090-the-sea-swells.md).
