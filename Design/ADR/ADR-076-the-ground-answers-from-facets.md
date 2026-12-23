# ADR-076 — The ground answers from its facets

Accepted on 2026-12-23, with the code that implements it. It is the second step of [ADR-074](ADR-074-facets-are-the-ground.md). Nothing in the game asks it yet: `Arena` still stands on the grid.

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
