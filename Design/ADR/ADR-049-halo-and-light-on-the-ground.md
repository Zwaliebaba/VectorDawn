# ADR-049 — A halo around lights, and the light they throw on the ground

Accepted on 2026-12-22, with the code that implements it. The project owner likes the [mood board](../Art/Style/MoodBoard.jpg) itself as the target, and on it green and amber light spills and blooms. He saw the approach and its expected cost before it was built.

## Context

A lamp, a door or an emblem was a face in one bright color ([ADR-030](ADR-030-buildings.md)). It had no halo and lit nothing around it, so it looked like paint. Only the effects of the fight had halos, painted into their textures ([ADR-027](ADR-027-effect-textures.md)).

## Decision

**The halo**

- **The world is drawn into a picture of its own, and the picture goes to the screen in one draw** that adds the halo. `GraphicsDevice` gets `EndPicture` and `BeginScreen`. The HUD is drawn on the screen after that, so nothing of it glows.
- **The alpha of the picture says how much of a pixel is a light's own color.** Every pipeline that draws the world writes it: one for a glowing face, a part for a soldier's lights, none for the sky, and less with distance as the fog closes. The effects leave it alone, because their halos are in their textures.
- **`Neuron::HaloPipeline` makes that light smaller in up to six steps of half the size, and adds the steps up again**, the wider ones weaker. That spreads it widely for a few small draws.
- **The halo is added around a light and not on it.** On top of the light it turned amber into yellow and pushed green the same way, and those colors carry meaning.

**The light on the ground**

- **`Game::MakeGroundLight` computes it once at load**: a grid seen from above, a sample every half meter, with the light that every glowing face of the sites throws there. Neither lamps nor ground move.
- **Faces that are turned up add it to the light of the sun and the sky.** Inside the blocks of a building it is dark, so that nothing shows on a roof.
- **The grid is a plain buffer** that the flat pixel stage reads and blends itself. A texture would need a place in the descriptor heap that the shadow maps already fill, and one more way of loading textures.

## What it forecloses

- Lights that switch, flicker or change hands, as light on the ground. Their halo follows at once; the grid would have to be computed again.
- Alpha in the picture for anything else.

## What it leaves open

- **Walls and bodies are not lit by lamps.** The halo covers some of that for the eye.
- **A wall does not stop lamp light.** A lamp shines through a thin wall onto the ground behind it if it faces that way.
- **How strong both are**, which was picked from pictures by daylight: `HALO_STRENGTH` in `HaloComposePS.hlsl` and `LIGHT_PER_SQUARE_METER` in `LightSpill.cpp`.

## What was and was not checked

Expected cost, calculated for the Adreno X1-85: 0.5 to 1.5 milliseconds a frame, growing with the resolution. **It has not been measured.** The run report now times the halo and the HUD on a line of their own.

Checked in the cloud: all sixteen shader stages compile to shader model 6.7 under `dxc` 1.8.2505 with warnings as errors; the new tests in `LightSpillTests.cpp` pass under g++ 13; the grid of the sculpted land takes 70 milliseconds to compute there in an optimized build; and pictures of six places were drawn on the CPU with that grid and the shaders' formulas.

Not checked: nothing was drawn by a GPU, so neither the resource states nor the root signatures have been exercised by the debug layer.
