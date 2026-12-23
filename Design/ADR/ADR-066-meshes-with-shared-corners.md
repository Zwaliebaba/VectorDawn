# ADR-066 — A mesh shares its corners and says its light once a face

Accepted on 2026-12-23, with the code that makes such a mesh. It is the first of the four parts of the renderer's groundwork in [the open world](../06-open-world.md), phase 2, which decision 8 approved. It builds on [ADR-012](ADR-012-renderer-shape.md), whose list of three vertices to a triangle stays what everything in the game builds, and on [ADR-056](ADR-056-the-ground-in-tiles.md), which drew the ground this way first.

## Context

Every mesh is a list of vertices of 28 bytes, three to a triangle, each with the normal and the color of its face. A place where six triangles meet is stored six times, and what a face is lit by three times. That is 84 bytes a triangle.

ADR-056 drew the tiles of the ground with shared corners and a record for each face, which the pixel stage finds by `SV_PrimitiveID`. On 2026-12-23 that drew correctly on the Snapdragon X's Adreno driver, the one machine it was in doubt on.

## Decision

- **`Neuron::MakeIndexedMesh` turns a list of vertices into places, indices and faces.** Two corners are one when their places are equal to the last bit. Nothing that builds vertices changes.
- **A face is 8 bytes** (`Neuron::MeshFace`): its color as before, and its normal as two numbers of 16 bits.
- **The normal is folded onto an octahedron and from there onto a square** (`PackNormal`, `UnpackNormal`). Every direction has a place, also those that point down, which the tiles' two numbers for a normal that always points up do not have.
- **A triangle whose corners disagree on normal or color is counted** (`IndexedMesh::mixedFaces`) and takes what its first corner says. A mesh that counts any cannot be drawn this way as it was made. *Changed on 2026-12-23:* normals less than half a degree apart count as the same. The first run with the count, on the x64 laptop, refused the sites, the far land and the river for 7,968 triangles. *Measured* over the 18 models in `Assets/Sites`: 5,172 of 36,582 triangles have corners whose normals are not equal to the bit, and none of them differ by more than 0.07 degrees. That is what the export and a turn leave of one flat face, and no light that fades across it.

## What was measured

On 2026-12-23, by a program that is not in the repository, on the grounds the game ships with:

| | As a list | With shared corners | |
|---|---|---|---|
| `Landscape.ground`, 131,072 triangles | 11.01 MB | 3.41 MB | 31% |
| `WideGround.ground`, 2,097,152 triangles | 176.2 MB | 54.6 MB | 31% |

Neither had a triangle whose corners disagree. A normal comes back from its two numbers within 0.01 degrees, over 20,000 directions, which a test holds.

Not measured: the models of the sites and the far land, and anything on a GPU.

## What it leaves open

- **Nothing is drawn this way yet but the tiles.** The pipeline that draws an `IndexedMesh`, and the meshes that move to it, are the next step, and need a run to be seen.
- **Whether every model is free of mixed triangles.** A light that fades across a face would be one. The next step counts them where the models are loaded.
- **`SV_PrimitiveID` and instancing.** A record is found by the triangle's number within one draw, so instances of one mesh share their faces, and a tint for each instance needs another way in.
