# ADR-090: The sea swells: its facets are the pack's and the game moves their corners

Accepted on 2026-12-23, and replaced on 2026-12-28 by [ADR-107](ADR-107-the-sea-has-waves.md). Stefan decided that day that the sea is dark with a slow swell: its large facets rise and fall slowly, without breaking waves or reflections (style guide, section 7), and that it moves after the falls ([ADR-084](ADR-084-the-water-of-the-falls-moves.md)) and the river ([ADR-086](ADR-086-the-river-flows.md)) do. This says how. It changes [ADR-082](ADR-082-the-walked-land-reaches-a-kilometer.md) in nothing: how high the sea stands, and how deep anybody wades, stay as they are.

## What is decided

- **The sea is facets of its own, made by the landscape build** (`make_sea`) and held by the pack as a part of its own, kind 11: how many corners, each corner as x, z and how much of the swell reaches it, then triangles as three numbers of corners. Facets are about 45 m within 1.5 km of the middle, 110 m to 3 km and 420 m out to the sea's end at 6 km. The sea goes on 130 m under the land behind the coast, and lies level behind the end of the modelled land.
- **The flat sea is out of `FarLand.cmo`.**
- **The shore is calm.** No swell reaches a corner within 60 m of the coast, and all of it only 500 m out. So the line of the water does not wander, and where somebody wades the sea stands where the wading rule has it.
- **The swell is three long waves that run toward the land** (`Game::SwellMetersAt`): 300, 190 and 120 m from crest to crest, 2.2, 1.3 and 0.8 m high, passing in 21, 16.5 and 13 seconds. How high a corner stands follows from the time alone.
- **The game makes the sea's triangles anew for every frame** (`Game::SeaSwell`), each with the normal of its own facet, and writes them into a buffer the CPU can write (`Neuron::MovingMesh`), a place of its own for each frame in flight. The flat pipeline draws them. It is one tone, lit as everything is: no reflection, no foam.
- **The sea stops nobody and throws no shadow.** What keeps people out of deep water is the height of the sea and the ground, as before.

## Why

- **Corners moved on the CPU,** and not in the vertex stage: a facet's normal follows from its three corners, and the meshes with shared corners keep it in a record of the face that a vertex stage cannot change. 20,712 vertices are little to write.
- **Steeper and slower than water would be.** Lit without reflection, a facet shows that it tilts only by a few percent of brightness. A real swell of this height tilts a facet by a degree, which nobody would see; these tilt it by three or four. Water would pass these waves in 9 to 14 seconds; they take half again as long, because it is the slowness that reads as a swell.
- **Calm at the shore,** because a sea that rose 4 m on a beach would cover people the rules say are standing ankle-deep.

## Measured and checked

*Measured on 2026-12-23,* from the deployed pack, in the cloud (g++ -O2, a Xeon): 3,557 corners and 6,904 triangles; making a frame's sea takes 0.25 ms; the buffer is 580 kB for each frame in flight. The pack grew by 126 kB to 993 kB. Within 1.5 km of the middle half the facets tilt by more than 1.1 degrees at a moment, a tenth by more than 3.6, none by more than 7.5. The sea never stands more than 4.3 m over or under its height, and nowhere rises faster than 1.6 m/s.

*Checked* with g++ 13: 48 tests of `GameAppTests` that touch no Direct3D and 128 of `GameCommonTests`. Among them: the shore's corners never move and the open sea's follow the swell; every facet faces up with the normal of its own corners however it was wound; the same time gives the same sea, also after a day; on the deployed land the sea reaches 6 km each way, and no corner where somebody can stand in the water gets more than a tenth of a meter of swell.

*Not measured:* the 0.25 ms on the x64 laptop. *Not checked:* anything drawn. `MovingMesh`, its draw and `WinMain.cpp` are compiled by the CI only. Nobody has seen the sea move, so whether it reads as a swell, or as too much or nothing at all, is open until Stefan has looked. The waves are five numbers each in `SeaSwell.cpp`.

## Left open

- **Far out, the facets are larger than the waves are long,** so their corners rise and fall without a wave being seen in them. It is beyond 3 km and in the fog.
- **The sea is drawn under the land too,** where the land hides it.
- **The swell does not change with weather or the time of day.**
