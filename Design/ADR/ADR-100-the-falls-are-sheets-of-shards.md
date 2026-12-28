# ADR-100: The falls are sheets of shards, with thin mist

Status: accepted, 2026-12-28, and replaced the same day by [ADR-105](ADR-105-the-falls-are-triangles-that-fall.md), except that mist is allowed where water lands. The third of the seven steps toward a better looking fight. It replaces how [ADR-084](ADR-084-the-water-of-the-falls-moves.md) draws falling water, and allows mist where water lands, which the decision of 2026-12-23 ruled out.

## Context

Stefan on 2026-12-28, about volumetric rendering: "And volumteric rendering for the waterfall? That still looks not good at all." The falls were solid slabs, 1 to 3 m wide, that slid down at one speed each. That reads as sliding tiles: water that falls speeds up, and pulls apart as it does. He was shown pictures of sheets of shards without mist, with thin mist and with thick mist, and chose thin mist.

## Decision

1. **A fall is four curved sheets of flat shards,** made in the shaders (`CascadeVS.hlsl`, `CascadePS.hlsl`) from the fall's line and landing. A sheet bends as water bends that comes over an edge. The one at the rock is closed, and each further out has smaller shards and more room between them.
2. **A shard is a piece of the fall's time and not of its height.** It keeps the moment it came over the lip, so it speeds up and stretches as real water does, and nothing has to be moved.
3. **Foam lies on the pool and drifts out,** in flat flakes that get fewer. A fall has a pool where the river starts at its landing. The far fall lands on rock and has none.
4. **Spray leaps at the foot** as copies of the shard that ADR-084 has, but many and small: about 35 to a meter of width, most of them low.
5. **Thin mist stands over the landing:** fourteen soft sheets that turn to the eye, none covering more than a fifth of what is behind it. It is drawn after the sky and before the lights of the fight, and thins near the eye. This holds for water that lands and for nothing else: smoke, fire and dust stay out.
6. **A wider fall has larger pieces,** up to three times, so that the far one is not made of specks. A shard smaller than a pixel turns even instead of glittering.

## Why

- **Not volumetric.** Marching through a volume costs a pass over many pixels for a soft look, and this world is made of facets. What was wrong was the motion, not the lack of depth.
- **Not more copies.** The shards of both falls would be thousands of copies written every frame. In the shader they cost 720 vertices a fall.
- **The clock starts over after 4096 seconds,** so that a float still counts it finely. The water jumps once when it does.

## Checked, and not

*Checked* in the cloud: all 372 tests of `GameAppTests` with g++ 13; the shaders compile with dxc for 6.7 without warnings. The game's own shaders were then run on a software graphics driver (translated to GLSL), with the deployed land, trees, sky and light, and looked at from near and far and in motion.

*Not checked:* the game on a GPU, and what it costs there. The water throws no shadow and gets none, as before.
