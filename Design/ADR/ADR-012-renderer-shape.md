# ADR-012 — The shape of the MVP's renderer

Accepted on 2026-12-21, with the first window and the first frame.

## Context

R12 fixes Direct3D 12 and RAII for COM, and leaves the renderer's shape to an ADR: passes, render targets, resolution, scaling, window style, multisampling and text. [The MVP](../03-mvp.md) needs one terrain chunk drawn faceted and untextured, boxes, and later a skinned soldier, on one developer's machine. Nothing in it needs more than one pass.

This is the smallest shape that draws that, written down so that the next thing added is added on purpose.

## Decision

**The window**

- One window, `Neuron::Window`. **The game starts borderless over the whole primary monitor**, at the monitor's own resolution. This was the owner's call on 2026-12-21, after the first run in a framed window. A framed, resizable window is the other style, and **F11 goes between the two** while the program runs, so that a debugger on the same monitor can be reached.
- There is no exclusive full screen, and Alt+Enter is switched off. A borderless window that covers a monitor gets the same direct path to the display from the flip-model swap chain.
- The window carries the input a free camera needs: which keys are held, and how far the mouse moved while the right button was down. The playable loop brings real input and decides its own shape.

**The device and the frame**

- `Neuron::GraphicsDevice` owns the device, the one command queue, the swap chain and the frame. The device is the adapter the system lists first for high performance at feature level 12.0. Where there is no hardware adapter it is WARP, the software rasterizer, so the program still starts in a virtual machine.
- A Debug build turns the Direct3D debug layer on when the machine has it installed, and runs without it when it does not.
- The swap chain is flip-discard with two back buffers of `R8G8B8A8_UNORM`, at the size of the window's client area. There is no separate render resolution and no scaling.
- **Shading is in linear light.** The back buffer is written through an sRGB view, which encodes on write. Colors authored as sRGB are made linear in the shader.
- **One forward pass straight into the back buffer**, with a `D32_FLOAT` depth buffer. Depth runs from 0 at the near plane to 1 at the far one.
- **No multisampling.** (Four samples to a pixel since [ADR-101](ADR-101-four-samples-to-a-pixel.md).)
- A frame is presented at the vertical blank.
- One thread records one command list. The CPU may record one frame while the GPU draws the one before; a fence keeps it from getting further ahead.

**Geometry and pipelines**

- A mesh is a triangle list without an index buffer, and every vertex carries the normal of its own face. That is what makes the shading faceted, and it is a property of the data that a test can check.
- Vertices are `Neuron::MeshVertex`: position, normal and an sRGB color. There are no textures and so no descriptor heap for them. (The effect pipeline has had both since [ADR-027](ADR-027-effect-textures.md).)
- **One pipeline per look, each with its own pair of shaders.** The first is `Neuron::FlatPipeline`: a sun, a sky-and-ground ambient term and distance fog. It takes the frame's constants as a constant buffer and the object's world matrix as root constants. The skinned soldier brings a second pipeline, and does not bend this one.
- Shaders are compiled by `FXCompile` to shader model 5.1 bytecode in generated headers, as `AGENTS.md` §2 already requires. (Shader model 6.7 since [ADR-044](ADR-044-shader-model-6-7.md), which also makes it a condition for picking an adapter.)

**The layers**

- `NeuronClient` knows windows, devices, meshes, pipelines and cameras. It does not know what an arena is (R9).
- `GameApp` turns the game's world into `MeshVertex` data. That code touches no Direct3D type, so it is unit tested.

**Failure**

- A Direct3D or DXGI call that fails throws `Neuron::GraphicsFault`. The executable reports it and ends. **A removed device is not recovered from.**

## What it forecloses

Nothing that cannot be reopened by a later ADR. What is not there today, and would each be a decision:

- Text, and so any HUD that needs it.
- Multisampling, or any other antialiasing. Faceted geometry will show stair-stepped edges.
- A render resolution different from the window's, HDR output, exclusive full screen, and presenting without waiting for the vertical blank.
- A choice of the monitor the game starts on.
- Recording on more than one thread.

## What it leaves open

- **Reversed depth.** Depth of 0 at the far plane keeps precision at distance. One chunk of 250 meters does not need it; the island will.
- **Drawing while the window is being dragged to a new size.** The frame loop stops for as long as the system's sizing loop runs, and the last frame is stretched.
- **Indexed meshes and shared vertices**, when a mesh is large enough for the duplicated vertices to matter. None has been measured.
- **Whether the fog and the light belong to the pipeline or to the world.** Today they are constants the executable picks.
