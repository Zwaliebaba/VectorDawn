# ADR-082: The walked land reaches a kilometer from the hub

Accepted on 2026-12-23. Stefan decided that day that the walked land grows to a square of 2 km around the hub, from the lines already drawn ([06-open-world.md](../06-open-world.md), section 6). This says how. It builds on [ADR-074](ADR-074-facets-are-the-ground.md), [ADR-076](ADR-076-the-ground-answers-from-facets.md) and [ADR-072](ADR-072-the-world-pack.md).

## What is decided

- **The land around the hub's heights was there already, as far land. Its facets within a kilometer of the middle are now walked on.** `make_land_around` in `Design/Art/Blender/build_landscape.py` makes the land around the heights as before, 20 m facets to 480 m and 44 m beyond, and says which facets lie within `WALKED`. Those go into the pack after the hub's own; the rest is `FarLand.cmo`. A row of corners on the line between them keeps any facet from lying across it. The picture does not change by this: both were drawn in the same rock.
- **The heights of the hub stay a grid of 512 m,** with the paths, pads, river and hand corrections in it. Only they can be sculpted. Beyond them the land is its lines and nothing else.
- **The bank moves to the new edge.** The style guide has the land end in a low steep bank (section 7). The one at 244 m is gone, and one of 5.4 m stands between 988 and 992 m, on rows of its own with corners of their own. Where the land ends in the sea there is none; it runs on into the water until the bed lies 12 m under it.
- **The grid the game derives reaches as far as the facets** (`Arena::SetFacets`), on the lines of the ground file. `Landscape.ground` stays the hub's 257 by 257 heights.
- **The sea has a height, and nobody wades deeper than the ankles.** The pack says how high the sea stands, as a part of its own, kind 8, one float. A step that would end where the bed is more than 0.4 m under it (`DEEPEST_WADE_METERS`: the 0.35 m of the brief and a little for a bed that is not level) is kept to the part of it along the shore, or not taken (`Arena::KeepOutOfTheDeep`). It holds for people and for soldiers, on the ground and in the air, and path finding leads no way through such water. Whoever is in deep water all the same goes where they like.
- **What was sized by the ground is sized by what it is for.** The light of lamps on the ground is a grid around what the lamps reach and no more. The minimap's relief has a texel for every meter, at least 512 and at most 4,096 a side. The still shadow map is as wide as the buildings and what grows, and as deep as the land that is seen in it (`MakeStillShadowView` with land).

## Why

- **Splitting what was built is the smallest change that could be made,** and the hills someone walks onto are the ones that were looked at from the hub.
- **A second, wider grid of heights to sculpt would be a file of 4 million heights in Blender** for land that has no places yet. When a site is put out there, its ground can become heights of its own.
- **An edge that is only stopped at is a wall nobody sees.** The bank is what the style guide decided, and it costs 646 facets.
- **Without a rule for the sea a walker goes down the beach and on under the water.** The brief has reachable water ankle-deep so that nobody has to swim; the sea bed falls to 15 m under the surface.
- **Left as they were, the light of lamps would have taken 4,001 by 4,001 samples, and the shadows of buildings texels of 31 cm instead of 7.**

## Measured and checked

*Measured on 2026-12-23* in the cloud (Xeon, g++ 13 -O2), not on the x64 laptop:

- The pack holds 19,890 facets: 12,224 in the hub, 3,526 out to 480 m and 4,140 beyond. Before, the hub had 16,808, of which the rest were rows of its bank. `FarLand.cmo` went from 2.5 MB to 1.5 MB.
- From the hub, walking by the game's rules over every square meter, 2.64 of the 4 km² are reached. The rest is sea and the strip behind the bank.
- Reading the land takes 61 to 65 ms where it took 14, making the way field 46 ms where it took 4, and leading it to a place 0.8 ms where it took 0.5.
- The still shadow map is 548 by 366 m wide and about 600 m deep, where the whole land would have made it 2,530 by 1,548 m.

*Checked* with g++ 13: 125 tests of `GameCommonTests`, 174 of `GameLogicTests` and 32 of `GameAppTests` that touch no Direct3D, and 7 of the shadow view. Among them: every site is walked to, the bank is passed nowhere, also not around its ends through the water; a walker stops at the ankles, slides along the shore and is not held in deep water; a way leads around a channel and not through it; the far land meets the edge of the walked land at every corner.

*Not checked:* anything drawn. `WinMain.cpp` and the shadow view are compiled by the CI only, and nobody has seen the land, the bank at its edge, the shadows or the minimap. What a frame costs with the wider land is not measured.

## Left open

- **Leading a way field fills the whole grid** each time, 4 million numbers. It is the 0.3 ms above, and it grows with the land.
- **The minimap's relief is lighter the higher the ground,** over the whole land: with mountains in it the hub's own rises show less.
- **A far fall comes down on walked land** and is still part of `FarLand.cmo`; its pool is not water anybody wades in.
- **The far hills** have woods by [ADR-088](ADR-088-woods-on-the-far-hills.md), beyond the walked land. The walked hills outside the hub have theirs by [ADR-092](ADR-092-sites-nests-and-woods-on-the-wide-land.md), which also puts sites there and replaces how the still shadow map and the lamps' light are sized.
- **The edge is straight** and crosses mountains and shore where it happens to. Where the land ends for good is a question of the island (decision 1 of section 2), not of this square.
