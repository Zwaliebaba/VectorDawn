# ADR-106: The river runs through its facets

Status: accepted, 2026-12-28. The second of three steps toward breathtaking water, after [ADR-105](ADR-105-the-falls-are-triangles-that-fall.md). It replaces the streaks of [ADR-086](ADR-086-the-river-flows.md), and the model of [ADR-053](ADR-053-the-river.md) in the game.

## Context

Stefan asked on 2026-12-28 whether a flow map would not make better water, saw one in a clip, and chose it. The river was a still model with streaks that slid over it on straight lines: they went through rocks, and nothing of the falls or the sky showed in the water.

## Decision

1. **The land build works out how the water runs.** The flow has a potential: one where the falls land, zero at the river's end, and no way into a bank or a rock. So it speeds up where the bed is narrow and parts around every boulder, and nobody draws it by hand. Move a rock and build again.
2. **The flow is in the corners of the river's facets,** half a meter apart, and not in a texture: a place, how deep it looks, the flow and the foam. They are part 12 of the pack ([ADR-072](ADR-072-the-world-pack.md)), 551 kB. A reader that does not know the part passes over it.
3. **`Neuron::RiverPipeline` draws them.** Corners rise with rings that go out from the great fall, and with a chop that grows with the current. At the bank the water is still.
4. **Foam is carried by the flow:** a pattern that is pulled along for 1.6 seconds and starts over, twice, half a turn apart, so that neither start is seen. There is much of it where the falls land, where the river runs downhill, along the banks and behind rocks.
5. **The sky, the cliff and the falls are seen in the water.** The cliff and the falls are upright planes there. The trees and whoever wades are not seen in it.
6. **`River.cmo` is made as before for the pictures and for `Layout.blend`,** and the game no longer has it.

## Why

- **Corners and not a texture.** The facets are the style. What lies between two corners is even anyway, a buffer needs no descriptor heap, and one list of corners says both where the water is and how it runs.
- **Planes and not a second picture of the world.** Drawing the world again, upside down, would cost most of a frame. The two things that matter at the pool are flat enough to be worked out for each pixel.
- **The build and not the game.** Solving the flow takes about a second and needs a solver for sparse matrices, and the answer never changes.

## Checked, and not

*Counted:* 20,500 facets with 10,881 corners.

*Checked* in the cloud: the tests of `GameCommonTests`, `GameLogicTests` and `GameAppTests` with g++, except those that need Windows, among them a new one that the water stands over its bed and runs downstream. The shaders compile with dxc for 6.7 without warnings, and were run on a software graphics driver with the deployed land and looked at from the banks.

*Not checked:* the game on a GPU, and what it costs there. The pixel stage looks at noise twelve times and once for each fall, which is where the time would go on a slow GPU, in the pool. Wading leaves no wake, and feet no longer darken the water they stand in ([ADR-103](ADR-103-what-surfaces-throw-back.md)). Lamps throw no light on it either; bolts and flashes do.
