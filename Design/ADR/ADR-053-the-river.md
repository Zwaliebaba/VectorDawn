# ADR-053 — The river is drawn, and it is only looked at

Accepted on 2026-12-23, with the code that implements it. Stefan chose a river with two falls as the first step of a living landscape, and asked for the code that draws it in the same change. The art brief ([Design/Art/ArtBrief.md](../Art/ArtBrief.md), section 9) says what the model is.

## Context

The sculpted ground ([ADR-033](ADR-033-sculpted-ground.md)) has a riverbed, a cliff on its northern edge and a lagoon. The water is not in the ground file, which holds one height for each corner of the grid. It is a model of its own, `River.cmo`: 935 triangles for the river, the pool and the near fall. The far fall is part of `FarLand.cmo` and needed no code.

## Decision

- **`Game::MakeRiverVertices` (GameApp, `SiteMesh`) reads `Assets/Sites/River.cmo`** as the far land is read ([ADR-040](ADR-040-the-far-land.md)): mirrored, at the origin of the world, without a turn, in the colors of its materials. Both go through one function. It is one more draw in the flat pipeline, and only around the sculpted land. Without the file the bed is dry and nothing else changes.
- **The river is a mesh of its own** and not appended to the site's or the far land's. Water that moves will need its own shader, and then it is already apart.
- **It stops nothing.** It is no part of `Game::Arena`. The water is at most 0.35 m deep, so a soldier walks on the bed and through the water, no slower than on land. The cliff behind the fall is ground, and the ground stops shots and feet.
- **It throws no shadow** and receives them, as the far land does.

## What it leaves open

- **Moving water, and the sound of the fall.** The water is still and opaque.
- **Splashes and wet footsteps.** Nothing in the simulation knows that there is water.
- **Keeping the two files together.** The water is built to the ground's bed. A test fails when it stands above the ground or lies under it, which is all that guards it.

## What was and was not checked

- `SiteMeshTests.cpp`: the river is read, stays inside the 512 meters, lies in its bed at no more than 0.4 m, and is nothing without its file.
- Not checked: nobody has seen it in the running game, and its cost has not been timed.
