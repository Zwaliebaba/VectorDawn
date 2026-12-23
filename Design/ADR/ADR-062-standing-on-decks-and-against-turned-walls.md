# ADR-062 — People stand on decks and are stopped by turned walls

Accepted on 2026-12-23, with the code that implements it. It is the second part of the general collision of [the open world](../06-open-world.md), section 4 and phase 3, and builds on [ADR-058](ADR-058-solids-by-where-they-stand.md), which let turned boxes and triangles stop a ray and nothing more.

## Context

After ADR-058 a shot stopped at a turned box or a triangle, and a character walked through both. Decision 3 of the open world allows turned buildings, bridges and overhangs. A bridge has to be a floor to someone on it and a roof to someone under it, which the arena's one question, "what is the floor at this place for feet at this height", can already tell apart.

## Decision

- **`Game::Arena` can be given turned boxes and triangles** next to its boxes, by a second constructor. The first is unchanged, and an arena without them answers as before to the last bit; ADR-058's test still holds that.
- **A turned box is to a character what a box is.** Seen from the box it lies along the axes, and the same rule applies there: stood on when its top is no more than a step (`STEP_HEIGHT_METERS`) above the feet, pushed out of otherwise.
- **A triangle is a floor where it is level enough and near enough below.** It is stood on when it is straight under or over the feet, no more than a step above them, and no steeper than ground may be climbed (`STEEPEST_CLIMB_RISE_PER_METER`). A triangle higher above the feet than a step is a roof and is left alone.
- **A triangle never pushes a character sideways.** What keeps people out of something is a box, turned or not. A mesh that should stop walkers gets boxes for that.
- **The turned boxes push after the boxes,** in their order, from where the boxes left the character, and are found by the squares in the same way, with the same fall back to reading all of them.

## What was checked

On 2026-12-23, with g++ 13 on Linux; no Windows build was made here. Four new tests: a wall turned an eighth of a turn pushes along its own front and stops a shot where it stands; a turned step is stood on and a turned wall is not; a bridge with a ramp is walked up, is the floor on top and is not the floor underneath; and 5,000 places among 400 turned boxes at every yaw are pushed, and stood, exactly as if every box had been asked alone and in order. Nothing was timed.

## What it does not do

- **Nothing in the game has a turned box or a deck yet.** Site pieces still stand square, and no file carries either. That comes with the packs.
- **The way search does not know them.** `WayField` reads the boxes along the axes, so a soldier would walk into a turned wall and slide along it. It has to learn them before a turned building stands where soldiers walk. It learned turned boxes in [ADR-070](ADR-070-ways-around-turned-walls.md).
- **No headroom.** A character can walk under a deck lower than it is tall. The one who places a deck keeps it above 1.84 m or closes the gap with a box.
- **One pass.** A character pushed out of a turned box into a box is put right on the next tick, as it is between two boxes today.

## What it forecloses

- A mesh that stops walkers by its triangles alone.
- Floors steeper than the ground's steepest climb.
