# ADR-032 — The splash screen is drawn into the window by GDI

Accepted on 2026-12-22, with the code that implements it.

## Context

The package has a splash screen, `Assets/SplashScreen.scale-200.png`, and the manifest names it. We do not expect Windows to show it: the game is a full-trust desktop program, and as far as we know only the older application model gets that service. This was not confirmed in Microsoft's documentation. Without anything of its own the game's window is empty from the moment it opens until the first frame, while the device, the pipelines, the models, the textures and the server are made.

## Decision

- **The game draws the picture itself, once, right after the window opens** and before the graphics device is made. It stays in the window until the first frame is presented over it. It adds no waiting: a fast start shows it briefly.
- **GDI draws it and the Windows Imaging Component reads it.** Both are in the Windows SDK, so the dependency list stays closed (AGENTS.md R14). Direct3D cannot do it in time, because making the device is part of what the picture covers.
- **It is `Neuron::LoadSplash` and `Neuron::DrawSplash` in `NeuronClient`.** The engine is given a file and knows nothing of what is on it (R9).
- The picture takes at most two thirds of the window's width and three fifths of its height. What is around it is filled with the color of the picture's top left corner, so the picture's whole border has to be one color.
- A picture that cannot be read is no fault. The window is then empty while the game loads, as it was before.

## What it forecloses

- Movement, or a bar that shows how far the loading is. The thread that would draw it is the one that loads.

## What it leaves open

- The picture is not drawn again if something covers the window and uncovers it before the first frame. The desktop compositor normally keeps what was drawn.
