# ADR-049 — A halo around lights, and the light they throw on the ground

Accepted on 2026-12-22, with the code that implements it. The project owner likes the [mood board](../Art/Style/MoodBoard.jpg) itself as the target, and on it green and amber light spills and blooms. He saw the approach and its expected cost before it was built.

## Context

A lamp, a door or an emblem was a face in one bright color ([ADR-030](ADR-030-buildings.md)). It had no halo and lit nothing around it, so it looked like paint. Only the effects of the fight had halos, painted into their textures ([ADR-027](ADR-027-effect-textures.md)).

## Decision

**The halo**

- **The world is drawn into a picture of its own, and the picture goes to the screen in one draw** that adds the halo. `GraphicsDevice` gets `EndPicture` and `BeginScreen`. The HUD is drawn on the screen after that, so nothing of it glows.
- **The alpha of the picture says how much of a pixel is a light's own color.** Every pipeline that draws the world writes it: one for a glowing face, a part for a soldier's lights, none for the sky, and less with distance as the fog closes. The effects leave it alone, because their halos are in their textures.
- **`Neuron::HaloPipeline` makes that light smaller in up to six steps of half the size, and adds the steps up again**, the wider ones weaker. That spreads it widely for a few small draws.
- **The halo is added around a light and not on it.** On top of the light it turned amber into yellow and pushed green the same way, and those colors carry meaning. *Amended on 2026-12-22, below: a wide light may have a pale core.*

**The light on the ground**

- **`Game::MakeGroundLight` computes it once at load**: a grid seen from above, a sample every half meter, with the light that every glowing face of the sites throws there. Neither lamps nor ground move. *Amended on 2026-12-24:* the grid is cut in blocks and only those a lamp reaches have samples ([ADR-092](ADR-092-sites-nests-and-woods-on-the-wide-land.md)).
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

## Amended on 2026-12-22: wide lights have a pale core

Decided by the project owner: wide amber, green and cyan lights may have a pale core, never red and never a thin line.

- **`HaloComposePS.hlsl` makes the middle of a light pale by how much halo lies on it.** The halo is strongest where a light is wide on the screen, so nothing has to be marked in a model. The color is overexposed and then moved a part of the way to white, which takes amber to cream and not to pink.
- **Green needs more halo than amber and cyan,** because green is also the color of lines, and the style guide has amber as a block and cyan as a volume. A green line begins to pale when it is about 48 pixels wide. At 1080 lines that is a line of 12 cm at two and a half meters, and the camera hangs four behind the player. The halo is made of a fixed number of steps, so the 48 pixels hold at any resolution and the distance grows with it: 3.3 meters at 1440 lines.
- **Red, violet and white have none**, by a test on the light's own color.

What it forecloses: a halo with another number of steps or another strength from step to step, without setting `CORE_HALO` and `CORE_HALO_GREEN` again.

Measured on pictures drawn on the CPU: at the start of a session only the four panes of the print hall's door and the middle of its emblem change, and every other pixel is the same to the last bit. Not seen in the running game.
