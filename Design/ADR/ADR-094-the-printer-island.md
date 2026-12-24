# ADR-094: The printer's island and the gate that leads there

Accepted on 2026-12-24. Stefan asked that day for "two islands which can only get accessed via a teleport", and that each has "a special task" which is found nowhere else. He saw a map with both and answered "Printer island first". The second one follows once he has played this one. What is his is said below. The rest is *Proposed*.

## What is decided

- **An island in the sea, inside the walked square.** `Printer.021` in `Layout.blend` stands at -790, 250. The build raises the island around it: 210 m across, its top 11 m over the sea, level at the printer, at the gate and at each feed (`raise_islands` in build_landscape.py). Water 258 m wide lies between it and the coast.
- **Nothing new keeps people off.** The sea is waded to the ankles and no deeper ([ADR-082](ADR-082-the-walked-land-reaches-a-kilometer.md)), and that rule holds in the air too, so no jump jet crosses. A test walks the land from the hub and fails when it gets to the island, and walks it from the island's gate and fails when it does not get to every feed.
- **A gate in the hub leads there.** It keeps the rule of the [foundation](../00-foundation.md), section 6: both gates are the Canon's, and no Case stands on the island. Walking into the middle of the gate is the jump; there is no key for it.
- **The task is to stop a printer** (`OrderKind::Shutdown`). It makes runners for as long as one of its three feed lines is whole, at most six at a time, so felling them never ends it. A line is cut by standing within 3.2 m of its pylon for four seconds, and stepping away begins the cut anew. Each cut makes the printer slower by 40% of its first pace: about every 5, 7 and 9 seconds, a fifth faster or slower with each point of strength. *Proposed.*
- **The order is taken by the jump and never offered on the board.** Its strength is 3 to 5, and it pays like any order of that strength. When the last line is cut nobody is printed any more, and it pays when the player walks back through the island's gate.
- **The way back is always open.** Walking back before the printer is stopped fails the order, as dying does. Nobody can be stranded.
- **One trip is earned by each order brought home from far out** (`OrderRing::Far`, beyond 650 m), up to nine. The first is a gift, also to a player whose save is older than the gate. The trip is spent on the way there, whatever comes of it. *Proposed,* and told to Stefan before it was built.
- **The gate is shut while another order is out,** so that nobody leaves a fight through it or carries pay past it.
- **A field stands in a gate that is open.** The island's always has one, the hub's only while the player has a trip and no order. Whoever comes near the hub's gate is told what it does or what opens it, and the trips are on a plate under the money.

## Why

- **A price in walking and not in money.** A free gate would be the shortest way to the best pay, and would empty the land that was filled the same day ([ADR-092](ADR-092-sites-nests-and-woods-on-the-wide-land.md)). Money would do the same as soon as both modules are bought.
- **Standing still is the task,** because a fight that is won by moving and shooting is what every other site asks. Here the player has to clear enough room for four seconds and use them.
- **Pylons as feeds.** They stand 10 m high and are seen from all over the island, and the model is there. A line drawn on the ground from each to the printer would say more, and is not made yet.

## What it changes

- The pack and the places have the island, and the kinds of a place are three more: `Printer`, `Gate` and `Feed`. A gate and a feed belong to the printer nearest to them.
- The board carries the trips, which feeds are cut and how far the cut has come, so the protocol is version 14.
- The save has a line `gatetrips`, written when it is not the one trip everybody starts with.
- Printed bodies are used again after they have lain for three seconds, so an island where somebody fights for ten minutes does not fill up.

## Checked, and not

*Checked* with g++ 13 in the cloud: the tests of `GameCommonTests` and `GameLogicTests`, and those of `GameAppTests` that touch the arena, the orders and the map. The island was looked at in a picture made from the built pack with Cycles, which is not the game's own drawing.

*Not checked:* the game. Nobody has gone through the gate, and every number of the task is a first guess. The run report says how many trips are left.

## Left open

- **No sound and no effect at the jump.** The picture cuts from one place to the other.
- **The view does not turn** at the jump: whoever comes out still looks the way they went in.
- **Whether two players may be there at once** is not answered. Each has their own order, as everywhere else, and so each has their own printer's runners.
- **The gate's island**, the second one, with generators that must all run. *Built the same day,* in [ADR-096](ADR-096-the-gate-island.md).
