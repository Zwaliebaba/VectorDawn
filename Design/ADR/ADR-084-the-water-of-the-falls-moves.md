# ADR-084: The water of the falls is copies that are placed anew every frame

Accepted on 2026-12-23. Stefan decided that day that a fall moves, as slabs that slide down at different speeds and break into shards, with no smooth texture and no mist (style guide, section 7). This says how. It builds on [ADR-078](ADR-078-many-copies-of-one-mesh.md) and [ADR-072](ADR-072-the-world-pack.md), and changes [ADR-053](ADR-053-the-river.md), in which the falls were part of a model that stands still.

**Changed on 2026-12-28 by [ADR-100](ADR-100-the-falls-are-sheets-of-shards.md):** Stefan judged the look, "not good at all". The slabs are gone, and the falling water is made in shaders. How the pack tells of a fall still holds, and so do the shards at the foot, of which there are more and smaller ones.

## What is decided

- **A fall is told to the game as a line and a landing,** in the pack, as a part of its own, kind 9: for each fall the middle of the lip the water comes over, the level direction along it, the level direction the water goes, half its width, how far out it lands and how high that is, ten floats. `fall_rows` in the landscape build writes them from the falls of the layout. A fall that does not come down, has no width or has a direction that is none refuses the pack.
- **The falling water is no longer modelled.** The slabs and shards of the near fall are out of `River.cmo`, which keeps the stream that feeds it, and the bands of the far fall are out of `FarLand.cmo`.
- **The game makes the water from four small models,** `Game::MakeFallPieceVertices`: a slab in white water, in its shade and in the river's pale water, and a shard. A slab is 1 m wide and 2.4 m tall at a size of one and hangs from its origin.
- **Where each copy is, is worked out from the time alone** (`Game::FallWater::At`). A fall has about eleven columns, each between 1 and 3.2 m wide. A column slides at a speed of its own, 0.7 to 1.3 times 35% of what free fall from the lip would reach, held between 3 and 14 m/s. Its slabs follow each other 1.25 slabs apart with a gap where the loop is longer than the fall. A slab grows down from the lip as it comes over and is used up from below where it lands. Shards leap from where the water lands, outward and up, and fall back.
- **The numbers that scatter them are the game's own,** not the standard library's, whose distributions differ between compilers. The same time gives the same water everywhere.
- **The copies are written for each frame into a buffer the CPU can write** (`Neuron::MovingCopies`), a place of its own for each frame in flight, and drawn by the pipeline that draws the trees. Nothing but where the copies stand is new on the GPU.
- **The water stops nothing and throws no shadow,** as before.

## Why

- **A mesh that moves in the vertex stage** would need a number for each vertex that the meshes do not have, and a pipeline of its own. Copies that move reuse what the trees brought.
- **Worked out from the time, nothing is stepped and nothing is kept:** a frame that takes long shows the water where it is then, and two machines show the same.
- **The size of a slab can only change as a whole** (a copy has one size, ADR-078), so a slab narrows as it comes over and as it lands. That reads as water breaking, which is what was asked for.

## Measured and checked

*Measured on 2026-12-23,* on the deployed land: the near fall drops 18.4 m over 12 m of width, the far fall 106.6 m over 34 m.

*Checked* with g++ 13: 39 tests of `GameAppTests` that touch no Direct3D and 12 of the pack. Among them: every model is closed and faces outward; the slabs stay between the lip and the foot and within the fall's width, never fewer than three to a column and never one sheet; a fiftieth of a second later every slab that is still there is lower, at six speeds or more; shards stay over the foot and near it; the deployed land has two falls whose lips are at the height of the land behind them.

*Not checked:* anything drawn. `MovingCopies`, the draw and `WinMain.cpp` are compiled by the CI only. Nobody has seen the water move, so whether it reads as water, how fast it should be and how thick, is open until Stefan has looked.

## Left open

- **The river** flows by [ADR-086](ADR-086-the-river-flows.md), as flat streaks that drift along its line, drawn the same way.
- **The far fall has no pool and no stream above it.**
- **Nothing is left out by distance:** every slab of both falls is placed and drawn in every frame.
