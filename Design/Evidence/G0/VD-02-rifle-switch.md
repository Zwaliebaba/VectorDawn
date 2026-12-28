# VD-02: The rifle switch, measured in the simulation

Gate G0, card VD-02 of the [implementation plan](../../07-multi-agent-implementation-plan.md). Measured on 2026-12-28 at `83ccd46`, with no change to tuning or to the game's code. These are notes and not a decision: nothing here sets a balance requirement.

## Result

A light frame stands still 25 meters away, feet to feet. The shooter holds the trigger, aims level and never misses. Tick 0 is the step that fires the first shot, so the number of steps taken is one more than the tick of the kill. A tick is a thirtieth of a second.

| Script | Bolts | Slugs | Shield breaks | Kill, *measured* | Review's estimate | Difference |
|---|---|---|---|---|---|---|
| Pulse rifle only | 22 | 0 | tick 39 | **tick 109, 3.63 s** | 109 | 0 |
| Autorifle only | 0 | 35 | tick 57 | **tick 102, 3.40 s** | 102 | 0 |
| Pulse rifle, then the earliest switch | 8 | 14 | tick 39 | **tick 79, 2.63 s** | 79 | 0 |

Every shot that was fired hit, and every hit was to the body. The estimates agree with the simulation when the trigger tick is tick 0. Counted as tick 1, each figure would be one higher.

**Both rifles used alone are inside the decided band of 3 to 5 seconds. The ideal switch is not: it kills in 2.63 seconds, 11 ticks before the band begins.**

## Where the ticks go

*Calculated* from the constants in `GameCommon/Weapon.h` and `GameCommon/Tuning.h`, and equal to what was measured.

- **Pulse rifle, 109.** A bolt takes 12.5 from the shield. Seven leave 2.5 of the 90 points. The eighth takes those with 2 of its 10 points, and the other 8 take 6 from the plating, which leaves 104. At 7.5 a bolt that is 14 more, so 22 in all. The last one leaves at 21 × 5 = tick 105 and lands 4 ticks later.
- **Autorifle, 102.** A slug takes 4.5 from the shield, so 20 break it with nothing left over. At 7.5 a slug, 110 points of plating take 15 more. The last of 35 leaves at 34 × 3 = tick 102 and hits in that tick.
- **The switch, 79.** The eighth bolt leaves at tick 35 and lands at tick 39, with 104 points of plating left. The first slug leaves at tick 40, and 14 slugs of 7.5 are needed. The last one leaves at 40 + 13 × 3 = tick 79.

**Why a bolt takes four ticks.** It covers 8 meters in a tick. The body's near side is 0.35 meters in front of its middle, so the bolt has 24.65 meters to go, and that is a little more than three ticks. Bolts move before anyone fires (`GameLogic/Simulation.cpp:283`), so a bolt does not move in the tick it is fired in. It lands in the fourth step after that one.

**Why every hit is to the body.** A level shot leaves at 1.4 meters. The body reaches up to 1.5 meters and the head begins there (`GameCommon/SoldierShape.h:14`).

**The distance matters to the pulse rifle alone.** The three scripts were also run at other distances with a program that is not kept. Between 8 and 40 meters the pulse rifle takes 106 to 110 ticks, and the other two stay at 102 and 79. Past 40 meters a slug loses damage.

## What the simulation permits

- **There is no switch delay for a player.** The weapon is a field of each tick's command. The server copies it from the client's input as it is (`GameLogic/GameServer.cpp:351`), and a shot reads it in the moment it is fired (`GameLogic/Simulation.cpp:401`). The keys set it at once (`VectorDawn/WinMain.cpp:187`), and the client predicts its shots the same way (`GameApp/GameClient.cpp:130`).
- **The wait between two shots carries over.** There is one counter for each soldier and not one for each weapon (`GameLogic/Simulation.h:47`). It is set by the weapon that has just fired (`GameLogic/Simulation.cpp:408`) and nothing resets it at a switch. After a bolt it is five ticks until any weapon fires. So the first slug can leave at tick 40 and no sooner, whether the command to switch arrives at tick 36 or at tick 40.
- **A bolt can be in flight at the switch.** Here the eighth bolt is still flying when the command changes at tick 36. It lands at tick 39, one tick before the first slug. A bolt keeps its own owner and damage, so the switch takes nothing from it.
- **AI soldiers do wait.** They hold their fire for 15 ticks after they change weapons (`GameLogic/SoldierAi.h:51`, `GameLogic/SoldierAi.cpp:261`). That half second is a rule of their behavior and not of the simulation, so a player who fights one is not held to the same rule.

## The best moment to switch

Every number of bolts from 0 to 21 before the switch was *measured*. These are the ones around the best.

| Bolts before the switch | 5 | 6 | 7 | **8** | 9 | 10 | 11 | 14 |
|---|---|---|---|---|---|---|---|---|
| Kill at tick | 85 | 81 | 80 | **79** | 81 | 83 | 85 | 91 |

**To switch before the shield breaks is not faster.** After seven bolts the shield has 2.5 points left. The first slug spends more than half of itself on them, and 16 slugs are needed in place of 14. It costs one tick.

**To switch before the break is seen is needed.** The shield breaks at tick 39 and the command has to be there by tick 40. No person reacts to the break in one tick, and the news of it has to reach the client first. The 79 ticks belong to a player who counts eight bolts or expects the break.

**To be late costs little.** The trigger stays held and the pulse rifle goes on firing, so each further bolt costs 2 ticks and not 5. A player who switches 15 ticks after the break kills at tick 85, and one who switches 26 ticks after it, nearly nine tenths of a second, at tick 89. Both are still faster than three seconds.

*Calculated*, by trying every order of bolts and slugs outside the simulation: none is faster than eight bolts and then slugs.

## Against the table in Design 02

[Section 4](../../02-combat-and-arena.md) gives 3.6, 3.5 and 3.2 seconds for the light frame. Those are calculated from 60 points of damage a second without a break, and the last one includes half a second for the switch.

| Script | Design 02, calculated | Same without rounding | Measured |
|---|---|---|---|
| Pulse rifle only | 3.6 s | 3.64 s | 3.63 s |
| Autorifle only | 3.5 s | 3.47 s | 3.40 s |
| Switch | 3.2 s | 3.17 s, or 2.67 s without the half second | 2.63 s |

The table is right about the damage. **What it assumes and the server does not have is the half second to switch.** That accounts for nearly the whole difference in the last row. The other few hundredths come from whole shots, the first of which costs no time.

With a half second in which nothing fires, the kill would come at tick 89, 2.97 seconds, if the switch begins with the eighth bolt. This is *calculated*: the first slug leaves at tick 50, and the rest takes 39 ticks. If it begins when the shield breaks, the kill comes at tick 94, 3.13 seconds. That was *measured* with the trigger let go for those ticks, by the program that is not kept.

## What follows from it

- The 2.63 seconds of the review are real in the simulation and not a mistake in the estimate.
- The design's table and the game disagree about a rule. Either the server gets a cost for switching, or the table drops it and the owner decides whether 2.63 seconds at perfect accuracy is acceptable. This card does neither. The half second is compared in VD-16, with the owner's approval.
- A half second alone brings the ideal switch to the edge of the band and not well into it.
- Nothing here says how a duel feels. The target does not move, dodge or shoot back, no shot misses, and no person was involved.

## How it was checked

`Tests/GameLogicTests/SimulationTests.cpp` holds the scripts. `SwitchingRiflesAtTheShieldIsTheFastestOfThreeKills` runs the three, and `EveryMomentToSwitchRiflesIsReported` runs every number of bolts. Both write what they measured to the test log and assert none of the ticks.

They fail if the script is not what it claims to be. Both soldiers start with the default shield and plating, no module and no case. No shield or plating comes back in any tick, no overcharge is used and nobody moves. Every hit is on the target's body. The number of hits is the one worked out from the constants. The switch is faster than either rifle alone, and which of those two is the slower follows from the constants as well: today it is the pulse rifle, and a bolt of 11.3 points in place of 10 already turns that around. The tests were also run in a scratch copy with that bolt, with a bolt at 90 m/s and with a shield of 133 points, and they passed without a change.

The scripts drive `Simulation::Step` itself, which is what `GameServer` calls once a tick (`GameLogic/GameServer.cpp:92`). The network, the input queue and the client are not in them.

The figures come from a g++ build on Linux with a stand-in for the test framework. **Pending:** the MSVC build, the suite under `vstest.console.exe`, and human duels.
