# ADR-048 — Shadows from two maps, one of them drawn once

Accepted on 2026-12-22, with the code that implements it. The project owner put cast shadows first among the effects the engine lacks, and asked to see the approach and its expected cost before it was built. Both were sent to him the same day.

## Context

Nothing cast a shadow, so buildings and soldiers seemed to float on the ground, and with the sun at 33 degrees ([ADR-047](ADR-047-the-sky-and-the-light.md)) that shows. The owner's PC draws with a Snapdragon's Adreno X1-85, which shares its memory with the processor and draws in tiles, so what is read and written costs more there than what is computed.

The land, the buildings and the sun never move. Only bodies do.

## Decision

- **`Neuron::ShadowMaps` holds two depth maps seen from the sun.** The still map has the ground, the loose cover and the buildings, and is drawn in the first frame of a session and never again (*amended on 2026-12-24:* it follows the player and is drawn again after 64 m, [ADR-092](ADR-092-sites-nests-and-woods-on-the-wide-land.md)). The moving map has the soldiers and runners and is drawn every frame.
- **The still map is 8,192 by 4,096** over all the land that can be walked. On the sculpted land a texel is 8 by 10 centimeters. The moving map is 2,048 by 2,048 over 70 meters around what the camera looks at, 3.4 centimeters a texel, and goes along with the camera in whole texels, so that the edges of shadows do not crawl.
- **Depth in the maps is reversed too**, as [ADR-040](ADR-040-the-far-land.md) asks: one is nearest the sun, and a place with nothing between it and the sun reads zero.
- **The flat and the skinned pixel stage take the darker of the two maps.** Each map is looked at four times, half a texel apart, for a soft edge. A face turned away from the sun looks at neither.
- **A face steps off itself before it asks**, along its normal and toward the sun, instead of the maps being drawn with a bias. The step is a few texels of each map.
- **The far land casts nothing and is outside both maps**, which means lit.
- **A frame has two parts.** `GraphicsDevice::BeginFrame` starts the command list, the maps are drawn, and `BeginPicture` binds and clears the screen. Drawing the maps in the middle of the picture would make a GPU that draws in tiles store and load the whole picture once more.
- **The device times both parts on the GPU's clock**, and the run report says what they took and at which size.

## Why not the usual way

Three or four maps for near, middle and far, all drawn every frame, are what most games do. They would draw the land and the buildings several times a frame to find shadows that are the same as in the last one. They are needed when the sun moves or the world is too large for one map, and neither is so here.

## What it forecloses

- A time of day, unless the still map is drawn again as the sun moves.
- A building that falls or a door that opens, until it is drawn into the moving map instead of the still one.
- Land much larger than 512 meters on a side. At twice the side the texels of the still map are twice as coarse.

## What it leaves open

- **The shadow of a body more than about 60 meters ahead.** It fades out before that.
- **Memory:** the still map takes 64 MB and the moving one 8 MB. Half the still map's size would be the first thing to give up.
- **How soft an edge is.** It is as wide near its caster as far from it.

## What was and was not checked

Expected cost, calculated from the published figures of the Adreno X1-85: 0.5 to 1 millisecond of the 16.7 that a frame has at 60 a second, most of it for reading the maps. **It has not been measured.** The run report of the first run gives the number.

Checked in the cloud: all twelve shader stages compile to shader model 6.7 under `dxc` 1.8.2505 with warnings as errors; the new tests in `ShadowViewTests.cpp` pass under g++ 13; and pictures of six places were drawn on the CPU with the game's own matrices and triangles, the formulas of the pixel stages, and depth rounded to 16 bits. They show no lit face that shades itself and no shadow that comes loose from its caster.

Not checked: nothing was drawn by a GPU, so neither the resource states nor the root signatures have been exercised by the debug layer.
