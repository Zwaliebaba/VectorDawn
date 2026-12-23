# ADR-014 — AI soldiers and waves sit outside the simulation and play it as the player does

Accepted on 2026-12-21, with the code that implements it. *Since 2026-12-23 there are no waves and `WaveDirector` is gone ([ADR-057](ADR-057-the-land-is-the-only-ground.md)). What is said here about the soldier's mind, its tuning and the five difficulties holds for the garrisons of [ADR-037](ADR-037-orders-and-the-terminal.md); what is said about waves is history.*

## Context

[The MVP](../03-mvp.md), section 7, asks for an AI soldier that uses the player's body, weapons and damage rules, moves to a position, shoots with a reaction delay and an aim error so that its bolts can be dodged, and falls back when its shield breaks. Section 3 asks for waves that do not end, and for a player that reappears in place. [Combat and the arena](../02-combat-and-arena.md) has decided that an AI soldier's shots go through the same server test as the player's.

`Game::Simulation` already treats every soldier alike: it takes a `SoldierCommand` for each one and knows nothing of who sent it.

## Decision

- **An AI soldier is a mind beside the simulation, and not a kind of soldier inside it.** `Game::SoldierAi` reads the arena, its own soldier and its target, and answers with a `SoldierCommand`, the same record the player's input becomes. It has no other way to act, so it cannot move, shoot or take damage by any rule the player does not share, and no change to the fight can favor one of them by accident.
- **`Game::WaveDirector` runs the fight through `Simulation::Spawn`, `Restore` and `Command` and nothing else.** It is stepped once before each `Simulation::Step`. It sends the waves, thinks for each standing soldier, and restores the player three seconds after it falls. It lives in `GameLogic`, on the server only.
- **A soldier aims from an old picture of its target.** It keeps the target's last positions, takes the one from `reactionTicks` ago, and aims at where the target would be now, and by the time a bolt lands, had it kept going. The speed is taken from the positions and not from the target's own velocity. A turn or a dash therefore makes it miss until its picture catches up. The aim error is an angle added on top, drawn again every few ticks.
- **It sees through one ray** from its shot origin to the middle of the target, against the ground and the cover. It does not fire without that line, and it holds its first shot until it has had the line for `reactionTicks`.
- **Moving to a position is a straight walk**, with a sidestep when it is stopped by cover. There is no path finding. Its position while fighting is a point on a ring around the target, picked again every two seconds.
- **Falling back is one run for each time the shield breaks**: a dash and a sprint straight away from the target, without firing, until it is 40 meters off or five seconds have passed. It then fights from the wider ring until its shield is back.
- **A wave is a number of soldiers, and the soldiers are kept.** Wave *n* holds `firstWaveSoldiers + (n - 1) * soldiersAddedPerWave`, at most `mostSoldiers`: 1, 2, 3 and so on up to 8 when this was written, and slower since (see the amendment below). A soldier that fought before is restored where it fell; a soldier new to the fight is spawned 45 meters from the player. The simulation never holds more than `mostSoldiers` AI soldiers, however long the fight lasts.
- **Chance comes from `Game::Random`, a PCG32 with a seed in the tuning.** Nothing draws from the standard library's engines or from a clock, so the same seed and the same player input give the same fight. This is not a decision that the simulation is deterministic in the sense of AGENTS.md R16; it uses `float` throughout, and that decision is still open.
- **Every number is a field of `SoldierAiTuning` or `WaveTuning`** with the starting value as its default, so that tuning in play is a change in one place.

## What it forecloses

- An AI soldier cannot be given anything the command does not carry. A behavior that needs more, such as a thrown item, first becomes something a player can do.
- Soldiers of a new wave do not arrive from the edge of the fight once the pool is full; they stand up where they fell, which can be next to the player. Moving them needs a way to place a soldier, which `Simulation` does not have. It is the first thing to revisit if a new wave feels unfair.

## Amended on 2026-12-22: an easier enemy

The owner's first play test: "the enemy is quite strong, I lose a lot." The defaults were the hardest soldier the design allows, in the hardest waves. On paper, with an aim error of 0.02 radians, nine of ten shots land on a standing target at 25 meters and a soldier never lets go of the trigger, so one soldier kills the player in about four seconds, which is what the player needs to kill it with perfect aim; three soldiers need a second and a half. And plating never mends, so the waves were one long fight that only a death reset.

What changed is how the soldier behaves and how the waves come. Weapon damage and the time to kill between equals are untouched, because the duel of three to five seconds is what the MVP is to prove.

| | Was | Is |
|---|---|---|
| `reactionTicks` | 9 (0.3 s) | 14 (0.47 s) |
| `aimErrorRadians` | 0.02 | 0.04: a little over half the shots land on a standing target at 25 meters |
| Trigger | held for as long as it sees the player | `burstTicks` 30 on, then `restTicks` 30 off, the rest drawn between half and one and a half times that so that soldiers do not fire as one |
| Soldiers in wave *n* | 1, 2, 3 … 8 | `wavesOfEachSize` 2: 1, 1, 2, 2, 3 … up to `mostSoldiers` 5 |
| `ticksBetweenWaves` | 3 s | 5 s |
| The player between waves | as the last wave left it | `mendsPlayerBetweenWaves`: made whole when a wave has fallen, if still standing |

By the same arithmetic one soldier now does about a quarter of the damage per second it did. None of this has been played. The old soldier is a tuning away (`reactionTicks` 9, `aimErrorRadians` 0.02, `restTicks` 0), and the tests of what a soldier can do at its best still run against it.

Mending between waves departs from "plating does not regenerate" in [combat and the arena](../02-combat-and-arena.md). It belongs to the MVP's endless waves, which have no hub to repair at, and not to the game.

## Amended 2026-12-22, after the second play test: five difficulties, and soldiers weaker than the player

The soldier above still landed 43% to 49% of its shots, more than the player did, and took about 37 slugs to fell. Three things changed.

**Difficulty is a setting of five steps**, `SoldierTuningFor(1)` to `(5)`. The game starts at 2, and F5 and F6 step it while playing, through `ServerHost::SetDifficulty`. It is a setting of whoever runs the server and does not travel through the protocol; the server's thread picks it up at its next step. The aim, the delay and the bursts change at once, the strength from the next wave. The run report says where it was left.

| | 1 | 2, the start | 3 | 4, the soldier above | 5, the first soldier |
|---|---|---|---|---|---|
| `reactionTicks` | 30 | 24 | 18 | 14 | 9 |
| `aimErrorRadians` | 0.14 | 0.1 | 0.065 | 0.04 | 0.02 |
| `burstTicks` / `restTicks` | 15 / 60 | 20 / 45 | 30 / 36 | 30 / 30 | 30 / 0 |
| `repositionTicks`, arc | 6 s, 0.15 | 4 s, 0.25 | 3 s, 0.4 | 2 s, 0.6 | 2 s, 0.6 |
| `arriveMeters` | 5 | 5 | 2 | 1 | 1 |
| Falls back when its shield breaks | no | no | for 3 s | for 5 s | for 5 s |
| `strength` | 0.5 | 0.6 | 0.8 | 1 | 1 |

An easier soldier also moves less: it changes place less often, by less, and is content further from its place. A soldier standing still is one a bolt can be put on, and that counted for as much as its aim.

**A soldier has `strength` of the light frame's shield and plating**, 0.6 at the start: 54 and 66 points. This departs from "NPC soldiers are built from the same frames as players" in [combat and the arena](../02-combat-and-arena.md), section 8. It is an exception for the MVP, made because the developer found the soldiers too long to fell and himself not ("yes, for enemies, not for me"). The duel band of three to five seconds was set at perfect accuracy; a person lands about four shots in ten, and at that rate a soldier of 0.6 falls to about 15 bolts and 17 slugs fired, a little over four seconds on the trigger.

**Bolts changed for both sides**: they fly at 240 m/s and not 120 (a tunable in `Weapon.h`), and the player's are tested against what the player saw ([ADR-015](ADR-015-game-server-and-rewind.md)). A soldier leads its target by the bolt's flight either way, so the faster bolt does not make it more accurate against a target that stands or runs straight; against one that turns it has less time to be wrong, which the wider aim outweighs.

Measured by playing the real simulation against a scripted player with an aim error of 0.04 radians that never leads, stands still, and picks the right weapon, 200 fights of one wave and 100 of six:

| Difficulty | Soldier's shots landed | Player's bolts landed | Six waves: deaths |
|---|---|---|---|
| 2 | 11% to 14% | 40% | 0.35 |
| 3 | 19% to 22% | 39% | 3.1 |
| 4, with the old bolts | 52% | 18% | not run |

The last row is the script against the build of the second play test, where the player's run reports said 49% and 18%. The script is not a person: it never takes cover and never stops shooting.

## Amended 2026-12-22, after the fourth play test: cover

A player behind a wall 1.3 meters high felled 45 soldiers without a death: "the enemy does not do anything anymore and I can just kill them one by one". A soldier looked for its target along one line, to the middle of the body. The wall cut that line while the head and shoulders showed over it, so the soldier took its target for hidden, never fired, walked straight at it and stood against the wall.

- **A soldier sees its target when it has a line to any of three parts of it**: the middle of the body, the shoulders, the head, at 1.0, 1.4 and 1.67 meters. It aims at the first of those it has a line to.
- **With no line, or a line only to what shows over cover, it goes around**: its heading is turned 0.9 radians from the line to the target, so it closes on a curve. Unseen it closes to six meters and then circles; with a line to the head it shoots on the way and circles at its fighting distance. `WaveDirector` gives every other soldier the other side.
- **Since [ADR-034](ADR-034-steep-ground-and-ways.md) a soldier with no line at all walks the way to its target** when the director knows one, and goes around on the curve only when it does not. With a line to what shows over cover it still circles as above.
- **Cover still protects.** At 25 meters the default soldier landed one shot in eight on a player in the open and one in twenty-five on one behind a low wall it could not get around. Against the scripted player of the last amendment, standing behind the arena's low wall for six waves, the old soldiers stalled in 82 fights of 100; these end 100 of 100, with 0.12 deaths a run against 0.2 in the open.

This is still not path finding. A soldier turns one way and keeps turning; cover that is closed on that side holds it until the sidestep frees it.

## What it leaves open

- Cover behavior, path finding and soldiers that work together, which the MVP defers.
- What the client is told about the wave. `WaveDirector` exposes the wave number, the soldiers standing and the player's deaths, and nothing is on the wire yet.
- The numbers. Measured in the unit tests with the defaults and no aim error, on level ground at 25 meters: a player that stands still dies 3.8 seconds after the soldier first sees it; in ten seconds 54 of 56 shots land on a player running steadily across the line of fire, and 20 of 69 on one that turns round every two thirds of a second.
