# ADR-080: What grows is placed by the landscape build and travels in the pack

Accepted on 2026-12-23. Stefan decided on that day where trees stand (style guide, section 9: three woods, and none on the open ground between sites) and that they come to the hub next. This says who places them and how the game is told. It builds on [ADR-072](ADR-072-the-world-pack.md) and [ADR-074](ADR-074-facets-are-the-ground.md); drawing them is [ADR-078](ADR-078-many-copies-of-one-mesh.md).

## What is decided

- **The landscape build places every plant** (`place_plants` in `Design/Art/Blender/build_landscape.py`), from the same lines the land is made from and with its own seeds, so a build gives the same wood every time. Nobody places a tree by hand yet.
- **Grown trees stand at the river,** within 36 m of its bank, thick at the water and thinning outward. **Misprinted trees stand around each abandoned fabricator,** from 12 to 40 m. Around each tree are 8 to 14 tufts of grass, within 6 m of its trunk and at three quarters of their size to all of it; until 2026-12-23 (20:46Z) there were two to four, and Stefan found that very little after walking the hub.
- **Where nothing stands:** on a path or within 4 m of its paving, within 14 m of the rim of a pad or the hub, in the river or on its banks, within 14 m of a fall, on the bank around the land, and for a tree on a facet steeper than 24 degrees (35 for a tuft) or on a ridge, where one would stand alone against the sky. Two trunks are never nearer than 4.5 m, so there is a way between any two.
- **A tree stands on the facet under it,** at that facet's height. A grown tree is turned freely and is 1 to 1.2 times its size; a misprint is as it came out.
- **The Canon's orchard is a part of its own** (`place_orchard`, `ORCHARD`): 36 trees on a grid of 8 m in the south-east corner of the hub's land, each at the same size and turn. Setting `ORCHARD` to `None` takes it out and moves no other plant. **Its place was decided on 2026-12-23 (20:39Z)** by Stefan, on a card: it stays there. Before that it read: the layout has no place marked for an orchard, the project's coordinator picked this corner so that all three woods can be seen, and Stefan decides from the pictures.
- **The pack carries them** as a part of its own, kind 7: for each plant its kind as four bytes, then its place, its turn and its size as five floats. `Game::PlantKind` numbers the kinds in the build's order. A plant of a kind the game does not know, at a place that is nowhere, or of no size refuses the whole pack (`PackFault::BadPlants`).

## What was measured

On 2026-12-23, on the hub's land as built: 156 trees (53 grown, 67 misprinted, 36 in the orchard) and 330 tufts, 11,664 bytes in the pack. The facets in the pack are the bytes they were. A test holds the deployed plants to the rules: each stands on the ground to 2 cm, no tree on a slope over 24 degrees or within 30 m of the middle of a site.

## What it leaves open

- **Nothing reads the plants yet** but the pack's reader. Drawing them, and trunks that stop shots and bodies, are the next steps.
- **The ground of the orchard is not level:** it varies by 3.7 m over the grid. An orchard the Canon planted would stand on ground it leveled; that changes the land and waits for the decision on its place.
- **Whether the woods are too thick or too thin** is a matter of pictures and of a run with them drawn.
- **Site towers hidden by trees.** The build's count of towers seen from the hub does not know trees.

*Since the grass was thickened on 2026-12-23:* 156 trees and 1,196 tufts, 32,448 bytes in the pack. The orchard has none, as before.

## Trunks are solid (2026-12-23)

- **The trunk of every tree is a box among the arena's cover** (`Game::TrunkOf`): 0.9 m square, from half a meter in the ground to 3 m, where the crown starts, and larger by the tree's size. It stops shots and bodies as any box does, and the way finding of soldiers walks around it. A crown and a tuft of grass stop nothing.
- **Its sides lie along the axes however the tree is turned.** A turned trunk's corners reach 0.19 m past such a box, which is less than the bark is rough.
- **The arena keeps the plants** (`Arena::Plants`) for what draws them, and the pack is part of the world's hash when it holds plants.

*Checked on 2026-12-23* with g++ 13: a shot at chest height stops at a trunk and one through the crown flies on; on the deployed land the way from one side of a trunk to the other is at most 9 m for every sixth tree, so no two trunks close a gap that the wood's edge would have to be walked around. Not checked: a fight among trees with soldiers in it.

## The game draws them (2026-12-23)

- **Each kind of plant is one model and one list of copies** ([ADR-078](ADR-078-many-copies-of-one-model.md)): `Game::MakePlantVertices` reads the kind's model from `Assets/Sites` as every standing model is read, and `Game::MakePlantCopies` takes the places of that kind from the arena. A kind that stands nowhere is not loaded, and a kind whose model is missing is not drawn while its trunks stay solid.
- **They are in the picture and in the still shadow map**, whose view now also holds the box around every copy. Nothing is left out by distance or by the view: on 512 m every plant is drawn in every frame.
- **The models are deployed with the game.** The names are out of `WAITING` in `vectordawn.py`, which is gone.
- **The run report says** how many copies of how many models are drawn, their triangles a frame and their bytes.

*Checked on 2026-12-23* with g++ 13: every one of the twelve kinds has a deployed model that stands on its foot (trees 5 to 15.5 m tall, grass at most 0.3 m), and the copies of all kinds together are the pack's plants, each on the ground. Not checked: the drawing itself, which was compiled by the CI only and seen by nobody, and what it costs of the 8.3 ms a frame.
