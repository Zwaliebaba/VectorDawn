# ADR-104: What printing leaves on a surface

Status: accepted, 2026-12-28. The last of the seven steps toward a better looking fight. It builds decision 15 of [the open world](../06-open-world.md): shared tiling surfaces with color, normal and roughness.

## Context

A face was one color from edge to edge. Seen from the camera behind a soldier, half of the picture was one flat tone of ground, and nothing on a wall said how large it was or how far away.

## Decision

1. **Paving, plate and rock carry a tile** on faces close by. `Neuron::Surface` ([ADR-103](ADR-103-what-surfaces-throw-back.md)) says which. Glass, water, leaves and what is dull carry none.
2. **A tile says how light, how rough and how leaning a surface is, and not what color.** That is what is left of the color map that was decided: the face keeps its color and the tile makes it a little lighter or darker. Two textures a surface with two channels each, in BC5, all in one texture array: 8.4 MB.
3. **Where a tile lies follows from the place on the mesh,** seen from the side a face is turned to most. No model needs texture coordinates. Neighboring faces that are turned the same way share one tile without a seam, layers lie level on walls, and a case that is carried takes its tile along.
4. **Relief changes the light of the sun, the sky and the fight,** and never the shadow maps or the lamps on the ground, which go by the face.
5. **A tile fades between 45 and 75 m** and is not read past that. Its mean changes nothing, so nothing is seen to change there.
6. **The tiles are made in code** by `Design/Art/Surface/tools/build.py`, and lie in `Assets/Surfaces`, a new folder of deployed content. Without them the faces are drawn as before.
7. **The face pipeline has a descriptor heap of its own,** with the shadow maps and the tiles in it, because only one such heap can be bound at a time.

## Why

- **Two channels of BC5 and not BC7 with a color.** The faces have the palette already, a second color could only fight with it, and the encoder is a page of Python with no tool to install. A surface that needs colors of its own needs another format.
- **One side and not a blend of three.** The faces are flat, so there is no curve for a seam to show on, and it costs a third of the reads. On a slope a tile is stretched, at most 1.7 times.
- **A first rock had the terraces that printed layers would leave.** They looked like the grain of wood, and are gone.

## Checked, and not

*Checked* in the cloud: all 380 tests of `GameAppTests` with g++ 13, three of them new. The shaders compile with dxc for 6.7 without warnings, and were run on a software graphics driver on the plaza and at a relay site, and looked at with and without tiles.

*Not checked:* the game on a GPU, the time it takes, and flicker in motion. The tiles are read with a filter for slanting looks, eight reads at the most, which is where the time would go. *Not built:* a setting for smaller tiles, and tiles on soldiers.
