# ADR-051 — The HUD shows the soldier, its modules, the order and a map, in the arrangement of Earthrise

Accepted on 2026-12-22, with the code that implements it. The owner chose the arrangement and the bars of whoever was hit last on the same day. What each part looks like and why is in [the HUD design](../05-hud.md). This is about how it is built.

## Context

[ADR-022](ADR-022-hud-overlay.md) made a HUD of a crosshair, two bars at the bottom and rows of marks. [ADR-037](ADR-037-orders-and-the-terminal.md), ADR-042 and [ADR-045](ADR-045-two-modules-at-the-terminal.md) each added lines of text at the top for what they brought. [ADR-050](ADR-050-hud-icons.md) lets the overlay show icons.

## Decision

- **`Game::HudPainter` is what the parts are made with:** plates with a lit edge, icons, text and the colors of the design. It knows whether there are icons and leaves them out when there are none, so no part has to ask.
- **`Game::Hud` is the soldier and the fight, `Game::OrderGuide` is the order, the money and the map.** The guide draws nothing on ground without a hub, as before, so the arena on F8 has no map and keeps its rows for the wave and the deaths. On land with orders those rows are not shown.
- **The corners of the HUD are those of a 16:9 picture in the middle of a wider one.** In a picture narrower than 1500 pixels at 1080 lines the whole HUD shrinks, so that its corners keep clear of the order between them.
- **The map's ground is made when the session starts, from the heights** (`Game::MakeGroundRelief`): 512 texels square, one channel, one mip, 128 KB on the GPU. It cannot be out of date, and there is no file to keep.
- **The overlay may show one picture besides its icons.** A vertex that names the layer `OVERLAY_PICTURE_LAYER` shows it. `Neuron::TextureLayers` holds a texture for each set of images it is given, in one descriptor heap, because only one such heap can be bound at a time. Still one pipeline state and one draw a frame.
- **Where a hit came from is the event's own direction, turned round.** It points at where the shooter was when it fired. At most four shooters are pointed at, and a fifth takes the place of the oldest.
- **The bars of whoever was hit last are full at the most that soldier has been seen with since it stood up.** An enemy's strength is not sent, and a bar that starts at half would say the wrong thing. They are read from the newest snapshot and not from the moment the soldiers are drawn at, so they move with the hit mark.
- **The mark over a place floats over the highest block that stands there,** and is not shown when it is out of the picture. The map says which way to turn.

## What it changes in earlier decisions

- ADR-022: the bars move to the top left, and the flash of a broken shield is white, because red is the enemy's. The HUD has text now.
- ADR-037: "NO ORDER", the count in words and the hollow mark at the edge of the picture are gone.
- ADR-045: the two lines under the money are slots now. The keys are the same.
- ADR-050: the overlay has a second texture.

## What it forecloses

- A picture in the overlay with a color of its own. It is an amount of the vertex's color, as an icon is.
- An enemy on the map. The guide is not given where they are.

## What it leaves open

- **What an enemy is worth when it was never seen whole.** One that joins a snapshot already hurt has bars that read too full. A garrison is known from when the order is taken, so it does not happen today.
- **The highlight of the terminal's panel** is still lime, which the style guide does not want.

## What was and was not checked

The parts are unit tested, and pictures were drawn from the vertices this code makes, with a rasterizer on the CPU that blends as the pipeline does, at 1280 x 720, 1920 x 1080 and 3440 x 1440. The fight in those pictures is 2,415 vertices of the 24,576 there are. The Direct3D code was compiled and not run. Not checked: how it looks and moves on a GPU, and how it reads in a real fight.
