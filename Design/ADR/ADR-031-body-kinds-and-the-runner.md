# ADR-031 — A kind of body is a shape and a strength, and the runner is the first that is not a soldier

Accepted on 2026-12-22, with the code that implements it.

## Context

[The first outing](../04-first-outing.md), section 8, builds its first step on the MVP's ground: the runner, the first misprint, mixed into the waves, to find out whether a mixed wave is better to fight than riflemen alone. Section 3 gives its numbers and names what it changes: strength per kind, one more hit volume, a melee weapon through the same hit test as every shot, a movement rule of its own on the server, a smaller mind, and one more byte per body on the wire. Section 11 leaves "how a kind of enemy is described" to an ADR when it is built. This is that ADR.

Until now every body in `Game::Simulation` was a soldier of the light frame, and [ADR-014](ADR-014-ai-soldiers-and-waves.md) kept an AI soldier to exactly what a player can do.

## Decision

- **A body has a kind, `Game::BodyKind`, and the kind is described in one header, `GameCommon/BodyKind.h`.** A kind is what the server and the client must agree on: the volume a hit lands in (`BodyOf`, and `HeadOf` for a kind that has a head), where its shots or blows start (`ShotOriginOf`), and what it stands up with (`VitalsOf`). `Simulation::Spawn` takes the kind, and `Soldier` carries it. A new kind is a new enumerator and a new branch in those four functions, and nothing is looked up in a table yet: with two kinds a table would be the larger of the two.
- **The runner is one box, 1.2 meters square and 0.9 high, with 60 points of plating and no shield.** The box does not turn, so the rewind of [ADR-015](ADR-015-game-server-and-rewind.md), which remembers feet alone, serves it as it is.
- **How a kind moves is the server's alone.** `Game::StepRunnerMotion` in `GameLogic` moves a runner; `StepMotion` in `GameCommon` stays what the client predicts with, and knows nothing of runners. A client never predicts a runner, so it needs no copy of the rule.
- **A runner crosses cover by leaping.** It looks eight meters ahead along its way, and when cover stands there it leaves the ground at the distance from which the leap tops out over the near edge. It runs across the top and drops off the far side. It ignores slopes. In the air it cannot turn, and it is pulled down at twice the world's gravity, so that the leap is a snap. Cover it did not get above in time, because it started beside it, it is put on top of: a runner is never stopped and never inside a box. Sliding up a wall was the alternative, and is what the fallback looks like; the leap is there to be judged in play.
- **Its blow is a weapon, `WeaponKind::Strike`**: instant, 20 kinetic points, a reach of two meters from the middle of the runner, once a second. It goes through `Simulation::Fire` and `Trace` like every shot. The server takes it from no client: an input that names it is refused when decoded.
- **A blow goes through other runners.** A pack crowds one target and its members stand in one another, because bodies do not collide. Without this a pack strikes itself more than the player. Shots are unchanged: a soldier's slug still lands on whoever is in its way.
- **The wind-up belongs to the mind, and the client is told of it.** `Game::RunnerAi` starts a blow when its target is within 2.2 meters, keeps coming while it winds up, and strikes at where the target then is. `SoldierCommand::windUp` rises from 0 to 1 over the wind-up; the simulation does nothing with it, and the snapshot carries it so that the blow can be seen coming. Walking away does not escape, because the runner is faster than a sprint; a dash does, because the blow cannot lead its target.
- **A mind for each kind, with the difficulty's numbers.** `RunnerAi` answers with a `SoldierCommand` as `SoldierAi` does. It comes in from its own side of the straight way, so that a pack arrives spread out, and slows over the last meter and a half to stand at arm's length. `RunnerTuningFor(1..5)` is on the scale of [ADR-014](ADR-014-ai-soldiers-and-waves.md), and F5 and F6 step both. The fourth is the runner of the design.

| | 1 | 2, the start | 3 | 4, the design's | 5 |
|---|---|---|---|---|---|
| `runMetersPerSecond` | 7.7 | 8.0 | 8.5 | 8.5 | 8.5 |
| `windUpTicks` | 18 | 15 | 12 | 12 | 9 |
| `restTicks` after a blow | 45 | 36 | 24 | 18 | 21 |
| `strength`, of 60 points | 0.6 | 0.75 | 0.9 | 1 | 1 |

  The blow's damage does not change with the difficulty, as a rifle's does not. Every difficulty is faster than a sprint, or it is no runner.
- **Waves mix the two, and can be told not to.** `WaveTuning::mixesRunners`, on at the start. A wave's pack grows as its soldiers do, one wave out of step: with soldiers at 1, 1, 2, 2, 3 the packs are 1, 2, 2, 3, 3, to at most five, so that each wave is one body more than the last. A pack arrives together, 45 meters from the player, from one side, in every wave: unlike a soldier, a runner does not stand up where it fell. F7 switched between mixed waves and soldiers alone while that was the question; the owner found the mixed wave the better fight, and the key is gone. The field stays for the tests of the soldiers by themselves. *The waves and this field are gone since 2026-12-23 ([ADR-057](ADR-057-the-land-is-the-only-ground.md)).*
- **On the wire**, protocol version 5: the kind shares the byte that held a view's weapon and its dash, and the wind-up is one byte more, 23 bytes a body.
- **On screen a runner is its hit box**, pale, rearing up and turning white as its blow winds up. A fallen one is gone. The run report counts blows struck and landed apart from the soldiers' shots.

## What it departs from

- **Misprints attack everyone** is *Decided* in the first outing, and here a runner goes for the player alone. A soldier of the waves knows no enemy but the player and would be struck from behind without turning round. `RunnerAi::Think` is handed its target, so whoever places runners near a garrison chooses differently there; the soldiers need a second target before that is fair.
- **ADR-014's rule that an AI can do nothing a player cannot** holds for soldiers and not for runners: no player has the runner's body, its blow or its way over cover. What still holds is that a runner acts through a command and its blow through the common hit test.

## Measured

A scripted player on the MVP's chunk, standing still, six waves, 60 fights each. It shoots the nearest threat with the right weapon, takes two thirds of a second to change target, and notices a runner at 25 meters. Aim error 0.06 radians.

| Difficulty | Waves | Deaths | Blows landed | Soldiers' shots landed |
|---|---|---|---|---|
| 1 | soldiers alone | 0.0 | | 9 |
| 1 | mixed | 0.0 | 2.4 | 14 |
| 2 | soldiers alone | 0.5 | | 42 |
| 2 | mixed | 1.4 | 3.9 | 63 |
| 3 | soldiers alone | 8.9 | | 244 |
| 3 | mixed | 13.1 | 8.0 | 324 |

A script that changes target at once and aims to 0.04 radians lets no runner arrive at any difficulty. So most of what a pack costs is the time not spent on the soldiers, and how much of it arrives depends on how late the player turns to it. The same script, dashing aside when a blow is three tenths wound up, is hit by about a quarter of the blows. The script is not a person, and none of this has been played.

## What it leaves open

- Whether a mixed wave is the better fight was the question of the step. The owner played it on 2026-12-22 and it is.
- Whether the leap reads as a leap. The alternatives are a climb with a clip of its own, or cover that stops a runner as it stops a soldier.
- A blow has no sound of its own and a runner none at all, so one that comes from behind is not heard coming. It is the first thing to add if runners feel unfair.
- Bodies did not collide, so a pack could stand in one spot. [ADR-035](ADR-035-bodies-give-way.md) keeps them apart.
- The model: [ADR-036](ADR-036-the-runner-model.md) draws `runner.cmo` in place of the box, and keeps the box for when the file is not found.
