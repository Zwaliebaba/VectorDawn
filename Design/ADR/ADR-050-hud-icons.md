# ADR-050 — The overlay may show icons, one file each, as the layers of one texture

Accepted on 2026-12-22, with the code that implements it. The owner decided the same day that the HUD's icons are DDS textures; how they reach the screen is decided here. The numbers from 046 were taken by work running beside this one, so this file starts at 050.

## Context

[ADR-022](ADR-022-hud-overlay.md) drew the HUD from flat triangles with no texture. The [HUD design](../05-hud.md) has thirteen icons, which are files under `Design/Art/Hud`. [ADR-027](ADR-027-effect-textures.md) already has a reader for one-channel `.dds` files and a way to draw several as the layers of one texture.

## Decision

- **`Neuron::OverlayPipeline` holds one texture with a layer for each icon it is given, and a vertex may name a layer.** `Neuron::OverlayVertex` gains where the corner is in the icon and which layer, and goes from 12 to 24 bytes. A layer below zero is no icon, which is what a vertex is until something says otherwise, so everything drawn before is drawn as it was. Still one pipeline state and one draw a frame.
- **A texel is an amount, not a color**, as in ADR-027. It scales how opaque the vertex's color is. One file serves bright, dim, cyan and lime. The portrait has two colors and is therefore two icons, the armor and the visor over it.
- **One file for each icon and no atlas.** An atlas bleeds between neighbors in the small mips and needs a table of where everything is. The price is that every icon has one size: 128 texels square with 8 mips.
- **`Neuron::TextureLayers` holds the texture and its view, for both pipelines.** It was in `EffectPipeline`, and the overlay would have been the second copy. `Game::LoadTextureFiles` is the same step on the game's side.
- **`Game::HudIcon` names the icons in the order of the layers**, and `Game::LoadHudIcons` reads all of them or none.
- **The files are in `VectorDawn/Assets/Hud`**, a new content folder that takes `.dds` and nothing else. AGENTS.md, `Build/CheckProjectFiles.py` and its test say so.

## What it changes in earlier decisions

ADR-022's "no texture" no longer holds. The rest of it stands.

## What it forecloses

- Icons of different sizes, and icons with more than one color in one file.
- More than one texture in the overlay. The minimap's ground needs a second one, and that is its own change.

## What it leaves open

- **What is drawn when the files are missing.** The pipeline then has one layer that is full everywhere, so an icon would be a plain square. Whoever draws the HUD asks whether there are icons and leaves them out. Nothing draws an icon yet.
- **Text as a texture.** The block font of [ADR-037](ADR-037-orders-and-the-terminal.md) stays.

## What was and was not checked

A frame's slot of 24,576 vertices goes from 294,912 to 589,824 bytes, from the size of the struct. The thirteen files are read by the game's own reader in a unit test. The Direct3D code was compiled against the MinGW headers and not run. Not checked: how an icon looks on a GPU, because nothing in the game shows one yet.
