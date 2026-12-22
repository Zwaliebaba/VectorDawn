# ADR-047 — A sky with clouds, and a low warm sun against blue shade

Accepted on 2026-12-22, with the code that implements it. The project owner asked for the world to match the [mood board](../Art/Style/MoodBoard.jpg) and said that he likes the board itself more than the first proposal for getting there. The sun's height of 33 degrees was decided in [the style guide](../Art/Style/README.md). The colors and the sun's direction are this change's own, picked from pictures, and are his to change.

## Context

The sky was the one color the picture was cleared to, the sun stood at 53 degrees, and shade was a dark gray. The board has a deep blue sky that pales toward the horizon, white clouds, warm light and distinctly blue shade. [ADR-040](ADR-040-the-far-land.md) ends the fog in the sky's color and left it to this step to say which color that is once the sky has more than one.

## Decision

- **`Neuron::SkyPipeline` draws the sky** as one triangle over the whole picture, at the far end of the reversed depth. It is drawn after everything solid, so a pixel that something covers is never shaded as sky, and before the effects, which are blended over it.
- **The sky is computed and has no texture.** A gradient from the horizon color to the zenith color, and clouds from five sizes of noise on a flat layer overhead. The noise is read a second time a step toward the sun, and the difference decides which side of a cloud is lit.
- **The clouds stand still**, and are the same in every run.
- **The fog ends in the horizon color**, everywhere. What is far away stands before a sky that is that color at the horizon and a little deeper above it, which is how haze looks.
- **The sun is at 33 degrees, in the west and a little to the south**, where it was in the southeast. It is brighter and warmer, and the light of the sky, which is what shade is lit by, is bluer.
- **`Neuron::ViewRaysOf` gives the directions a camera sees along**, beside the matrix the world is drawn with. A test holds the two together.

## Why the sun is where it is

The sites are seen first by a player who walks out of the hub to the north. With the sun in the north, every enemy, building and ridge on that way shows its dark side, and dark red armor stands before dark rock. With the sun behind the player everything is lit alike and the ridges look flat. From the side, the ridges show a lit and a shaded side as they do on the board, and the enemy's sites are lit at a slant.

It costs the print hall: its front faces north and is in shade, where the board shows a building of dark walls and bright lines.

## What it forecloses

- A time of day. The light is a set of constants in `WinMain.cpp`.
- A shadow on the ground from a cloud, or a cloud that covers the sun. The sun itself is not drawn.

## What it leaves open

- **Cast shadows**, which come next, and light that spills and glows.
- **Drifting clouds**: a number added to where the noise is read.
- **What it costs.** It has not been timed. It is one pixel stage over the part of the picture that is sky.

## What was and was not checked

Checked in the cloud: all ten shader stages compile to shader model 6.7 under `dxc` 1.8.2505 with warnings as errors; the new test in `CameraTests.cpp` passes under g++ 13; and pictures of nine places, with the sun in five directions, were drawn on the CPU from the game's own triangles with the same formulas.

Not checked: nothing was drawn by a GPU. The order marker, the HUD and the effects were not in the pictures. The marker and the HUD's bars have a dark backing of their own.
