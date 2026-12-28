# ADR-103: What surfaces throw back

Status: accepted, 2026-12-28. The sixth of the seven steps toward a better looking fight. It adds to the lighting of [ADR-046](ADR-046-rock-and-who-holds-a-site.md) and [ADR-048](ADR-048-cast-shadows.md).

## Context

Everything but the bodies was dull: a wall, a rock and a leaf took light in the same way. Bodies had a highlight from the sun and nothing from the sky, so a dark undersuit in the shade was a black hole in the picture. And feet seemed to float wherever the shadow of the sun fell elsewhere.

## Decision

1. **A face says what it is made of:** dull, rock, plate, paving, glass or water (`Neuron::Surface`). It is the top byte of the face's color, which until now was all or nothing: zero is still a light, and anything else counts down from 255. Meshes and their buffers stay as they are.
2. **The material's name in the model decides,** by a table in `SiteMesh.cpp`. A name that is not in it is dull.
3. **Each surface has a row in `FacePS.hlsl`:** how strongly and how narrowly it shows the sun, and how much of the sky it shows. The sun's highlight is on for everybody, as decided on 2026-12-23.
4. **The sky that is shown is worked out,** from the same two colors as the sky itself, and the ground below the horizon. No picture of the surroundings is kept. It has no clouds, no buildings and no bodies.
5. **Paving stays rough enough not to look wet,** and the sea shows nothing, as the style guide has both.
6. **A body shows the sky** in its visor and metal, by how much its material shines, and along every outline that is turned up a little. That outline is the color of the sky and never of a side.
7. **Who stands keeps the sky from the ground:** a soft dark spot at the feet (`Game::ShadesOf`), for the twelve bodies nearest to the eye. It goes with a body that jumps and fades as it rises. Who has fallen has none.

## Why

- **Not reflections of what is on the screen,** which show only what is on it, and cost a pass. Not a captured cube of the surroundings either: here it would hold a gradient that can be computed.
- **Not darkness from the depth of the picture** for every corner of the world. It needs the depth of all four samples ([ADR-101](ADR-101-four-samples-to-a-pixel.md)) and a pass of its own. Corners of buildings go without for now.

## Checked, and not

*Checked* in the cloud: all 377 tests of `GameAppTests` with g++ 13, two of them new. The shaders compile with dxc for 6.7 without warnings, and were run on a software graphics driver with a fight at a relay site, and looked at with and without.

*Not checked:* the game on a GPU, and the time it takes. The pixel shader of the ground and the walls asks more of every pixel than before, so this is the step to look at first if the picture has become slow.
