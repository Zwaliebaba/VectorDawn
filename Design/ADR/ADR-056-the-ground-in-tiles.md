# ADR-056 — The ground in tiles with versions for farther away, as an experiment

Accepted on 2026-12-23, with the code that implements it. It is the first experiment of [the open world](../06-open-world.md), section 7, which Stefan asked to have built. It supersedes nothing: the game is played on the ground as [ADR-008](ADR-008-computed-terrain.md) and [ADR-033](ADR-033-sculpted-ground.md) have it, and the tiles are drawn only when F4 asks for them.

## Context

The open world keeps the 2 m height grid as the terrain (its decision 2) and draws it in tiles of 256 m, each with versions for farther away. Its section 7 names what nobody knows: whether the change from one version to the next shows on flat-shaded ground, what a grid of that size costs on the machine that sets the floor, and whether that machine's driver gives the pixel stage the number of the triangle it is drawing. None of it can be answered without drawing it there.

The game drew the ground as one mesh of three vertices to a triangle, each carrying its face's normal and color: 28 bytes a vertex, 84 a triangle, no indices.

## Decision

- **A tile is 128 by 128 cells** (`Game::GroundTiles`). It has four versions: every sample, every second, every fourth and every eighth. Version 0 is the two triangles per cell that movement and shots are tested against.
- **Every tile shares where its vertices are and the triangles between them.** One buffer of places and one of 16-bit indices for all tiles and all versions; a tile has of its own a height for each vertex and a record of 8 bytes for each triangle: its color, and its normal toward +X and +Z as two 16-bit numbers.
- **The pixel stage reads the record by `SV_PrimitiveID`** (`TilePS.hlsl`). That is what lets vertices be shared while faces stay flat. It lights as `FlatPS.hlsl` does and reads the flat pipeline's constants, shadow maps and lamp light; the two shaders are kept the same by hand, because `Shader/` holds no include files.
- **A later version keeps the colors of the ground it stands for,** as the mean of the triangles of version 0 under each of its own, and takes its own normal.
- **Skirts close the steps between two versions.** Under each edge of a tile hangs a strip, lit and colored as the ground above it, as deep as the largest step that the tile and its neighbors can open.
- **A version is drawn when its error is within so many pixels** (`Game::PickTileVersion`): error in meters times the pixels a meter covers at one meter, over the distance to the tile's box. The error is how far a sample of version 0 is from the flat of the triangle the version has over it.
- **A tile outside the picture is not drawn** (`Game::IsTileInView`): its box against the six sides of the picture.
- **`WideGround.ground` is 2,048 m of land on the 2 m grid** (`Design/Art/Blender/build_wide_ground.py`): Landscape.ground in the middle, sample for sample, and around it the far land's shape in facets of 11 m, cast onto the grid the way the ground is. It is drawn and nothing is tested against it.
- **F4 goes through four ways to draw the ground:** as one mesh with the far land, which is how the game starts, and in tiles within 1, 2 and 4 pixels. The run's report gives, for each way that was used, the frames, the picture's time on the GPU, and the tiles and triangles of ground a frame drew.
- **F7 flies the camera once around the ground in tiles in each of the four ways** (added on 2026-12-23, after the first run on the Snapdragon): a circle of half the ground's width, 40 m over the ground, along the same path in every way, with its own lines in the run's report. Once around takes 30 seconds by the clock (changed on 2026-12-23, after the first run on the x64 laptop: it was 1,500 frames, which that machine drew in 9 seconds, too fast to see whether the ground changes as it comes near; a way now counts as many frames as the machine draws in that time). The first run showed why. What F4 counts is whatever was looked at while a way was on, so its three figures for the tiles were of different pictures and of 271 to 1,139 frames. And the player cannot leave the 512 m that are walked on, where nearly every tile is drawn whole, so walking could not show a change of version. The ways follow one another, so a machine that warms up counts against the later ones.

## What was measured, and what was not

Measured on 2026-12-23 by a small program over `MakeGroundTiles` and `PickTileVersion` on WideGround.ground, on a cloud machine. The program is not in the repository.

| | Version 1 | Version 2 | Version 3 |
|---|---|---|---|
| Median error of the 64 tiles, in meters | 0.54 | 0.90 | 2.08 |
| Largest error of any tile, in meters | 13.4 | 14.0 | 39.7 |

- **Cutting the land into 64 tiles took about 0.2 s** on one core.
- **Within one pixel at 1080p, about half of the triangles remain.** Seen from the middle and counting every tile, also those behind the camera: 26 tiles in version 0, 11 in 1, 15 in 2 and 12 in 3, which is 1.02 million triangles of 2.16 million. Within 2 pixels it is 0.80 million and within 4 pixels 0.62 million. At 4K within one pixel it is 1.47 million.
- **That is less than [the open world](../06-open-world.md) assumed.** A facet of 11 m cast onto a 2 m grid leaves a crease at every facet edge, and a version that skips every second sample moves each crease by up to a meter. The median error of version 1, 0.54 m, is one pixel at 530 m, so within 256 m of the camera nearly everything is version 0.

Not measured, because it needs the game on a screen: whether a change of version shows, the frame time on any machine, and whether the Snapdragon's driver handles `SV_PrimitiveID`. Nothing in this ADR was seen running; the code was compiled by CI and its parts that need no GPU are tested.

## What it forecloses

- Nothing in the game as it is played. The ground, its collision and the far land are unchanged, and the tiles are a second way to draw.

## What it leaves open

- **The answer to the experiment:** a walk and a sprint toward a ridge on the Snapdragon X, in each of the three ways, and the report of that run.
- **Shadows.** The tiles take the shadows of the two maps as they are and cast none of their own. The map of what never moves still holds the ground's own shadow for the 512 m in the middle.
- **Beyond 1,024 m there is nothing** while the tiles are drawn: the far land is left out, because it lies where the tiles are.
- **A fade between versions,** if the changes show. And an error that knows how a crease looks from where the camera is, if one pixel proves stricter than the eye.
- **Heights as 16-bit numbers, and one upload for all tiles.** A tile's heights are floats, and each of its two buffers is an upload that waits for the GPU, which is 128 waits at the start. Both belong to the renderer's groundwork (phase 2).
- **`TilePS.hlsl` and `FlatPS.hlsl` say the same light twice.**

## Ended on 2026-12-23

The experiment is over and its code is removed: the tiles and their pipeline, F4, the flight on F7, `WideGround.ground` and the script that built it. Stefan saw both grounds on the flight and chose the look of the far land's large facets over the grid's ([ADR-074](ADR-074-facets-are-the-ground.md)), so the ground is no grid any more and has no tiles of one. What it leaves: a record per face read by `SV_PrimitiveID` works on both machines, which [ADR-068](ADR-068-drawing-meshes-with-shared-corners.md) builds on, and the figures above. Whether a change between versions shows was never judged. Distance versions of the facets are a later question, and nothing here answers it.
