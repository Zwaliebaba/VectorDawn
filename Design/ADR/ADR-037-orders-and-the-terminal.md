ADR-037 — Orders are taken at the hub's terminal, and a garrison stands at their site

Accepted on 2026-12-22, with the code that implements it. Stefan chose this step, "the order terminal in the hub", over enemies guarding the sites, and had asked for it earlier in his own words: "I need at least an ATM kind of device where I can get an assignment". [Design/04-first-outing.md](../04-first-outing.md), section 4, says where an order is taken and how one is made. What it marks *Decided* is followed. What it marks *Proposed*, and every number below, is this change's own pick, told to Stefan and not confirmed by him in play: nobody has run it.

## Context

[ADR-033](ADR-033-sculpted-ground.md) put the land in the game with a hub and eight sites, and [ADR-034](ADR-034-steep-ground-and-ways.md) let soldiers find their way on it. The fight was still the MVP's: waves that arrive around the player wherever the player is, the hub included. The terminal stood in the hub as a model and did nothing.

An order needs something to do at its site, and the sites have no guards: that was the step Stefan did not choose. So this change builds the least garrison that makes an order playable and no more.

The HUD had no text ([ADR-022](ADR-022-hud-overlay.md)), and an offer cannot be shown as tally marks.

## Decision

### Where the fight is about orders

- **The ground decides.** `Game::Arena` now says where its sites are (`Sites`) and where its hub and terminal are (`Hub`); `MakeLandscapeArena` fills both from the markers. A server whose ground has a hub with a terminal and at least one site runs `Game::OrderDirector`, and no waves. Any other ground, the MVP's computed arena among them, keeps `WaveDirector` exactly as it was. F8 went between the two until it was taken out ([ADR-033](ADR-033-sculpted-ground.md)). *Since 2026-12-23 there is no other ground and there are no waves ([ADR-057](ADR-057-the-land-is-the-only-ground.md)).*
- **Without an order nobody comes.** The hub is safe, as the design says it is in the outing.

### An order

- **One kind: Clear.** Defeat everyone who stands at a site. Recover, Hold and Hunt are not built.
- **An offer is a kind, a site, a strength from 1 to 5 and a reward** (`Game::OrderOffer`), as the design has it. The reward is 100 for each point of strength and buys nothing yet: there is no money.
- **Three offers stand on the board**, never two for one site, and a new offer keeps away from the sites of the last two orders taken. Where it can, the board holds three different strengths. `Game::OrderDesk` makes them from a seed.
- **One order at a time.** Taking one puts a new offer in its place at once.
- **It has three stages** (`Game::OrderStage`): none, out, and homeward once the site is cleared. *Decided in the design:* it is complete when the player walks back into the hub, within 34 meters of its middle, and dying fails it. The player is made whole on coming home.
- **A dead player reappears at the hub** after three seconds, whole.
- **Fifteen minutes end an order that was walked away from**, as the design proposes.
- **There is no way to give an order back.** Dying or the limit ends it.

### The garrison

- **The strength buys it from the design's budgets** of 4, 6, 9, 12 and 16, a runner for 1 and a rifleman for 2. There is no marksman, so its share goes to a rifleman and a runner:

| Strength | Riflemen | Runners |
|---|---|---|
| 1 | 2 | 0 |
| 2 | 2 | 2 |
| 3 | 3 | 3 |
| 4 | 4 | 4 |
| 5 | 5 | 6 |

- **It stands in groups around the pad**, 14 meters from its middle: the riflemen in twos, the runners as one pack.
- **A group stands still until the player is within 30 meters of one of it, or one of it is hit.** Then it fights as a wave does, with the minds and the ways the waves use. The pack is let loose with the first group that wakes.
- **It is not a guard.** It does not return to its site, chase only so far, or use cover. Once awake it follows the player anywhere, the hub included. That is the garrison step, which was not chosen and is not started here.
- **When an order ends, whoever still stands is taken out of the fight at its post.** The bodies are kept and stood up again for the next garrison, as the waves reuse theirs. At most 11 bodies exist besides the player.

### The server decides

- **`TakeOrder`, client to server, reliable:** which offer, and what the client saw it as. The server gives it when no order is out, the player is alive and within 3 meters of the middle of the terminal (`TERMINAL_REACH_METERS`, about two meters from its face), and that offer still stands as it was seen. It does not answer a refusal.
- **`Board`, server to client, reliable:** the offers, the stage, the order that is out, how the last one ended and how many came home and failed. It is sent when it changes and once to a client that joins, and not in the snapshot, which is a datagram thirty times a second.
- **The snapshot's count of those standing is the garrison's**, and its wave is zero on this ground.
- **The protocol is version 6.**

### The terminal's panel

- **E opens it within reach of the terminal and closes it.** The mouse moves a pointer in place of the camera, a click on an offer asks for it and closes the panel, and the soldier stands and holds its fire meanwhile. The game does not pause. All of this is as the design proposes.
- **It shows each offer as a line:** what and where, how far the site is from the hub, the strength as five pips and what it pays.
- **While an order is out the offers are dim and cannot be taken.**
- `Game::OrderPanel` holds whether it is open and where the pointer is, and makes triangles. It sends nothing; `WinMain` asks `GameClient::TakeOrder`.

### Outside the terminal

- `Game::OrderGuide` adds to the HUD: a line at the top that says what is asked and how many still stand, a mark over the site with the distance in meters, which moves to the hub once the site is cleared, how the last order ended for four seconds, and at the terminal the key that opens it.
- **A place that is not in view is marked at the edge on the side to turn to**, hollow.
- **A site is called by its kit and its number**: RELAY 1, DEPOT 2.

### Text

- **Text is triangles, from a block font in the code** (`Game::AddText`): capitals, digits and five signs, each five cells by seven. It goes through the overlay pipeline as the rest of the HUD does.
- **Why not a font of the system drawn into a texture**, which the design proposes: that needs a texture in the overlay pipeline and a second shader, and none of it can be run in the cloud where this was written. The block font adds no GPU code at all. `AddText` is the one place to change when a real font comes.
- **The overlay holds four times as many vertices as it did**, 24,576, which is 295 KB for each frame slot. A letter is 57 vertices on average; the panel at its fullest, with the HUD and the guide, was 10,830.

## What it forecloses

- Waves. There are none left ([ADR-057](ADR-057-the-land-is-the-only-ground.md)).
- Small letters, accents and any script but this one, until a real font replaces the block font.

## What it leaves open

- **Guards.** Standing at a post, returning to it, a leash, cover, the tower's light turning green.
- **Recover, pressing on, money, the modules and the save.** The panel has no place for them yet.
- **Giving an order back.**
- **Sites from a seed.** Every pad has a site, and orders are for all eight.
- **Runners from the fabricators.** The pack stands at the site with the riflemen.
- **The checksum on join** that ADR-033 left open matters more now: a client with other ground would be sent to sites that are elsewhere.

## What was and was not checked

Checked in the cloud, with g++ 13 and the address and undefined-behavior sanitizers against a stand-in for the test framework:

- 51 new tests: the desk's rules over many seeds, the director from taking an order to bringing it home, dying and the limit, both messages on the wire and cut short, a server that walks its player to the terminal by input alone, the client's board, the font, the panel's layout and pointer, the guide's lines and marks.
- GameCommon 54 of 54, GameLogic 112 of 112 without the three that need MsQuic, GameApp 261 of 261.
- The panel and the guide were drawn by a rasterizer written for the purpose and looked at, at 1920 by 1080.

Not checked: anything on a GPU, the E key and the pointer with a real mouse, whether a count of the mouse feels right as a pixel, how the garrison plays, and whether 30 meters and groups of two meet a player one group at a time. `ServerHost.cpp` and `WinMain.cpp` are compiled by Windows CI only.
