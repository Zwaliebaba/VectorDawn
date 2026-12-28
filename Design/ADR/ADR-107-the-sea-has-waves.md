# ADR-107: The sea has waves, with foam and reflections

Status: accepted, 2026-12-28. The last of three steps toward breathtaking water, after [ADR-105](ADR-105-the-falls-are-triangles-that-fall.md) and [ADR-106](ADR-106-the-river-runs-through-its-facets.md). It replaces [ADR-090](ADR-090-the-sea-swells.md).

## Context

Stefan decided on 2026-12-23 that the sea has a slow swell "without breaking waves or reflections". On 2026-12-28 he asked whether Gerstner's waves would suit it, saw them in a clip, and chose the sea with foam and reflections, knowing that it reverses the earlier decision.

## Decision

1. **Six of Gerstner's waves,** 118 to 9 m from crest to crest and 1.55 to 0.13 m high, run toward the land. Corners go round and not only up and down, so crests are narrow and troughs wide. They come in sets, and pass at 0.85 of the speed that water has.
2. **The facets are rings of cells around the camera,** made in the vertex stage: 96 cells of 1.8 m across, and then seven rings of cells twice as large each time, out to 11 km. A ring's edge follows that of the ring around it, so there is no slit between them.
3. **The land build maps how deep the sea is** (part 13 of the pack, [ADR-072](ADR-072-the-world-pack.md)): 720 places a side, 4 m apart, a byte each. The longer a wave, the sooner it gets lower over a rising bed. **Where the map says less than 0.8 m there is no wave,** so whoever wades (up to 0.40 m, [ADR-082](ADR-082-the-walked-land-reaches-a-kilometer.md)) stands in still water. Beside a ledge that is waded the map says less than there is, for the same reason.
4. **Foam** breaks where the waves push the water together most, and runs up to the shore in lines.
5. **The sky and the sun are seen in it,** without the clouds. Near by the glint of the sun is broken up by ripples smaller than a facet. The land and the islands are not seen in it.
6. The facets of ADR-090 (part 11 of the pack), `Game::SeaSwell` and `Neuron::MovingMesh` are gone. Nothing else used them.

## Why

- **Made around the camera, and not by the build.** Waves of 9 m need cells of 2 m, and a coast of kilometers at that size would be millions of facets.
- **In the vertex stage, and not on the CPU.** 115,200 triangles made anew for each frame would be 17 times what ADR-090 wrote. Each corner works out its whole triangle, which is what a facet's own normal costs.
- **A map of the depth,** because the vertex stage cannot ask the ground.

## Checked, and not

*Counted:* 115,200 triangles are worked out for a frame. Those behind the camera, and the small ones under the land, are left out before their waves are made.

*Checked* in the cloud: the tests of `GameCommonTests`, `GameLogicTests` and `GameAppTests` with g++, except those that need Windows. On the deployed land the map says less than 0.8 m at each of the 584 places, 3 m apart, that are waded. The shaders compile with dxc for 6.7 without warnings, and were run on a software graphics driver with the deployed land and looked at from the shore.

*Not checked:* the game on a GPU, and what it costs there. The vertex stage is the first suspect, and fewer rings or larger cells are the way out.

## Left open

- **A ring moves by two of its cells as the player walks,** and its facets change where it does. From 86 m on that may be seen. If it is, the rings can be blended into each other.
- **The sea is drawn under the land** where cells are larger than 8 m, and the land hides it.
- **The waves start over once in 68 minutes,** with one jump, as the river's do.
