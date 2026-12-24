# ADR-092: Sites, nests and woods on the wide land

Accepted on 2026-12-24. The land has been walked on out to a kilometer since [ADR-082](ADR-082-the-walked-land-reaches-a-kilometer.md), and nothing was there. Stefan chose that day to fill it, saw a map of the places before they went in, and answered "Yes, as on the map": eight new soldier sites, four misprint nests, and grown trees on the hills only, with the low ground and the ways between sites left open. The rest of this is what it took, and is *Proposed* where it says so.

## What is decided

- **Twelve places in four arms** beyond the heights: south, east, north-east and north. Each arm has a site, then a nest, then a site further out. They are markers in `Layout.blend`, `Pad.*` and `Nest.*`, numbered on from the eight that were there.
- **The build levels the ground for them** (`level_outer` in build_landscape.py): flat where the kit stands, sloped into the land around, in facets of 11 m as at the hub. These places are not on the grid of heights, so they cannot be sculpted by hand yet.
- **A nest is an abandoned fabricator that still prints** (`SiteKitKind::Nest`). Nobody holds it: no tower, no emblem. It is built from the models there are. Its garrison is misprints only: 3, 4, 6, 8 or 10 by the strength of the order, in packs of at most four around the fabricator. A pack wakes when the player is 30 m from it, or when it is hit, and the others sleep on. *Proposed.*
- **Sites are counted by the number of their marker,** pads and nests through one another, so that NEST 10 in the game is `Nest.010` in the layout. The kits still take turns over the pads alone.
- **The board always has one order near, one further and one far** (`OrderRing`), by the straight line from the hub: up to 360 m, up to 650 m, and beyond. Near orders have strength 1 to 3, those further out 2 to 4, and far ones 3 to 5. *Proposed.* Where a land has no site in a ring, its place on the board takes any other site at that site's strengths.
- **Grown trees stand on the walked hills** (`place_hill_woods`), in patches, on ground more than 8 m high that can be reached, 75 m clear of every site and 40 m clear of the straight ways between them. Misprinted trees stand around each nest, 31 to 64 m from its middle.
- **The shadows of what stands still follow the player.** The map covers 580 by 333 m in the sun's view, 580 by 611 m of level ground, around where the camera was when it was drawn. It is drawn again when the camera is more than 64 m from there (`HasLeftStillShadow`), and moves in whole texels, so that no edge jumps. This replaces the "drawn once" of [ADR-048](ADR-048-cast-shadows.md).
- **The light of lamps on the ground is kept in blocks** of 16 m, and only blocks that a lamp reaches have samples. This replaces the one grid of [ADR-049](ADR-049-halo-and-light-on-the-ground.md) and ADR-082.

## Why

- **Places before scenery.** Trees alone would have made the walk longer and given no reason for it.
- **Orders by distance,** because nine of twenty sites lie near the hub, and a board drawn from all of them would send the player out by luck. The hardest orders only far out give the walk a purpose. Pressing on goes to the nearest other site as before, so an arm can be walked outward.
- **Fewer misprints than the budget buys:** no one of them keeps its distance, so all that are awake arrive at once.
- **Left as they were,** the still shadow map would have covered 2,311 by 1,260 m, with texels of 28 to 31 cm instead of 7 to 8, and the lamps' light would have taken 16 million samples.

## Measured and checked

*Measured on 2026-12-24* in the cloud (Xeon, g++ 13 -O2), not on the x64 laptop:

- Every place is level within a millimeter, and the ground around it is nowhere steeper than 21 degrees. By the walking rule all are reached from the hub, at a run in 57 to 197 seconds.
- 3,200 trees more: 2,831 on the hills and 369 at the nests. With the far woods the plants are 1,528,272 triangles in every frame. The pack grew from 0.99 to 1.57 MB.
- The lamps' light has 379 lit blocks and takes 1.7 MB. Making it takes 0.38 s while the game loads.
- Working out where the shadow map looks takes 0.2 ms, each time it is drawn again.

*Checked* with g++ 13: 130 tests of `GameCommonTests`, 178 of `GameLogicTests` and 42 of `GameAppTests` and the shadow view, all that touch no Direct3D. Both pixel shaders compile with dxc. Among the tests: twenty sites, four of them nests, all walked to; no tree on or near a site; the board has its three rings after every order; a nest's packs wake one by one.

*Not measured:* what a frame costs on the x64 laptop, which has 8.3 ms for it. No plant is left out by distance or by where the camera looks. The frame that draws the shadows again draws every near tree once more. The run report has both: "plants, drawn in copies", the GPU time of the picture, and the longest time of the shadows with how often they were drawn.

*Not checked:* anything drawn, and any fight at a nest. Nobody has seen either.

## Left open

- **The walk is longer than the outing says.** [04-first-outing.md](../04-first-outing.md) has 30 to 80 seconds each way; nine of the twelve new places take longer, the farthest three and a quarter minutes. A death out there costs the walk as well as the pay.
- **Pay does not grow with the distance,** only with the strength. And when both modules are bought, money pulls nobody anywhere.
- **The word "nest"** is on the marker in the HUD. The outing says of misprints that they are not insects and have "no nest". It is the word on the map Stefan approved, and it is one word to change.
- **The front line is seen from the hub on the heights only.** The new sites are too far off or hidden by the hub's own buildings; the marker leads there.
- **Leaving trees out** that are far off or out of view, if the measurement asks for it.
