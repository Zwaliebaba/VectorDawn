# ADR-105: The falls are triangles that fall, over new rock

Status: accepted, 2026-12-28. The first of three steps toward breathtaking water. It replaces decisions 1 to 5 of [ADR-100](ADR-100-the-falls-are-sheets-of-shards.md) and the spray of [ADR-084](ADR-084-the-water-of-the-falls-moves.md), and gives the walked land its first solids from the pack ([ADR-072](ADR-072-the-world-pack.md)).

## Context

Stefan on 2026-12-28, about the falls of ADR-100: "Yes, it looks better, but not breath taking". He was shown a clip with today's water, new water on today's rock, and new water on new rock, and chose all of it. The clip said something about why, too: new water on the old cliff hardly looks different from where a player arrives. The near fall was one curtain, 12 m wide and 18 m high, on pale rock, with trees before it.

## Decision

1. **The cliff at the near fall is taller and dark.** Its brink is about 28 m over the pool instead of 18, and dark columns stand along 75 m of it, with ledges and boulders. They are a model of their own, `FallRock.cmo`, made by `build_landscape.py` with the land.
2. **The near fall comes down in eight parts:** a great one in one leap, one beside it over one ledge, one over two, and a thread at each end. Each is a fall in the pack, as before, so nothing in the format changed.
3. **What is solid of the rock is in the pack as turned boxes,** which the format had and the walked land did not read. `LoadLandscapeArena` now does. A box is a little narrower than its column, so that nobody is stopped by air, and wide enough that no shot goes between two.
4. **The water is triangles whose corners fall.** A corner keeps the moment and the place it came over the lip, so a sheet stretches and tears as falling water does, and each facet is lit by the way it really faces. ADR-100 had drawn shards onto four curved sheets that stood still.
5. **Lumps leave the sheets, drops leap where they land, and foam drifts out on the pool.** How much depends on how much water came over the lip there and then, so a surge that comes over is a burst of spray when it lands.
6. **The mist is born where water lands, rises and thins, and holds a rainbow:** 42 degrees around the point opposite the sun, and a weak second one at 51. With this world's sun it is seen from the west bank and not from the east.
7. **The pool is wider,** 49 m at the fall, so that all parts end in it. It is ankle-deep like all water that is reached. No tree stands between it and those who come from the hub, within 100 m.

## Why

- **Not a particle system on the processor.** Every piece is worked out in the vertex stage from the draw's counters and the time. Nothing is uploaded, remembered or different between two machines, as in ADR-100.
- **One vertex shader for four kinds of piece,** chosen by a constant, because they share how much water comes over where, and `Shader/` holds no include files.
- **A corner works out its whole triangle,** three corners instead of one. That costs vertex work and saves a geometry stage, and gives a flat color without one.
- **Boxes and not the ground.** The ground is one height for each place. A column 28 m high in it would be a slope as wide as a facet.

## Checked, and not

*Counted* with the deployed land: 108,120 triangles for all nine falls, of which 37,422 for the far one, where ADR-100 had about 500 a fall and 420 shards at the near one. The rock is 3,672 triangles and 189 solids.

*Checked* in the cloud: the tests of `GameCommonTests`, `GameLogicTests` and `GameAppTests` with g++, except those that need Windows; the shaders compile with dxc for 6.7 without warnings. The game's own shaders and files were run on a software graphics driver and looked at from the hub, the banks and close by.

*Not checked:* the game on a GPU, and what it costs there. The water throws no shadow and gets none, as before. The river and the still pool look as they did; they are the next step.
