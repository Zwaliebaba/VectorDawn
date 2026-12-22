ADR-043 — A garrison holds its site: riflemen at cover, runners behind a building

Accepted on 2026-12-22, with the code that implements it. Stefan played the first order and said of its garrison: "they came from far, so I was able to shoot them early". The coordinator of the project picked the remedy, which Stefan has not seen yet: soldiers that hold their post and shoot from cover, runners that wait behind the buildings until the player is close, nobody made tougher, and no free kill on a guard that is asleep.

## Context

The garrison of [ADR-037](ADR-037-orders-and-the-terminal.md) stood on a ring around the pad and, once awake, fought as a wave does: every rifleman walked to its fighting distance of 25 meters from the player and every runner ran at the player from wherever it stood. A site has between eleven and thirteen pieces of cover on its pad, low walls and buildings, and the garrison used none of them. In his run 4 of its 75 shots landed and no runner struck.

## Decision

**A rifleman is posted at a piece of cover and fights from behind it.** `OrderDirector` takes the boxes that stand on the ground of the pad and rise a meter or more over it, in an order drawn for each order, and gives each group of two riflemen one of them: one man at each end, behind it as the land outside the site sees it and a step past its side.

**Holding cover is something a soldier's mind does**, `SoldierAi::HoldCover`, so that it is the same aim, reaction and trigger as every soldier's. With cover to hold, a soldier does not close in and does not fall back. It keeps the box between itself and its target; steps out past the side it is on only until it has a line to the target, and stands there; and spends the rest between its bursts, and the time after its shield breaks, back in the shadow of the box. Over a low wall it has a line from behind it and never steps out. As the player moves round the box, so does it.

**It gives the cover up when the cover is no use.** A soldier that has stood at the side of its cover for six seconds without a line to a target that is within 40 meters leaves it for good and fights as a soldier without a post: the player is somewhere among the buildings. A target further off than that is not gone after.

**The runners wait behind the largest building, on the side the hub does not see**, in rows of three, and come when the player is within 14 meters of one of them or one of them is hit. A runner covers 14 meters in under two seconds. The rule of ADR-037 that let the pack loose as soon as anyone at the site fought is gone: it sent them over open ground, and they were shot on the way.

**A shot that lands on one rifleman wakes them all.** A group still wakes by itself when the player is within 30 meters of it. So the first burst at a guard that is asleep is all that is free: after it every rifleman of the site is awake and at its cover, and the one that was hit is a step from the shadow of its own.

**Nothing is tougher.** No number of the soldier's or the runner's tuning changes, and the garrison is the same size.

**Cover a runner cannot leap onto is a wall to it.** This was found by the measurement below and is a change to [ADR-031](ADR-031-body-kinds-and-the-runner.md)'s rule that nothing stops a runner. A runner whose leap fell short was put on top of whatever it met, at any height, and the test for being over a box did not ask how high the box was. A site has a tower with a cap 20 meters up, and a pack that ran at a player near the tower ended on the cap, where it could not strike and the order could not be finished. Now cover whose top is more than 4.65 meters over a runner's feet, which is what its hardest leap rises, is kept out of as a soldier is and gone round. Buildings and walls are leapt as before. A runner that is on a roof right over its target no longer brakes there but runs on off the edge.

## What it forecloses

- A garrison that comes out to meet the player. A site is fought at the site.
- Runners as the first thing a player meets at a site. They are the answer to coming close.

## What it leaves open

- **Whether it is dangerous enough.** See the measurement: a player who shoots well from 50 meters and more is still hardly hit at difficulty 2, because the soldiers' aim there strays 0.1 radians. That is the difficulty, which Stefan said felt fine, and not this change.
- **A leash.** A soldier that has given its cover up follows the player as far as the player goes.
- **Friendly fire.** A rifleman behind another can hit it. It was so before.
- **Which cover is good cover.** The boxes are taken in a drawn order; nothing prefers a wall that faces the hub or a post with a wide view.
- **Finding the pack.** When the riflemen are down and the runners still wait, the guide says how many stand and marks the middle of the site, not where they are.
- **A runner stopped dead by a tower.** One that runs square at a face too high to leap presses against it until its heading changes. Its approach is seldom square, because a runner comes in to one side of its target.
- Guards for the hub, sites that call for help, Recover, pressing on.

## What was and was not checked

Checked in the cloud, with g++ 13 and the address and undefined-behavior sanitizers against a stand-in for the test framework:

- GameLogic 142 of 142. New: three tests of holding cover (a low wall, a building with the step out and back, giving it up), four of the garrison (posts beside cover and runners out of the hub's sight, a rifleman stays at its cover while the player stands off at 50 meters, a group wakes by nearness and the pack only from close, a hit wakes every rifleman and no runner), two of a runner at a tower, one of a runner on a roof. Two tests of ADR-037's wake rules were rewritten for the new ones.
- clang-tidy 22.1.8 in GNU mode on the changed files: clean.

Measured, with an experiment that is not in the repository: a scripted player on the sculpted land who walks in by the ways, stops and fires the autorifle at whoever shows within 110 meters, strays 0.06 radians, takes 20 ticks to change target, and goes to look when nobody shows. Sixteen orders at each strength, difficulty 2, four minutes at most each. Per order:

| Strength | | Seconds | Guards' shots, landed | Blows landed | Player's shots, landed | Cleared, of 16 |
|---|---|---|---|---|---|---|
| 2 | before | 54 | 59, 6 | 0 | 169, 51 | 14 |
| 2 | after | 117 | 138, 7 | 0 | 185, 51 | 11 |
| 3 | before | 79 | 63, 6 | 0 | 253, 79 | 12 |
| 3 | after | 122 | 204, 6 | 0 | 353, 87 | 12 |
| 4 | before | 57 | 114, 9 | 0 | 261, 106 | 15 |
| 4 | after | 151 | 448, 11 | 0 | 550, 118 | 11 |
| 5 | before | 98 | 97, 8 | 2 | 285, 123 | 11 |
| 5 | after | 161 | 510, 13 | 2 | 612, 131 | 10 |

What it says: a site now takes about twice as long and twice the shots, and its guards fire two to five times as often because they live to. They land hardly more, since this player fights from 50 to 70 meters, where a soldier of difficulty 2 misses. The orders that ran out of time after the change are that player standing at such a distance in front of guards it cannot finish; a person walks in. The runners' blows did not rise: this player shoots a pack that comes from 14 meters before it arrives, and more often finds it asleep from further off and shoots first.

Not checked:

- Nothing was played by a person or drawn. Whether a guard that steps out and back reads as a soldier using cover, and whether the pack behind the building is a fright or a nuisance, is for Stefan's next run.
- Nothing was built with MSVC before CI.
