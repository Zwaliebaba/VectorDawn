# ADR-068 — The still meshes can be drawn with shared corners, beside the lists

Accepted on 2026-12-23, with the code that implements it. Second step of the renderer's groundwork in [the open world](../06-open-world.md), phase 2, after [ADR-066](ADR-066-meshes-with-shared-corners.md), which made such a mesh and drew nothing.

## Context

ADR-066 measured that the ground takes 31% of its bytes with shared corners. Nothing but the tiles of [ADR-056](ADR-056-the-ground-in-tiles.md) was drawn that way, and those have a normal that always points up and no world matrix. The code is written on a machine without Windows and without a screen, so a change of how every still thing is drawn cannot be seen by whoever writes it.

## Decision

- **`Neuron::FacePipeline` draws a `Neuron::FaceMesh`:** places of 12 bytes, indices of two bytes or four, and the records of ADR-066. Its vertex stage moves a place and nothing else. Its pixel stage is the flat pipeline's, with the color and the normal read from the triangle's record by `SV_PrimitiveID`, the normal unfolded from its two numbers and turned by the mesh's world matrix.
- **It draws in the flat pipeline's light,** as the tiles do: the same frame constants, shadow maps and light on the ground, bound from the flat pipeline after that has begun.
- **The ground, the sites, the far land and the river are made both ways, and F8 chooses.** The game starts with the lists, as before. With F8 a mesh that has no triangle whose corners disagree is drawn with shared corners, and one that has any stays a list.
- **The run's report says what it found:** how many of the four can be drawn so, how many triangles disagree, the bytes both ways, and the picture's time on the GPU with F8 off and on.
- **The shadow maps are still drawn from the lists.** They read places only, and moving them is the step after this has been seen.

## What was checked

On 2026-12-23: the two shaders compile with dxc 1.8 as Shader Model 6.7 with warnings as errors. Nothing was drawn. The lighting in `FacePS.hlsl` is `TilePS.hlsl`'s, which drew correctly on the Snapdragon X; what is new is the unfolding of the normal and the world matrix, and `IndexedMeshTests` holds the C++ side of that unfolding to 0.01 degrees.

## What it costs

- **Both copies of every still mesh are on the GPU** until the lists go. For the 512 m ground that is 3.4 MB more.
- **A third copy of the pixel stage's lighting,** kept the same by hand in `FlatPS.hlsl`, `TilePS.hlsl` and `FacePS.hlsl`. The lists going is what ends that.

## What it leaves open

- **Whether the picture is the same.** That takes a run: F8 on and off, looking at the ground, a site and the far land.
- **Making shared corners the only way,** for the picture and the shadow maps, and removing the lists and F8. After the run.
- **The bodies that are boxes, and everything that is skinned,** stay as they are.

## Shared corners are the only way (2026-12-23)

Stefan ran the game on the x64 laptop with F8 on and off: "F8 does not give a difference". The run's report had 4 of 4 still meshes drawn with shared corners. So the two open points above are closed:

- **The ground, the sites, the far land and the river are made once,** as a `Neuron::FaceMesh`, and drawn by the face pipeline. The lists of vertices are no longer put on the GPU for them, and F8 is gone.
- **The still shadow map draws the same meshes** (`ShadowMaps::Draw` for a `FaceMesh`). Its vertex stage reads a place and nothing else, so the pipeline state it had serves; the mesh binds its places and its indices (`FaceMesh::DrawPlaces`). A `FaceMesh` says the box around its places (`Around`), which the still map's view is made from.
- **A mesh with triangles whose corners disagree is drawn all the same,** each such triangle by what its first corner says ([ADR-066](ADR-066-meshes-with-shared-corners.md)). Before, such a mesh fell back to its list. The run's report counts those triangles, so a model that is not drawn as it was made is seen there; in the run above there were none.
- **The run's report** says how many still meshes and triangles there are, what they take on the GPU, and what they would take as lists. It no longer has the picture's time each way: there is one way.

Not seen running yet in this form: the shadows of the ground and the sites drawn from shared corners. The bodies that are boxes, and everything that is skinned, stay as they are.
