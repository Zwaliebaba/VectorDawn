# ADR-076 — The ground answers from its facets

Accepted on 2026-12-23, with the code that implements it. It is the second step of [ADR-074](ADR-074-facets-are-the-ground.md). `Arena` asks it since the section added below.

## Context

ADR-074 makes the facets the ground. Everything that asks the ground something asks a `Heightfield` today: how high it is under a point, how it rises there, and where a ray goes under it. `Arena`, the motion of bodies, path finding, the map and the order guide all do. For the facets to become what a body stands on, something has to answer the same three questions from triangles of any size.

[ADR-058](ADR-058-solids-by-where-they-stand.md)'s solids hold triangles too, and were the first thought. They answer for decks and cliffs: things that may lie above one another, and that a place may have none of. The ground is different in both: no facet lies above another, and every place has one.

## Decision

- **`Game::FacetGround`** (GameCommon) holds the facets of a pack and answers `HeightMeters`, `SlopeAt` and `RayMeters` with the meaning they have on `Heightfield`. What is changed over to it later changes the type it asks and nothing else.
- **The facets are kept in squares of 8 m**, each with the facets that touch it. A question reads one square.
- **Every place has an answer.** A place is held to the ground's extent, as on the grid. Within it, a place that rounding puts outside both facets of a shared edge takes the facet it is least outside of, and the height that facet has at its nearest point. Without that, a body on an edge would now and then have no floor.
- **A ray is marched in steps of 1 m and closed in on**, as the grid's is in steps of half a cell. It asks the height at each step, so it sees one surface without gaps. No two corners of the build's facets are nearer than 2 m ([ADR-074](ADR-074-facets-are-the-ground.md)), so no fold is thinner than a step.
- **`OnGrid` makes the derived grid** of ADR-074: the heights of the facets at the samples of a `Heightfield`.
- **A facet that stands on its edge is over no place** and is never found. The build makes none.

## What was not chosen

- **The ground as triangles among the solids.** A floor query there looks for the highest thing under the feet within reach, and returns nothing where there is nothing. Both are wrong for ground.
- **An exact ray against the triangles, square by square.** It is the better ray in the end, and it needs care where a ray runs along an edge two facets share. The march has the meaning the game already relies on, and its cost was measured before choosing: see below.

## What was and was not checked

Checked in the cloud with g++ 13 against a stand-in for the test framework: the nine tests of `FacetGroundTests`.

*Measured* there on `Landscape.pack` (16,596 facets; an Intel Xeon at 2.1 GHz, g++ -O2, one run): the squares are made in 1.2 ms; a height takes 0.11 µs, so the grid of 66,049 samples is derived in 7.5 ms; a ray of up to 300 m, cast nearly level from eye height at 2,000 places, takes 10.9 µs on average. The derived grid differs from today's `Landscape.ground` by what ADR-074 gives for the facets: 0.02 m at the median, 0.88 m at 99%, 8.3 m at worst.

Not checked: the same on Windows, and how the ray's cost compares with the grid's on the x64 laptop.

## The arena asks it (added on 2026-12-23)

`Arena` stands bodies on the facets and stops shots at them, when the land has any, and the game draws them. One change, because what is drawn has to be what is stood on.

- **`LoadLandscapeArena` reads `Landscape.pack` beside the ground file.** With facets in it, they are the ground. Without the file the land is its grid, as it was. A pack that is refused is no land: what would be stood on would not be what was built.
- **`Arena::Ground()` is then the derived grid**, made by `OnGrid` at the samples the ground file names. Path finding, the map and the light on the ground read it. The heights in the ground file itself are no longer used when there is a pack; the file still says where the samples are.
- **`Arena::GroundMeters` and `GroundSlopeAt` answer for the surface bodies stand on.** The floor, the rule that holds a body off steep ground, the runner's leap and the order guide ask them and no longer the grid. The ray asks the facets.
- **The pack is one of the files the world's hash is made of** ([ADR-063](ADR-063-a-client-says-which-world-it-holds.md)), after the ground and the places.
- **Sites stand at the height the facets have under them.**
- **The game draws the facets**: `Game::MakeFacetVertices` gives each its own normal and the rock's one gray, and `WinMain` draws that mesh, in the picture and in the shadow maps, where it drew the grid. The light that sites spill on the ground is worked out at the facets' heights. The far land was built to the grid's edge, which has a height every 2 m where the facets have a corner every 4 m; the two can differ by centimeters there, behind the bank, until the build makes the far land's edge from the facets.

Checked in the cloud with g++ 13: the tests of the ground's mesh and of the light on the ground in `GameAppTests`, the 120 tests of `GameCommonTests` and the 172 of `GameLogicTests` that need no network, on the deployed landscape with its pack. One of them is new and walks: from the hub over every square meter with the rule that holds a body off steep ground, every site is reached and no place behind the bank.

Not checked: soldiers that path finding leads. It reads the derived grid, and bodies stand on the facets; the two differ by up to 0.85 m at 99% of the samples and by more on ridges and the bank, where nobody walks. Nobody has played on it, and nothing was drawn by a GPU: `WinMain` is compiled by CI only.
