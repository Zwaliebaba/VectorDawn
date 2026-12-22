ADR-045 — Two modules are bought at the terminal

Accepted on 2026-12-22, with the code that implements it. Money has been paid and kept since [ADR-042](ADR-042-pay-and-the-save.md) and bought nothing. [Design/04-first-outing.md](../04-first-outing.md), section 6, says what it buys: an overcharge and a jump jet, at the terminal, kept in the save. [Design/02-combat-and-arena.md](../02-combat-and-arena.md), sections 3 and 5, says what the two do. This record says how they are built and which numbers were picked where the design left them open.

## Context

An order pays 100 for each point of its strength, so 100 to 500. The design proposes 400 for the overcharge and 800 for the jump jet, "so that after about six orders both are bought". It gives the jet as "about five meters for 50 energy" and the overcharge as "restores part of the shield at once, on a long cooldown", with no numbers for the part or the cooldown. The dash is owned from the start.

The player's own body is predicted by the client with the same `StepMotion` the server runs ([ADR-016](ADR-016-client-prediction-and-view.md)). Anything that changes how the body moves has to be in that function and in the state a snapshot carries, or the prediction is corrected every time it is used.

## Decision

**The prices are the design's: 400 and 800.** The first module is two to four orders away and both are six or so, which is what was asked for. They are constants in `GameCommon/Module.h`, where the client reads them too.

**The jump jet is part of the movement rule.** `MotionState` gains `modules`, the set a body is fitted with, and `Button::JET`. On the press, with the jet owned and 50 energy in the pool, `StepMotion` takes the 50, sets the speed upward to 9.9 m/s and lets go of the ground. The level speed is kept, as in a jump. It fires from the ground or in the air, so a full pool of 120 pays for two in a row. It does not fire during a dash, which is level by rule. Measured in a test at the tick of 30 a second: the top is 5.17 m, the flight on level ground lasts two seconds and, at a sprint, covers about 15 m; a wall of 3 m that a jump (1.0 m) does not clear is cleared.

**The overcharge is part of the vitals.** `Vitals` gains `overchargeTicksLeft`. On the press of `Button::OVERCHARGE`, `Simulation::Step` calls `Overcharge` for a body that owns one: half of a full shield back at once (45 of 90 points, which is three quarters of a second of either rifle at 60 points a second), stopping at full, and then nothing for 20 seconds. It costs no energy. It does not touch the wait before the shield refills by itself. Pressed with a full shield, while it is not ready or by the dead, it does nothing and is not spent. Half and twenty seconds are starting values: the shield's own refill takes six seconds unhit and then four, so the overcharge is worth one refill's first half in the middle of an exchange, about once a fight.

**Buying is asked for and decided by the server.** A new reliable message, `BuyModule`, names the module. `OrderDirector::Buy` sells it when the player is alive, within reach of the terminal, does not own it and has the price; it takes the money, sets the bit on the board and fits the player's body. Whether an order is out does not matter: buying between taking an order and walking out is the natural moment. The client is told through the board, as with an order. A body keeps its modules through dying and being stood back at the hub.

**The wire.** The board carries the owned set, the snapshot carries the own body's set (for the prediction) and the overcharge's ticks left (for the HUD). The input's buttons are six. The protocol is version 9.

**The save.** A line for each module owned, by a name that does not change: `module overcharge`, `module jumpjet`. A build that does not know a module passes its line over, and the builds before this one pass all of them over, as ADR-042 arranged. `GameServer` writes the file in the step the money or the modules change, and fits the body from it when the player joins.

**The panel.** Below the three offers, two boxes side by side: the name, what it does with its key, and `BUY 400`, `NEED 350 MORE` or `OWNED`. A click on one that can be bought asks for it and leaves the panel open. The panel is 100 pixels higher (660 of 1080).

**The keys are F for the jet and R for the overcharge.** Q is the dash, Space the jump, E the terminal. They are picks, not the design's.

**The HUD says what is owned.** Under the money at the top left, a line for each module owned with its key: lime when a press would fire it, dim when not, and the overcharge with the seconds left. This is a stopgap in the style of the order guide: the HUD is being designed in its own step and takes these lines over.

## What it forecloses

- Selling a module back, or owning it twice.
- An overcharge the client predicts. The shield it sees is the server's, one snapshot late, as every hit is.

## What it leaves open

- **Whether the two are worth their price.** Nobody has played them. The fight of [ADR-043](ADR-043-a-garrison-holds-its-site.md) was measured with a scripted player that uses neither, and was not measured again.
- **Roofs.** A runner does not climb cover higher than 4.65 m (ADR-043) and a jet lifts 5.17 m, so a player with a jet can stand where no runner follows. Riflemen still shoot there. If that makes runners harmless at sites with high cover, the answer belongs to the runner and not to the jet.
- **No sound and no effect** for either: the sound table ([ADR-038](ADR-038-sound-files-and-their-table.md)) has no such use yet, and nothing is drawn under a body that jets.
- **Soldiers and runners own none.** The set is on every body, so they could.
- **An energy bar.** The jet's line is lime when there is energy for it, and that is all the HUD says about energy.
- **Pressing on**, the step after this one.

## What was and was not checked

Checked in the cloud, with g++ 13 and the address and undefined-behavior sanitizers against a stand-in for the test framework:

- GameCommon 62 of 62, GameLogic 149 of 149, GameApp 298 of 298. New: four tests of the jet in the movement rule, two of the overcharge in the vitals, two of the simulation (the overcharge fires on the press for its owner and for nobody else; modules survive being restored and placed), three of the director (sold for its price and fitted at once; not twice, on credit, away from the terminal or to the dead; while an order is out, and kept through dying), one of the server (asked for over the wire at the terminal, in the file in the same step, the jet lifts the body, and the next server starts with it fitted), one of the save, two of the wire, two of the panel and one of the guide.
- clang-tidy 22.1.8 in GNU mode on the changed files that are not Windows-only: clean.
- Two pictures from the real code through a rasterizer on the CPU: the panel with the modules, and the HUD with both owned.

Not checked:

- `WinMain.cpp` is compiled only by CI: the two keys, the click that buys and the two lines of the run report.
- Nothing was drawn by a GPU or played. How the jet feels, and whether the client's prediction of it holds over a real connection, is for the first run; over the loopback of the tests the server's body and the buttons agree.
