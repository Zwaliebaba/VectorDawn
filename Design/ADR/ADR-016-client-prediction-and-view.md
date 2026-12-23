# ADR-016 — The client predicts its own soldier and draws the others in the past

Accepted on 2026-12-21, with the code that implements it.

## Context

[Combat and the arena](../02-combat-and-arena.md) proposes that a player's own movement is predicted on the client and corrected by the server, and that everyone else is shown slightly in the past and smoothed. [The MVP](../03-mvp.md) asks for it with 100 milliseconds of simulated latency switched on. [ADR-015](ADR-015-game-server-and-rewind.md) is the server's half: one input a tick, a snapshot a tick, and instant shots tested against the moment the client says it was looking at.

## Decision

- **`Game::GameClient` in `GameApp` is the client's side of the fight, and draws nothing.** It reaches the server through a `Neuron::Transport` it is handed, is stepped thirty times a second with the tick's input, and answers the renderer's questions between steps. It has no clock and no window, so its tests run it against the latency dial without either.
- **The player's own soldier moves in the tick the input is read**, by `StepMotion` on the quantized input, which is what the server will do with it a trip later.
- **Every snapshot starts the prediction again**: the client takes the server's body for its own, drops the inputs the snapshot says were played, and plays the rest again. When the server saw nothing differently the result is the state the client already had, bit for bit, and nothing is seen. When it did, the soldier is where the server has it within the same tick. The correction is not smoothed; `Corrections` counts them so that the need for smoothing is measured before it is built.
- **Health is not predicted.** It is the newest snapshot's. A soldier the snapshot says is dead does nothing it is told and only falls, as on the server ([ADR-060](ADR-060-the-killed-fall.md)).
- **The other soldiers are drawn two ticks behind the newest snapshot** (`VIEW_DELAY_TICKS`), between the snapshot before that moment and the one after, with position, yaw and pitch blended. Past the newest snapshot they stand still; the client never guesses ahead.
- **The moment drawn is a clock of the client's own**, which runs one tick a step and is pulled a tenth of its error a tick toward two behind the newest snapshot, and jumps when it is more than four ticks off. Late or lost datagrams therefore move the clock gently and not the soldiers abruptly.
- **Each input carries that clock** as `viewTick` and `viewFraction`, which is what ADR-015 rewinds to. It is the clock at the step; a frame drawn later in the same tick is up to 33 milliseconds further on, and that difference is accepted.
- **The client's test suite builds on the client alone.** A stand-in server of fifty lines in the suite plays inputs with the shared step. The real server and the real client meet in the executable, where no unit test reaches them; both are held to the same `StepMotion` by their own suites.

## What it forecloses

- Drawing others ahead of the server's word. A soldier that the network hides for longer than the kept snapshots stands still until it is heard of again.
- Predicting anything but movement: a shot's effect, health, and a kill wait for the server.

## What it leaves open

- Smoothing of corrections, and of the own soldier's shield and plating bars.
- Whether two ticks is the right delay. It adds 67 milliseconds to what the player sees of others, and with it to how far the server rewinds.
- An end-to-end test of the real client against the real server, which needs a project that may build on both.
