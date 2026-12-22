# ADR-027 — The fight's lights may show a texture, read by the engine's own DDS reader

Accepted on 2026-12-22, with the code that implements it. Stefan chose it on a decision card the same day, over soft edges computed in the shader and over leaving the effects as they were.

## Context

[ADR-012](ADR-012-renderer-shape.md) drew a renderer with no textures and so no descriptor heap for them, and [ADR-025](ADR-025-combat-effects-and-sides.md) built the fight's lights inside that: every flash, spark and ring is hard-edged triangles, and it lists textured effects among what it forecloses.

That holds for a bolt, a tracer and the streak of a dash, which are simple shapes that read well as solids. It holds badly for four things. A muzzle flash made of five spindles is a caltrop, not a flame. Sparks are eight triangles each and there can only be six of them. A hit on a shield is a plain ring where the art shows cells. And nothing can be soft at all, which the concept art ([`EnvironmentConcept01.png`](../Art/EnvironmentConcept01.png)) is wherever a light strip blooms. A shape with that much detail costs thousands of triangles or one texture.

The textures are in [`Design/Art/Effect`](../Art/Effect/README.md): five of them, 256 texels square, one channel, made in code in the art's style of flat-sided shards, with only the glow soft.

The dependency list is closed (AGENTS.md R14), so DirectXTex and the DDS loader of the DirectX Tool Kit are not there to read them.

## Decision

**The engine**

- **`Neuron::EffectPipeline` holds one texture with a layer for each image it is given**, and a vertex may name a layer. `Neuron::EffectVertex` gains where the corner is in the texture and which layer, and is 40 bytes. A layer below zero is no texture, which is what every vertex is until something says otherwise, so the shapes of ADR-025 are drawn as they were.
- **A texel is an amount, not a color**: how much of the triangle's light and of its cover there is at that point, from none to all. The color stays on the vertex, so one texture serves both sides and every weapon.
- **Still one pipeline state and one draw a frame.** The layers are one `Texture2DArray`, so nothing is sorted or batched by texture. Given no images, the pipeline makes one layer of one block that is all light, and the shader has something to read either way.
- **The sampler is fixed**: linear between texels and between mips, clamped at the edge. It is a static sampler of the root signature. The pipeline owns a descriptor heap of one view, the first the renderer has.
- **`Neuron::ParseDds` and `LoadDds` read a `.dds` file into a `Neuron::DdsImage`.** The reader is about 150 lines and reads only what the game stores: the DX10 header, one flat image, `BC4_UNORM`, with its mips. Anything else is refused with a `DdsFault` that says why. Like the model reader ([ADR-019](ADR-019-skinned-meshes.md)) it trusts nothing in the file: every size is held against the bytes that are there.
- **`Neuron::GraphicsDevice::CreateStaticTextureArray` puts images on the GPU**, by the same staging copy as `CreateStaticBuffer`, and waits for it.
- The engine does not know what a layer shows (R9).

**The game**

- **`Game::EffectTexture` names the five textures in the order of the layers**, and `Game::LoadEffectTextures` reads them from `Design/Art/Effect`, found from the executable's directory as the soldier's model is. It returns all five or none.
- **`Game::CombatEffects::Build` has a second form that takes the eye.** The first form is ADR-025's and names no texture. The executable calls the second when the textures were read and the first when they were not, so a tree without the files still shows a fight. That is silent, as the soldier's fallback to boxes is.
- **A sheet shows a texture** (`Game::AppendSheet`, `AppendFlatSheet`, `AppendFacingSheet`, `AppendCrossedSheets`). Most are placed in the world by what they belong to and need no camera. The glow is the exception: it is turned to the eye, which is why the second form of `Build` takes one.
- **A muzzle flash** is the front texture across the muzzle, the side texture on two sheets crossed along the barrel, and a glow. Each flash is turned by the golden angle from the one before, so automatic fire does not stamp one picture.
- **A hit on a shield** is the ripple texture on a sheet facing the shooter, growing as the ring did. **A hit on plating**, and a shot ending on ground or cover, is the sparks texture on three sheets each square to the other two, so that it is seen from any side. **A shield breaking** is both. Each is drawn five centimeters off the surface it is on, toward the shooter, so that the surface does not cut it in half.
- **A bolt keeps its two spindles and gains a glow at its head**, turned to the eye. A bolt coming straight at the player is the one that has to be seen, and from that side the glow is most of what there is of it.
- **A tracer and the streak of a dash are as they were.** The ring at the start of a dash gets a glow behind it.
- Vertices, counted from the code: a bolt is 54, a muzzle flash 24, a hit on a shield 12, a hit on plating 24, a shield breaking 30, a shot ending on cover 18. That is fewer than without textures for everything but the bolt. A frame's slot of 18,000 vertices is now 720,000 bytes.

## What it changes in earlier decisions

- ADR-012's "there are no textures and so no descriptor heap for them" now holds for the flat and the skinned pipeline only.
- ADR-025's first entry under what it forecloses, textured effects, is lifted. The rest of it stands, and its shapes are still what is drawn where no texture is.

## What it forecloses

- Colored textures. A texture is one channel; a flame that goes from white to red along its length is done with vertex light or not at all.
- Textures of different sizes or formats in the effect pipeline. Layers of one texture have one shape, and `LoadEffectTextures` gives none when they differ.
- A flip-book: a flash that changes its picture as it ages. A layer is one picture. Age changes size and brightness only.
- Reading `.dds` files the game did not make: other formats, cubes, arrays, the headers from before DX10.

## What it leaves open

- **Textures on the terrain, on cover and on soldiers.** This decision is about light. The reader and the upload would serve, with more formats; the flat and skinned pipelines, their vertices and the model reader would all have to change, and the art direction of flat faceted color says not to.
- **Soft particles.** A sheet that crosses the ground or a wall ends on a hard line there. Fading it by the depth behind it needs the depth buffer as a texture.
- **Sorting.** Sheets with cover are still drawn in the order they were built, as ADR-025's effects are.
- **Streaming and packaging.** The files are read from the design tree at start, all at once, as the models are.

## What was and was not checked

Checked without a GPU: the reader, against files built in the tests and against the five real files; the sheets; and the textured effects, by 29 more unit tests (76 with those of ADR-025 and the soldier cast), run on Linux under g++ 13 with the address and undefined-behavior sanitizers. The Direct3D code was compiled, but not linked or run, against the MinGW headers. The shaders compile without warnings under the DirectX Shader Compiler for shader model 6.0, which is not the `fxc` at 5.1 that the build uses.

Not checked, because nothing here has a GPU: that the texture is created and copied without a complaint from the debug layer, that the five files decode on a GPU as the generator's own decoder says they do, and how any of it looks. Every size, brightness and cover of the textured look is a first guess.
