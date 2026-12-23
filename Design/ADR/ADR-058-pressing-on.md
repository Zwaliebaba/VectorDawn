ADR-058 — Pressing on: one more order from the field, both paid at the hub or neither

Accepted on 2026-12-23, with the code that implements it. [Design/04-first-outing.md](../04-first-outing.md), section 6, decides it: "When an order's task is done, the player may accept one more from the field, at a higher strength. Both are paid at the hub, or neither. One extension, not a chain." It proposes that the second pays one and a half times its usual reward, and section 4 that it is "a prompt there, not a second terminal". This record says how it is built and what was picked where the design is silent.

## Context

An order ([ADR-037](ADR-037-orders-and-the-terminal.md)) goes from Out to Homeward when nobody stands at its site, and pays ([ADR-042](ADR-042-pay-and-the-save.md)) when the player walks back into the hub. Dying, or fifteen minutes, fails it. The walk home has had nothing in it: the pay was as good as had the moment the site was cleared.

## Decision

**The server offers the further order when the site is cleared.** In the tick the order turns Homeward, `OrderDirector` puts one more order on the board, as `hasFurther` and `further`. It is offered once in an outing: an order that was pressed on to offers none.

**Which order is picked, not rolled.** Its site is the nearest other site to the one just cleared, so that pressing on is a walk on and not a walk across the land. Its strength is one point above the order that is done, and stays at five from five. It pays 150 for each point of its strength, which is the design's one and a half times. So from an order of strength 2 (200) the further one is strength 3 and pays 450, with 200 at stake.

**The player takes it with the use key, from anywhere in the field.** A new reliable message, `PressOn`, carries the further order as the client saw it; the server gives it when the stage is Homeward, the offer stands and is that one, and the player is alive. Walking into the hub ends the outing and the offer with it, so there is no pressing on from the hub. E is the key: it opens the terminal at the terminal and presses on away from it, and the two places do not overlap. That it is the same key is a pick.

**Carried pay.** When the further order is given, the reward of the order that is done moves to `carried`, the further order becomes the active one, its garrison is stood at its site and its fifteen minutes start. From there everything is as for any order. When it ends, `End` pays the active reward and what is carried together, or nothing: dying or running out of time on the second loses the first. An outing of two orders counts as two brought home or two failed.

**What the player is shown.** While the offer stands and the player is not at the terminal, the prompt under the crosshair reads `E  PRESS ON: CLEAR DEPOT 5  +450`, and under it in lime `BOTH PAID AT THE HUB OR NEITHER  200 AT STAKE`. After pressing on, the order plate at the top says what is carried: `CLEAR DEPOT 5  +200 CARRIED`, also on the way home. The banner at the hub shows the sum.

**The run report counts it**, as the design's fourth test asks: how often pressing on was offered and how often taken. The two counts are on the board, so they are the client's to print. They are counts of this run of the server, not kept in the save.

**The wire.** The board gains the flag, the further order when there is one, what is carried and the two counts. The protocol is version 11.

## What it forecloses

- A chain. One extension, as decided.
- Turning the further order down for another. It is the one offered or none.

## What it leaves open

- **Whether it is a real choice.** The design wants it taken between a quarter and three quarters of the time. Nobody has played it; the counts in the run report are there to answer it. With the site as easy as Stefan found it on 2026-12-23, pressing on is likely to be taken every time, and the answer to that is the difficulty and not this rule.
- **How far the further site is** is not in the prompt, and it has no mark until it is taken. The minimap shows the sites.
- **The board's own offers** may hold an order for the same site as the further one. The desk is not told of a site that was pressed on to.
- **The strongest order** is pressed on from to another of strength five; only the pay is higher.
- **No sound** for the offer or for taking it.

## What was and was not checked

Checked in the cloud, with g++ 13 and the address and undefined-behavior sanitizers against a stand-in for the test framework:

- GameCommon 67 of 67, GameLogic 149 of 149, GameApp 320 of 320. New: four tests of the director (the offer: nearest other site, a point stronger, 150 a point; pressing on stands the next garrison, is given once, offers no third order and pays both at the hub; dying after pressing on loses both; going home without it pays the one and ends the offer), two of the wire and the further order on the board's round trip, two of the guide (the prompt in the field and not at the terminal; what is carried).
- clang-tidy 22.1.8 in GNU mode on the changed files that are not Windows-only: clean.
- Two pictures from the real guide code through a rasterizer on the CPU: the prompt, and the order plate after pressing on.

Not checked:

- Pressing on asked for over the wire through `GameServer`: a test cannot fell a garrison through the server. The six lines there are the same as for buying a module, which is tested that way.
- `WinMain.cpp` is compiled only by CI: the key in the field and the line of the run report.
- Nothing was drawn by a GPU or played.
