# ADR-096: The gate's island, and the way home that is won

Accepted on 2026-12-24. It is the second of the two islands of [ADR-094](ADR-094-the-printer-island.md). Stefan chose their order from a map that showed this one as "win your way home": the gate goes dead behind you, three generators have to run, and a soldier who reaches one shuts it off again. He played the first island and wrote "It worked well." How the task works in detail, and every number, is *Proposed*.

## What is decided

- **`Station.022` stands at -790, -560,** on an island made as the first one is, 322 m off the coast. A post of the Apocrypha stands in its middle, laid out as a Relay, and the gate to the south of it.
- **The hub's one gate leads to the islands in turn.** The prompt at the gate says which is next. A trip is spent on the next island whatever came of the last. The turn is kept in the save, and a save from before there were two islands goes to this one if it has ever spent or earned a trip.
- **The gate is dead while the order is out** (`OrderKind::Restart`). It has no field and leads nowhere. When all three generators run at the same moment it opens and stays open, the station stands up nobody more, and walking through pays.
- **A generator is started in three seconds and shut off in three,** by standing within 3.2 m of it. Whoever steps away begins anew. The player does the one and any soldier the other.
- **The station stands up soldiers without end,** one every 10 seconds, a fifth faster or slower with each point of strength, while fewer stand than the order is strong (3 to 5). Every other one goes for the generators: all of them for the same one, drawn from those that run, until it is off. The others hunt the player as soldiers elsewhere do.
- **A soldier can be sent on an errand** (`SoldierErrand`). It walks to a place by the ways on foot, shoots at the player from there and on the way, and neither falls back nor takes cover.
- **Nobody is stranded.** Dying fails the order and prints the player at the hub. If the fifteen minutes run out, the order has failed and the gate works again.
- **A generator shows from everywhere whether it runs:** a core turns between its claws, or there is none. The map has a square for each that runs. One that is being shut off is red there, has a red mark in the picture, and is said in a line under the order.

## Why

- **The threat is to the generators and not to the player.** In Stefan's run of that day the soldiers landed 11 of 539 shots at difficulty 2, so soldiers who only shoot would press nobody who holds three places.
- **All go for the same generator,** so that the player can answer it. Three attacks at once would be luck.
- **Every other one,** so that the player is not left alone either, and has to choose whom to turn to.
- **No key in the hub to choose an island.** It would need a menu for two places, and the one that pays the same for less would be the only one used.

## Checked, and not

*Checked* with g++ 13 in the cloud: the tests of `GameCommonTests` and `GameLogicTests`, and those of `GameAppTests` that touch the arena, the orders, the map and the models. Among them: the island is not walked to, its generators are reached from its gate, the gate is dead and opens, soldiers shut off a generator that nobody guards, and the gate leads to both in turn.

*Tried* on the deployed land with a stand-in for the player that walks from one generator to the next at a run. It took six orders, two each of strength 3, 4 and 5. When it does not fight, it never gets home within five minutes. When it fells the soldier near it every 3 seconds, it always gets home, in 55 seconds at strength 3 and in 138 at strength 5. When it needs 5 seconds for each, it gets home in 58 seconds at strength 3, not within five minutes at strength 4, and at strength 5 once in two, after 286. It is a crude stand-in: it never turns back to guard anything. No step of the orders took longer than 7.5 ms.

*Not checked:* the game. Nobody has fought on this island.

## Left open

- **It can go on without an end** for a player who starts generators and never guards them. The fifteen minutes and dying are the ways out.
- **No sound** when a generator starts, stops or is attacked. The warning is only seen.
- **Whoever wants the first island again** has to earn two trips.
