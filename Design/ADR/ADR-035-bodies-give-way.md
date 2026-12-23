# ADR-035 — The server's own bodies give way to each other and to a player, and a player's body gives way to nobody

Accepted on 2026-12-22, with the code that implements it.

## Context

Until now a body met the ground and the cover and nothing else. [ADR-031](ADR-031-body-kinds-and-the-runner.md) left that open, and the first play test of mixed waves found it at once: the owner judged the waves with runners "clearly much nicer", and saw the runners "running over each other". A pack that heads for one player ends on one spot.

A player's soldier is moved on the client before the server has heard of it, by `StepMotion` over the ground and cover alone ([ADR-016](ADR-016-client-prediction-and-view.md)). Anything else that moved it on the server would be a correction on the client every time it happened.

## Decision

- **A body either gives way or does not, `Soldier::givesWay`, and it starts out as one that does not.** `OrderDirector` sets it for every rifleman and runner it spawns. (Until 2026-12-23 only the waves did, so the garrisons of [ADR-037](ADR-037-orders-and-the-terminal.md) stood in each other: [ADR-057](ADR-057-the-land-is-the-only-ground.md).) A player's body is never moved by another body, so prediction stays what it was and the wire carries nothing new.
- **`Simulation::Step` keeps bodies apart after they have moved and before the tick is remembered for rewinding.** A body takes the room of a circle around its feet, `BodyRadiusMeters` in `GameCommon/BodyKind.h`: 0.35 meters for a soldier and 0.6 for a runner. Two living bodies whose circles meet, and of which neither is wholly above the other, are moved apart along the line between them. Two that both give way share the move. Where one does not give way the other makes the whole of it, and those pairs are settled last, so nobody is left standing in a player.
- **A shove is at most 0.2 meters a tick, `MOST_SHOVE_METERS_PER_TICK`.** Bodies that meet at speed overlap for a few ticks and are pushed apart at 6 meters a second, and none jumps.
- **Cover stops a shove.** A soldier is kept clear of boxes as its own motion keeps it. A runner's motion would stand it on top of a box it was shoved into, so a shove that would put it over cover more than a step high is not made.
- **The minds are unchanged.** Runners still all head for the same player; the shove is what spreads them around it.

## What it forecloses

- A player cannot be body-blocked by the server's bodies, cornered by a pack or held in a doorway, and can walk through any of them: they are pushed out of its way at the pace above. Blocking a player needs the client to predict against the other bodies it is shown.
- Two players' soldiers pass through each other.

## What was measured

With g++ 13 on Linux, on level ground: five runners of difficulty level 4 sent at a player that stands still settle in a ring around it. Over the ten seconds after they arrive the nearest two are never under 1.197 meters apart, for bodies 1.2 meters wide, the furthest is 1.25 meters from the player, inside the 2.2 meters a blow starts from, and once settled none moves more than a hundredth of a millimeter a tick. `WaveDirectorTests::APackCrowdsThePlayerWithoutStandingInEachOther` holds it to that.

## What it leaves open

- Soldiers in a narrow way between buildings were not measured. Each walks the shortest way ([ADR-034](ADR-034-steep-ground-and-ways.md)) and is now shoved by the others on it; whether they queue or jam is for a play test on the landscape.
- Runners still cross a building by going onto its roof, as they go onto a cover block (ADR-031). A gap between buildings is therefore nothing to a pack.
- The shove has no part in the scripted measurements of ADR-031: a pack now lands its first blows one after another and not all at once.
