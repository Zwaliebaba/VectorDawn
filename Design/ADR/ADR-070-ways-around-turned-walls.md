# ADR-070 — Ways around turned walls

Accepted on 2026-12-23, with the code that implements it. It closes what [ADR-062](ADR-062-standing-on-decks-and-against-turned-walls.md) left open for the way search, in phase 3 of [the open world](../06-open-world.md).

## Context

[ADR-062](ADR-062-standing-on-decks-and-against-turned-walls.md) let an arena hold boxes that stand turned, and said what it left out: `WayField` ([ADR-034](ADR-034-steep-ground-and-ways.md)) read only the boxes along the axes, so a soldier would walk into a turned wall and slide along it. No arena in the game holds a turned box yet. The way search has to know them before one does.

## Decision

- **A turned box is a wall by the same rule as a box**: when it is too high to step onto and too low to walk under, taken where its center stands. Its footprint is widened by the same margin.
- **A line is asked against a turned wall as the wall sees it.** Both ends are turned into the wall's own right and front (ADR-007), and the test for a box along the axes is used on them unchanged. The sine and cosine are kept with the wall, so asking costs four multiplications and the old test.
- **The steps of the grid it closes are looked for in the square around its farthest corner.** That is more corners than the wall touches when it is long and thin. It is done once, when the ways are made.
- **The boxes along the axes go the way they went.** They are kept in their own list and asked with the same arithmetic as before, so no way in the game as it is changes.

## What is not done

- **Triangles.** A deck that can be walked under or a ramp that can be walked up is no wall, and a triangle that stands as one is not known to the ways. Nothing in the game has one.
- **Ways over a deck.** The ways are over the ground's grid only: a bridge is not a way across.
- **What a soldier sees and shoots through.** That asks the arena, which already knows turned boxes (ADR-058).

## Checked

Three tests in `WayFieldTests.cpp`, run here with g++ 13 with the ten that were there: a wall forty meters long turned an eighth of a circle is walked around and the walker arrives; a turned box that is not turned gives every corner of the ground the same distance, to the bit, as the box it equals; a turned box low enough to step onto is no wall. No time was measured.
