# ADR-101: Four samples to a pixel

Status: accepted, 2026-12-28. The fourth of the seven steps toward a better looking fight. It changes "No multisampling" in [ADR-012](ADR-012-renderer-shape.md).

## Context

This world is all hard edges, and every one of them was a staircase that crawled when the camera moved. A soldier at 60 meters is some 30 pixels tall, so the steps are part of its shape.

## Decision

1. **The picture of the world and its depth have four samples to a pixel.** `GraphicsDevice::PICTURE_SAMPLING` says so once, and every pipeline that draws into the picture names it. Every device of feature level 12.0 can do four in these formats, so nothing is asked and there is no other path.
2. **They come to one sample when the picture ends,** before the halo reads it. The mean is taken in linear light. The picture's alpha, which says how much of a pixel is a light's own (ADR-049), is averaged with it, so the halo works as before.
3. **The screen has one sample and no depth buffer.** The halo and the HUD drew with the depth buffer bound though neither read it.
4. **Falling water works out its own samples.** The edges of its shards are made in the pixel shader and not by triangles, so it asks for each of the four samples whether a shard is there (`CascadePS.hlsl`), and shades once.
5. **Neither the samples nor the depth are kept after the picture,** and the command list says so, for a GPU that draws in tiles.

## Why

- **Not antialiasing from earlier frames.** It smears what moves, and here thin bolts and small soldiers move. It would also need the motion of every body.
- **Not a filter over the finished picture.** It cannot bring back a rifle or an antenna that fell between two pixels.
- **Not a render pass that resolves in the tile.** It would save a GPU like the Adreno a round trip through memory, but no descriptor heap may be set within one, and the effects set theirs. It is the next thing to try if the picture turns out to cost too much there.
- **Not a setting yet.** What it costs is not known. It becomes one if it takes more than 1.5 ms on the ARM64 PC.

## What it takes

Memory for color and depth grows fourfold, plus the picture the samples come to: about 75 MB at 1920 by 1080, which was 17, and about 199 MB at 2880 by 1920, which was 44. The run report names the number of samples beside the time of the picture.

## Checked, and not

*Checked* in the cloud: the shaders compile with dxc for 6.7 without warnings, and were run with four samples on a software graphics driver and looked at.

*Not checked:* the game on a GPU, and the time it takes.
