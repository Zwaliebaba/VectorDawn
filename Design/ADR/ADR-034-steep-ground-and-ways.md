# ADR-034 — Steep ground stops people, and soldiers find a way around it

Accepted on 2026-12-22, with the code that implements it. The design asked for both ([Design/04-first-outing.md](../04-first-outing.md), section 5): "Slopes have to stop people", with a limit of about 40 degrees in the shared movement rule, and path finding for soldiers. The numbers and the shape below are this change's own and are not confirmed by Stefan in play: nobody has run it.

## Context

[ADR-033](ADR-033-sculpted-ground.md) put a sculpted land in the game and left two things open: a character ran up any slope, so a ridge was scenery, and soldiers knew nothing of ridges. The second follows from the first. Once a ridge stops a soldier, a soldier that walks at its target stands at the foot of the ridge for good.

Three in ten of the land's triangles are steeper than 40 degrees.

## Decision

### The limit

- **A face of the ground that rises more than 0.839 for each meter (40 degrees) cannot be walked up.** `Game::STEEPEST_CLIMB_RISE_PER_METER` in `Tuning.h`. A face is one triangle of the heightfield, and `Game::Heightfield::SlopeAt` gives its slope.
- **`Game::StepMotion` takes the climb out of a step.** When a step ends on a steep face and goes up it, the part of the step that points up the face is removed, and the same part of the speed. What is left runs along the face. A character slides along the foot of a ridge and does not stop dead against it.
- **Going down or across a steep face is free.** Only the part of a step that climbs is taken out.
- **It cannot be got around by turning.** Because the whole uphill part goes, and not only what exceeds the limit, walking up a steep face at a slant gains no height. A rule that measured how fast a step rises would have let anyone climb any face in zigzags.
- **A jump gets one hop up a steep face, about a meter, and no further.** In the air nothing is taken out. On landing the speed up the face is, so the next jump goes straight up.
- **The dash is held by it as walking is.**
- **Standing on boxes is untouched.** The limit looks at the ground only, and only when the feet are within a step's height of it.
- **The client predicts it**, because it is in the rule both sides run. The runner has its own rule ([ADR-031](ADR-031-body-kinds-and-the-runner.md)) and is not held: a ridge is safe from soldiers and not from misprints, as the design wants.

### The ways

- **`Game::WayField` (GameLogic) holds the ways to one place**: for every corner of the ground's grid within 150 meters on foot, how far it is to walk. It is a shortest-path search outward from the place over the grid's lines and diagonals.
- **A soldier walks on gentle ground only.** A corner can be stood on when none of the triangles that meet in it is steep, and a step is open between two such corners. This is stricter than the limit, which lets anyone walk down a steep face. A soldier that went down one could not come back, and one that walked a line between a gentle and a steep face would be on the steep one half the time. An earlier version of this change let ways go down steep faces and along them; on the sculpted land soldiers ended on faces they could not leave.
- **A building is a wall.** A box that cannot be stepped onto or walked under closes every step that crosses its footprint, widened by a little less than a body. The test is of the step and not of its ends, because a wall of 1.2 meters stands between two lines of a 2 meter grid.
- **The soldier cuts corners.** It heads for the farthest of the next four corners on its way that it can walk to in a straight line over gentle ground.
- **A place nobody can walk to is led to from the nearest ground that can be walked**, up to four grid steps around it. A player on a steep face or on a roof is approached as near as walking goes.
- **`WaveDirector` keeps one for the player** and begins a search for the ways to where the player stands three times a second at the most. **A tick does 2,048 corners of that search and not all of it** (see "The search is spread over ticks" below), and until a search is done the ways lead where they led. `SoldierAi::Think` takes it as an optional argument. A soldier that cannot see its target follows it. Everything else is as [ADR-014](ADR-014-ai-soldiers-and-waves.md) has it: with a line to the target it holds its ring and shoots, and with no way known it goes around on the curve it used before.
- **A new soldier arrives where it can walk from.** The director tries up to sixteen places around the player. Before, it took the first, and on this land about a third of those have no way to the player.

### The search is spread over ticks

Added on 2026-12-22, after the change was merged. At first `WaveDirector` did a whole search in one tick, three times a second. That made every tenth step of the server many times as long as the others, and `AFullWaveIsSteppedWellWithinATick`, which holds the slowest 1% of steps of a debug build under 15 milliseconds, passed once and failed twice on the same code.

- **`WayField::BeginLeadTo` starts a search and `WayField::Search` goes on with it**, by at most a number of corners. What is found is kept apart, and the ways lead to the old place until the search is done. `LeadTo` is the two together, whole.
- **`WaveDirector` does `WAY_CORNERS_PER_TICK`, 2,048, each tick**, and begins the next search ten ticks after the last one or when that one is done, whichever is later. The first search of a fight is done whole, because a wave that starts on that tick puts its soldiers where the ways say they can walk from.
- **The cost is in how old the ways are, and in memory.** On open ground with a grid of two meters a search is 10,201 corners and takes five ticks, so the ways lead to where the player was up to 13 ticks ago and no longer up to 9: at a sprint 3.3 meters away where it was 2.3. A soldier that sees the player does not go by the ways. On ground where more corners are within reach a search takes more ticks, and the ways are older, and a step costs the same. The field holds its distances twice.
- **It is counted in corners and not in time**, so the same fight is the same on every machine.

Measured on the build machine (GitHub's Windows runner, `Debug|x64`), five runs of 1,800 steps each with the player and eight soldiers on the test's ground of 100 by 100 cells, by a test that was not kept:

| | Whole search in one tick | 2,048 corners a tick |
|---|---|---|
| One whole search, mean | 14.1 ms | 10.9 ms (a faster machine that run) |
| Step, mean | 1.36 to 1.38 ms | 1.04 to 1.06 ms |
| Half the steps within | 0.2 ms | 0.2 ms |
| 99% of the steps within | 15.0 to 15.2 ms | 2.8 to 3.1 ms |
| Longest step | 17.8 to 20.6 ms | 3.3 to 3.6 ms |

The two columns are two runs on two machines, and the second machine was about 1.3 times as fast, as the first row shows. Scaled to the slower one, 99% of the steps stay within about 4 milliseconds. The work is the same and only spread, so the mean does not change. Optimized, with g++ 13 in the cloud, a whole search of that ground takes 0.8 milliseconds, so this was never about the game as it ships: it is about the limit the test sets for a debug build, which is kept as it was.

## What it forecloses

- Climbing. No ladder, no mantling, no slope that is slow instead of closed.
- Soldiers that take a short cut down a cliff.

## What it leaves open

- **Sliding.** A character can stand on a steep face. Nothing pushes it down.
- **The ring.** A soldier that sees its target walks to its place on the ring in a straight line and is held by a ridge in the way. The step aside it already had gets it past small things.
- **Ways between sites.** The field leads to the player. Garrisons that patrol or go home need ways to other places, and the reach of 150 meters is for a fight and not for a march.
- **All soldiers take the same shortest way.** The two sides of [ADR-014](ADR-014-ai-soldiers-and-waves.md) still apply once they see the target, not before.
- **Things that move or fall.** The walls are read once, when the field is made.
- **The art tool's own rule.** `Design/Art/Landscape/tools/preview.py` checks that pads can be reached with a rule of its own, which is not this one.

## What was and was not checked

Checked in the cloud, with g++ 13 and the address and undefined-behavior sanitizers against a stand-in for the test framework:

- Six new tests of the limit in `MotionTests.cpp`: a gentle slope is walked up, a steep one stops walking, sprinting and dashing, hopping gains a meter and no more at four speeds, zigzags gain nothing, the foot is walked along, down and across are free.
- Ten tests in `WayFieldTests.cpp`: open ground, a wall, a ridge with an end, a ridge with none, the reach, a place on a steep face, a soldier in a lane closed at one end (which fails without the ways), and where new soldiers arrive.
- GameCommon 50 of 50 and GameLogic 90 of 90.
- An experiment that is not in the repository: one soldier from 60 meters at 24 bearings, 40 seconds, at five places on the sculpted land. With the ways every soldier that had a way saw the player, the slowest after 7.5 seconds. With the curve only, 5 of 17 at one site never did. On the MVP's arena all found the player both ways, and the slowest took 6.5 seconds with the ways against 10.
- The MVP's computed arena has no steep face at all (the steepest rises 0.27 for each meter), so the limit changes nothing there. The ways do: a soldier with no line to the player now walks around cover by the shortest way.
- Making the field for the sculpted land took 3 ms and leading it 1 ms, optimized. A debug build will be several times that.

Not checked:

- Nothing was run on Windows before CI, and nothing with a player in it. How a ridge feels to walk into, whether the hop is too much, and whether soldiers on this land look sensible are for the first play.
- The client's prediction against the limit under delay.
