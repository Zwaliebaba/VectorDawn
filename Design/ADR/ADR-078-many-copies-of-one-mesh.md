# ADR-078: Many copies of one mesh in one draw

Accepted on 2026-12-23. Stefan chose on that day that drawing many copies of a model comes next, so that the trees of `Design/Art/Nature` can stand in the hub ([the open world](../06-open-world.md), section 6). It is the instancing of the renderer groundwork he decided that morning. It builds on [ADR-066](ADR-066-meshes-with-shared-corners.md) and [ADR-068](ADR-068-drawing-meshes-with-shared-corners.md).

## What is decided

- **A copy is where a mesh stands, how large it is and how far it is turned around +Y** (`Neuron::MeshCopy`, 20 bytes). The turn is that of a placed piece: to the right seen from above. There is no tilt and no stretch along one axis; the trees need neither, and a full matrix is 2.4 times the bytes for every copy.
- **The copies of a mesh are a buffer of their own on the GPU** (`Neuron::FaceCopies`), read once for each instance. They are made once and do not change. Nothing is written to it per frame.
- **One draw draws them all:** `FacePipeline::Draw` with a mesh and its copies. The vertex stage (`FaceCopiesVS.hlsl`) places a corner as `Neuron::PlaceInCopy` does, which the tests hold to the convention. A triangle's number starts again with every copy, so the record of a face ([ADR-068](ADR-068-drawing-meshes-with-shared-corners.md)) is found the same way in each.
- **The pixel stage is the one there was.** `FacePS.hlsl` takes the cosine and sine of the copy's turn from the vertex stage and turns the face's normal by it; `FaceVS.hlsl` hands it no turn. So the light is not said a third time.
- **The shadow maps draw copies too** (`ShadowMaps::Draw` with a mesh and its copies, `ShadowCopiesVS.hlsl`), so that what stands in many copies casts like everything else. `Neuron::BoundsOfCopies` says the box around them, for the view of the still map.

## What was checked

On 2026-12-23: the four shaders compile with dxc 1.8 as Shader Model 6.7 with warnings as errors. The tests of `MeshCopy` (5) pass with g++ 13. Nothing was drawn: no code calls the new draws yet, and no time was measured.

## What it leaves open

- **Nothing is culled.** Every copy is drawn every frame, in the picture. For the hub's 512 m that is meant; for 2 km the copies have to be kept by cell and the cells culled.
- **How many copies fit in a frame of 8.3 ms** on the x64 laptop is not known. It takes a run with trees in it.
- **Distance versions of a copied mesh,** and copies that move or come and go.
- **The models that are drawn in copies have to be loaded as meshes of their own.** Today a site's models are poured into one list of vertices (`Game::MakeSiteVertices`).
