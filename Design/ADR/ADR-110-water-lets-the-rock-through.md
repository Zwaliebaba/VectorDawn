# ADR-110: Water lets the rock through

Status: accepted, 2026-12-29. It adds to [ADR-105](ADR-105-the-falls-are-triangles-that-fall.md), [ADR-106](ADR-106-the-river-runs-through-its-facets.md) and [ADR-107](ADR-107-the-sea-has-waves.md). The numbers 108 and 109 are taken by a pull request that is open.

## Context

Stefan on 2026-12-29: "The water and the waterfall should be see through to see the rock behind it a bit." He chose the look from a picture beside today's water, over one with more rock in it.

## Decision

1. **The falls come down in strands, and the rock shows between them.** Where the strands are is the same for all four sheets, and wanders slowly. A thick strand hides 88 percent of what lies behind one sheet, and the water between hides 5.
2. **River, pool and sea take color away by how deep they are,** red first. The bed is clear at the edge and goes out of sight with depth, in the sea between 3 and 8 m. Foam and what is mirrored cover it.
3. **All water is drawn after everything solid and the sky,** and blended over it: the sea, the river, the falls from the rock outward, then the mist. It still writes its depth.
4. **River and sea give two outputs:** their own light, and how much of each color behind them comes through. The blending takes the second as a factor (`D3D12_BLEND_SRC1_COLOR`), so it needs no copy of the picture.

## Why

- **Strands, and not sheets that are all a bit clear.** That was tried first. Four sheets behind each other added up to an even gray veil: the rock hardly showed, and the falls lost their white.
- **Blending, and not alpha to coverage.** The samples of [ADR-101](ADR-101-four-samples-to-a-pixel.md) give five steps of cover, which would show as a grain on large facets. The sheets are drawn in their order already.
- **The view is not bent in the water.** That needs a copy of the picture, with its samples resolved, in every frame, and in water of 0.35 m it would hardly show.

## Checked, and not

*Checked:* the shaders compile with dxc for 6.7 without warnings, and were run on a software graphics driver with the deployed land and looked at from the banks and the shore, also in motion.

*Not checked:* the game on a GPU, and what it costs there. The sheets of the falls no longer hide each other from the pixel stage, and the sky is now drawn under the sea too.

## Left open

- **Two falls behind each other** are drawn in the order of the pack. Where the nearer comes first, its gaps show the rock and not the fall behind.
- **The bed of the river is plain ground,** so little rock is seen in it.
