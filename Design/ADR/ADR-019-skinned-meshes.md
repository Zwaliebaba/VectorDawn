# ADR-019 — Skinned meshes: the .cmo reader and the second pipeline

Accepted on 2026-12-21, with the code that implements it.

## Context

[The MVP](../03-mvp.md) draws a soldier of 20 bones holding a rifle of two, both delivered as Visual Studio `.cmo` files under [`Design/Art/Model`](../Art/Model/README.md). [ADR-012](ADR-012-renderer-shape.md) says a skinned soldier brings a second pipeline and does not bend the first. The model directory ships a reference reader, `CmoReader.h`. It is written to another codebase's habits (exceptions, packed structs, its own namespace), and a review found that it does not hold a vertex's bone indices or a triangle's vertex indices against the counts they index, and that it ignores bytes left over at the end of a file.

## Decision

**The reader**

- **`Neuron::ParseCmo` in `NeuronClient` reads a `.cmo` file into `Neuron::CmoModel`**, and `Neuron::LoadCmo` does the same from disk. It is a port of the reference reader, which stays in `Design/` as the format's description and is not compiled.
- **It reports a fault and does not throw.** `Neuron::CmoFault` says why a file was refused, and a refused file leaves an empty model.
- **It trusts nothing in the file.** The file is read a field at a time, little-endian, so no struct has to match its layout. Every count is held against the bytes left before anything of that size is reserved. Refused, each with a test: a file cut short at any byte; bytes after the last mesh; a part that names a buffer, a material or a run of indices that is not there, or that starts in the middle of a triangle; an index past the vertices of its part; skin weights that do not pair with the vertices or have no skeleton; a bone index past the skeleton, in a vertex or in a key, used slot or not; a parent that is not a bone, and parents in a circle; a matrix with a value that is not a number or with an axis of no length; a clip or key whose time is not a number, or a clip that ends before it starts; a weight outside 0 to 1; and more than 1024 bones.
- **A model that comes back can be indexed by its own numbers without another check**, and the code that uses one relies on that. A test spoils every byte of a small file in turn and runs whatever the reader accepts through everything downstream.
- **It keeps what is drawn with.** Position, normal, skin weights, the four material colors, bones and clips. Tangents, vertex colors, texture coordinates and texture names are read past: ADR-012 has no textures.
- **A pose is translation, rotation and scale for each bone** (`Neuron::BoneTransform`, `Neuron::BonePose`), and keys are taken apart into that form once, at load. Two poses blend bone by bone in that form and do not as matrices, and [ADR-020](ADR-020-soldier-animation.md) blends a great deal.
- **`Neuron::MirrorX` takes a mesh into the left-handed world of [ADR-007](ADR-007-world-conventions.md)**: positions, normals, bones and keys are mirrored across X and every triangle's winding is turned, so the mesh still faces +Z and is seen from the side on which its corners run clockwise. On a pose it is exact: a translation changes the sign of X and a rotation the signs of Y and Z, and nothing is taken apart a second time.
- **Matrices are `DirectX::XMFLOAT4X4` used as the shaders use them**: a point is a row vector on the left and the translation is the fourth row.

**The pipeline**

- **`Neuron::SkinnedPipeline` is the second look**, with its own pair of shaders. `Neuron::FlatPipeline` is untouched, and lends its `FrameDesc`: the two share one sun, sky, ground and fog, and each keeps its own copy of the constants.
- **A skinned vertex is `Neuron::SkinnedVertex`, 44 bytes**: position, normal, four bone indices as bytes and four weights. `Neuron::MakeSkinnedMeshData` lays a `CmoMesh` out as one vertex buffer, one 16-bit index buffer and a list of parts. Skinned meshes are indexed; the flat pipeline's are still not.
- **A mesh has at most 32 bones** (`MAX_SKIN_BONES`). The shader declares a palette that long, and a slot of it is 2048 bytes, a whole number of constant-buffer blocks.
- **The palette of a draw takes a vertex from the pose the mesh was made in all the way to the world.** `Neuron::ComputeSkinPalette` multiplies the world matrix in on the CPU, so the vertex shader has no world matrix and a rifle in a hand needs no special case: its palette is its own bones, then the hand, then the world.
- **A frame makes at most 128 skinned draws** (`MAX_DRAWS_PER_FRAME`), each with its own slot of bones in a buffer that stays mapped: 512 KB for the two frames in flight. A draw past the limit is refused and returns false. A soldier and its rifle are two draws, so the limit is 64 soldiers on screen; a snapshot carries at most 40 besides the player.
- **A part's material goes in as root constants**: diffuse, specular with its power, and emissive, authored as sRGB and made linear in the shader. The pixel shader adds a highlight where the sun reflects toward the camera, because the visor is authored for one, and uses the mesh's own normals, so a chamfered plate shades as a curve. This is the one place where the skinned look is not the flat one.
- **A mesh without a skeleton hangs whole from one bone**, so the static `rifle.cmo` draws through the same pipeline with a palette of one matrix.

## What it forecloses

- Textured or normal-mapped characters, until the reader keeps what it now reads past and a pipeline samples it.
- More than four bones to a vertex, more than 32 to a mesh, and more than 65,536 vertices to a mesh.
- Dual-quaternion or any other skinning than linear blend. Elbows and knees thin slightly at deep bends, as the model's notes say.

## What it leaves open

- **Where the game's files live.** The MVP reads the two models from `Design/Art/Model`, found by walking up from the working directory (`Game::FindSoldierModelDirectory`). That works for a build run from inside the repository and for nothing else. A packaged game needs the models beside the executable or inside it, and that is a decision about the build.
- **Culling.** Every skinned draw is sent to the GPU, in view or not. The model's notes give padded bounds for when that matters.
- **Skinning on the GPU for many soldiers.** Poses and palettes are worked out on the CPU, one soldier at a time. Measured on the cloud container that built this (g++ 13 at -O2, one core): 2.6 microseconds for one soldier's update and both palettes, so 64 soldiers are about 0.2 milliseconds a frame. It has not been measured with MSVC or on the developer's machine.

## What was and was not checked

Checked without a GPU: the reader, the pose math, the mirror and the mesh layout, by 46 unit tests in `NeuronClientTests`, and the real files by the tests of ADR-020. The two shaders compile without warnings under the DirectX Shader Compiler for shader model 6.0 on Linux, which is not the `fxc` at 5.1 that the build uses. `SkinnedPipeline`, `SkinnedMesh` and the shaders have not drawn a frame: that takes the executable, which another change wires up.
