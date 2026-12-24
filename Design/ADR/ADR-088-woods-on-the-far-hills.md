# ADR-088: Woods stand on the far hills, of the two simple trees

Accepted on 2026-12-23. Stefan decided that day that trees stand in three woods and on the far hills, and that hills nobody walks on get simpler trees (style guide, section 9). The two simple trees were made and waited (`TreeFarTall`, `TreeFarWide`). This places and draws them. It builds on [ADR-080](ADR-080-what-grows-is-placed-by-the-build.md), [ADR-078](ADR-078-many-copies-of-one-mesh.md) and [ADR-082](ADR-082-the-walked-land-reaches-a-kilometer.md).

## What is decided

- **Far woods stand only on land that is only looked at:** beyond the edge of the walked land, from 1,030 m to 2,300 m from the middle. On the walked land outside the hub nothing new grows.
- **The landscape build places them** (`place_far_woods`), as it places every plant, and writes them into the pack's plants as two more kinds, numbers 12 and 13. They stand in patches about 520 m apart, thick in the middle and thin at the edge, about 13 m from tree to tree, on facets no steeper than 33 degrees, between 5 m over the sea and a height of 150 m, not in the capital and not before a fall. Each is turned freely and 1 to 1.5 times its size.
- **The game draws them as it draws every plant,** in copies of one model each. The models are deployed to `Assets/Sites` and `WAITING` in vectordawn.py is empty.
- **A far tree stops nothing** (`Game::IsFarTree`): no trunk is made for it, because nobody comes there.
- **A far tree throws no shadow.** The still shadow map is as wide as the buildings and what grows near them; with the far woods in it, it would be 4.6 km wide and every shadow at the hub a blur.

## Why

- **Only beyond the walked land,** because a far tree has no trunk to stop a shot and a crown of five sides, and reads as a tree from a kilometer and not from ten meters. Woods of grown trees on the walked hills between the hub and the edge are a choice of their own: every trunk there is cover (style guide, section 9).
- **In the pack with the other plants,** because the game already reads, checks and draws those, and a far tree differs only in what it stops.

## Measured and checked

*Measured on 2026-12-23,* from the deployed pack: 4,941 far trees, 2,530 tall of 48 triangles and 2,411 wide of 38, which is 213,058 triangles more in every frame, in two draws. They stand between 1,030 and 2,300 m from the middle and between 5 and 174 m over the sea. The pack grew by 119 kB to 868 kB.

*Checked* with g++ 13: 127 tests of `GameCommonTests` and 42 of `GameAppTests` that touch no Direct3D. Among them: every far tree stands beyond the walked land, over the sea, at 1 to 1.5 times its size; each of the two has a model among the deployed ones and more than a thousand copies; near trees and grass stand on the walked land as before.

*Not measured:* what they cost on the x64 laptop, whose frame has to stay within 8.3 ms (120 a second at 1080p). Nothing is left out by distance or by where the camera looks, so every tree is drawn in every frame. The hub with its 486 plants took 0.42 ms of GPU time for the picture before this. The next run's report says it: the line "plants, drawn in copies" and the GPU time of the picture.

*Not checked:* anything drawn. Nobody has seen the woods.

## Left open

- **How many and where** is a first setting: `FAR_WOOD_SHARE`, `FAR_WOOD_PATCH` and `FAR_WOOD_STEP` in build_landscape.py. Too thin or too thick is a matter of a look.
- **Woods on the walked hills** outside the hub, of grown trees with trunks: decided on 2026-12-24 and placed by [ADR-092](ADR-092-sites-nests-and-woods-on-the-wide-land.md).
- **Leaving trees out** by distance or outside the view, if the measurement asks for it.
- **A far tree is lit by the sun everywhere,** also where a mountain would shade it.
