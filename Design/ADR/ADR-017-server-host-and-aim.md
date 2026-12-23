# ADR-017 — The server runs on its own thread, and shots go to the point under the crosshair

Accepted on 2026-12-21, with the code that implements it.

## Context

[ADR-002](ADR-002-project-layout.md) has the one executable host the server until the server has an executable of its own, and requires the client to reach it through the transport a remote one would use. [ADR-015](ADR-015-game-server-and-rewind.md) left open who steps `GameServer`. [Combat and the arena](../02-combat-and-arena.md), section 7, proposes a camera over the right shoulder and that a shot travels from the weapon to the point under the crosshair, and ADR-015 left shots leaving along the facing.

## Decision

### The host

- **`Game::ServerHost` in `GameLogic` is the server as a running thing.** It makes the development certificate ([ADR-011](ADR-011-development-certificate.md)), starts a `QuicListener`, and steps a `GameServer` thirty times a second on a thread it owns. It serves the first connection that arrives.
- **The client and the server share a `QuicApi` and nothing else.** No pointer, queue or flag crosses between them; the server's state belongs to its thread. What the client knows of the fight is what came over the connection.
- **The thread keeps time by deadline.** Each tick is due one thirtieth of a second after the one before, so a late wake-up does not make the fight slow. A thread held up for more than a quarter of a second does not replay the ticks it missed.
- **`GameLogicTests` imports the MsQuic package** and puts `NeuronServer` on its include path, so that a test can start the host and join the fight over localhost, as the game does.

### The aim

- **An input frame and a `SoldierCommand` carry an aim offset**: how far the shot leaves to the side of, and above, where the soldier faces. This is protocol version 3 and adds four bytes to a frame. Zero is a shot along the facing, which is what the AI soldiers fire.
- **The offset is at most an eighth of a turn each way**, on the wire and therefore on the server. A camera at the shoulder needs a few degrees.
- **The client computes it** in `Game::AimThroughCrosshair`: the first thing on the line from the camera through the middle of the screen, among the ground, the cover and the soldiers as drawn, and the direction to it from where the soldier's shots start. Nothing between the camera and the soldier counts. With nothing on the line the shot goes to a point 150 meters out.
- **The shape of a soldier lives in `GameCommon/SoldierShape.h`**, used by the server's hit test and the client's crosshair alike.
- **`Game::PlaceChaseCamera` puts the camera** 4 meters behind a pivot that is 2.5 meters up and 0.5 meters to the soldier's right (first 3.2, 1.65 and 0.45; raised on 2026-12-22 after the first run on a GPU, where the soldier stood in front of what was aimed at: the pivot is now above the head, so that the camera looks over it, as the owner's reference picture does). Cover beside the soldier pushes the pivot in toward the head. The three values are a `Game::ChaseRig` that the arrow keys, Page Up, Page Down and Home change while the game runs, and the run report says where they were left, and pulls it in when the ground or the cover is in the way.

## What it forecloses

- Reading the fight from the server's memory, for a HUD or for debugging. The wave count the MVP wants to show has to go on the wire first.
- A shot whose direction the server derives itself. The server trusts the offset within its limit; it does not know where the client's camera is.

## What it leaves open

- The precision of the tick. The thread sleeps until its deadline with the standard library, which on Windows wakes up to a timer interrupt late. The average rate holds; the spacing of snapshots jitters by that much, and the client's view clock absorbs it. A high-resolution waitable timer is the fix if it shows. **Closed on 2026-12-22.** The first run report measured it: steps started 8.7 milliseconds late on average, 16.6 at the 99th percentile and 23.7 at worst, which is latency added to every shot on top of the network's. The thread now sleeps on `Neuron::PreciseTimer` (`NeuronCore`), a waitable timer that Windows makes independent of the system's tick (`CREATE_WAITABLE_TIMER_HIGH_RESOLUTION`, Windows 10 1803 and later), and falls back to the standard library where there is none. It does not raise the system's timer rate for other programs, as `timeBeginPeriod` would. What it gives is read from the next run report.
- More than one client, and a client that leaves and comes back. *Since 2026-12-23 the host lets every connection in ([ADR-055](ADR-055-a-session-for-each-client.md)).*
- Shots from the muzzle. They leave from chest height; the muzzle arrives with the skinned soldier. That the line from the chest is blocked is shown since 2026-12-22: `CrosshairAim::shotBlocked` says so and the HUD draws the crosshair dim. The camera is a meter above the chest, so it sees over an edge the shot does not clear, and the player is told and not corrected.
- The shoulder swap.
