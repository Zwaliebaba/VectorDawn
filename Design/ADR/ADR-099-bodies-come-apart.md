# ADR-099: Bodies come apart

Status: accepted, 2026-12-28. The second of the seven steps toward a better looking fight (ADR-098 is the first). It changes how a fallen body ends (ADR-020, ADR-036).

## Context

A fallen body lay still and was gone from one frame to the next, four seconds after the server stopped showing it, or when the player stood up again.

## Decision

1. **A fallen body lies whole for 1.6 seconds, which is its fall, and is gone in pieces after 1.3 more.** That is done before the server stands the player up again, three seconds after a death.
2. **A soldier breaks into its own facets.** Each glows up in the color of its side, lets go, rises, turns and shrinks away. One in seven flies, grown so that it is seen as a facet; the others go out where they are. The rifle goes with its owner. A side's color is its light's (ADR-025).
3. **A misprint shears in layers.** The body slides apart sideways in slices of 9 cm, in jumps, glowing white, as a print whose head has lost its count.
4. **Every triangle goes its own way in the vertex shader** (`BreakVS.hlsl`). The draw has no vertex layout: it counts corners, and the shader reads the mesh's own buffers, so that a corner knows its whole triangle. The pixel shader is the one all bodies share, with one more input: the light a piece has of its own, which the halo picks up too.
5. **Its shadow goes when nearly half of it has.**
6. **A body that was dead when it was first shown is not drawn.** Before, it fell again in front of whoever came near.

## Why

- **No geometry shader.** `Shader/` holds vertex and pixel shaders and the checker says so. Reading the buffers costs nothing while nobody dies.
- **No second mesh with its triangles apart.** It would be three times the vertices in memory for something seen for a second.
- **No smoke or dust,** as the style guide has it. What is left of a body is what it was made of.

## Checked, and not

*Checked* with g++ 13 in the cloud: all 374 tests of `GameAppTests`, among them that a body loses less than 3% of itself in any frame and is gone before it is forgotten. The shaders compile with dxc for 6.7 without warnings. The shader's formulas were drawn on the CPU with the real models in their fallen poses, and looked at.

*Not checked:* the game. No GPU has drawn it, and its cost is not measured. A breaking soldier is 7052 triangles, each corner of which poses three vertices, so about 63,000 vertices are posed a frame where an unbroken one takes a fraction of that.
