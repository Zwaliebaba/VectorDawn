ADR-041 — An order pays at the hub, and the money is kept in a file

Accepted on 2026-12-22, with the code that implements it. Stefan played the first order ([ADR-037](ADR-037-orders-and-the-terminal.md)) and wrote: "The terminal works, the assignment works. I only do not have an HUD to see if I actually got the money." The panel said PAYS and nothing paid. [Design/04-first-outing.md](../04-first-outing.md), section 6, says what pay is; this record says how the first of it is built. Buying the two modules is the step after and is not here.

## Context

An offer has carried a reward of 100 for each point of its strength since ADR-037, and nothing was done with it. The design decides that an order pays at the hub and not at the site, that dying loses the order and its pay, and that "the save is one file on the server: money and owned modules".

Stefan's run report of the same play showed one server step of 100 ms among 3627, with a mean of 0.6 ms.

## Decision

**The server pays, when the order is brought home.** `OrderDirector` adds the order's reward to the player's money in the tick the player walks back into the hub with the site cleared, which is the tick the order completes. Clearing the site pays nothing, and an order that fails pays nothing and takes nothing. The client asks for nothing and is believed about nothing: it is told.

**The money travels on the board.** `OrderBoard` gains `money` (32 bits) and `lastPay` (what the last order paid, zero when it failed). The board already goes out reliably whenever it changes, and being paid is such a change. The protocol is version 8.

**The money survives a restart.** This was left to this step, and the design answers it: a save file. `GameLogic/Save` reads and writes it, and `GameServer` is given its path, reads it when it starts and writes it in the step the money changes, so that a run that ends badly loses nothing. Without a path nothing is kept, which is what the tests and a server on the MVP's arena get. The other choice, money that lasts for one run of the program, would have emptied the purse on every F8 and F9, which start a new server, and the modules of the next step cost more than one order pays.

**The file is text, in the user's own folder.** `%LOCALAPPDATA%\VectorDawn\VectorDawn.save`: a first line that names the format, `VectorDawn save 1`, and then `money 300`. A line that is not known is passed over, so the modules can be added without a new format; a first line that is not known gives a player who has kept nothing. It is written beside the old file and then put in its place. It is not beside the executable, because a packaged application may not write there, and because the x64 and ARM64 builds would each have had their own purse. Deleting the file wipes the save, which the design allows. It is not protected against editing: the server and the player are the same machine and the same person until the server has an executable of its own.

**The player sees it three ways.** The money stands at the top left of the picture at all times on land with a hub, as `CREDITS 900`. When an order pays, the guide says `ORDER COMPLETE` and under it `PAID 300` for four seconds, and for that time the money is drawn in the terminal's lime and counts up from what it was to what it is over a second and a half. The terminal's panel shows the money at the right of its title. Money kept from an earlier run does not count up; it is simply there. "Credits" is a working word: the design calls it money and gives it no name.

**The run report says it.** A line with the money and what the last order paid.

**The ways are made before anyone plays.** `OrderDirector` made its `WayField` in the tick the first rifleman woke. Making it for the sculpted land takes 25 ms with g++ without optimization, against a tick of 33 ms, and MSVC's Debug build is slower than that; it is the one piece of work in the order code that is both large and done once in the middle of a fight. `GameServer` now makes it when it is constructed and hands it over. That this was the 100 ms step is likely and not shown: the report does not say which step it was.

## What it forecloses

- Pay at the site. The walk home is part of the order.
- A balance the client keeps or computes. It shows what it is told.

## What it leaves open

- **Spending.** The two modules, their prices and the panel that sells them are the next step. `Save` has the place for them.
- **Pressing on**, which pays both orders at the hub or neither.
- **A name for the money**, and a sound for being paid: the sound table ([ADR-038](ADR-038-sound-files-and-their-table.md)) has no such use yet.
- **More than one player.** The save is one purse. A server with accounts keeps one per player and this file's place changes with it.
- **A site worth attacking.** In Stefan's run the garrison "came from far, so I was able to shoot them early": 4 of 75 of its shots landed and no runner struck. That is the garrison of ADR-037 walking out over open ground, and it is the next change, not this one.

## What was and was not checked

Checked in the cloud, with g++ 13 and the address and undefined-behavior sanitizers against a stand-in for the test framework:

- GameCommon 54 of 54, GameLogic 134 of 134, GameApp 295 of 295. New: seven tests of the save and its text, four of the director (pays at the hub and not at the site, a failed order pays nothing, the money stops at its largest, ways that are given are used), two of the server (the money that was kept is on the first board, and nothing without a save), two of the guide (the money counts up when paid, and not when an order fails), and the board's money on the wire.
- clang-tidy 22.1.8 in GNU mode on the changed files that are not Windows-only: clean.
- The runners of Stefan's report: on the sculpted land, four orders with runners, a player who stands still near the site. The pack woke with the riflemen each time and was within 1.2 m of the player after 2 to 5 seconds, and the player fell. They do come; he shot them on the way.
- Two pictures from the real code through a rasterizer on the CPU: the panel with the money, and the moment of being paid.

Not checked:

- `GameServer` writing the file in the step an order pays has no test of its own: a test cannot fell a garrison through the server. `WriteSave` and the director's pay are each tested, and the lines between them are six.
- `WinMain.cpp` and `ServerHost.cpp` are compiled only by CI. The save's folder comes from the `LOCALAPPDATA` variable, which was not run on Windows, packaged or not.
- Nothing was drawn by a GPU or played.
