# ADR-015 — The game server plays one input a tick and looks back for instant shots

Accepted on 2026-12-21, with the code that implements it.

## Context

[The MVP](../03-mvp.md), section 4, asks for a server that is authoritative at thirty steps a second behind the transport seam, for client prediction, and for rewind for instant hits, and fixes that bolts are simulated on the server. [ADR-009](ADR-009-transport-seam-and-wire-protocol.md) defines the seam and the messages, and [ADR-014](ADR-014-ai-soldiers-and-waves.md) the waves. Nothing yet joined the simulation, the waves and a client.

## Decision

- **`Game::GameServer` in `GameLogic` owns the fight.** It holds the `Simulation` and the `WaveDirector`, and reaches its one client through a `Neuron::Transport` it is handed. It does not know whether that transport is QUIC, the loopback, or either behind the latency dial. One `Step` takes in what arrived, steps the waves and the simulation once, and sends a `Snapshot` as a datagram and the step's `Events` reliably. *Since 2026-12-23 it holds an `OrderDirector` for each session and no waves ([ADR-057](ADR-057-the-land-is-the-only-ground.md)).*
- **The fight starts when the client says hello** with the server's protocol version, and stops when the connection closes. The player's soldier is spawned at the middle of the ground. Any other version is ignored; nothing negotiates.
- **One input is played each tick, in the order the client played them.** Input ticks wait in a queue of at most three (`MAX_WAITING_INPUTS`). A tick already taken is refused, so a datagram that arrives twice or late changes nothing. A burst beyond the queue loses its oldest ticks: a client can neither fall more than 100 milliseconds behind nor save moves up and spend them in one step.
- **With no input waiting, the soldier keeps doing what it was last told**, and the snapshot's `lastClientTickApplied` does not advance. The client corrects itself from that snapshot. After a loss the queue therefore settles at one or two ticks waiting, which is the slack that lets the repeated frames of the next datagram cover the one that was lost.
- **The server's step of a player's body is the client's prediction.** Both call `StepMotion` with the quantized input, and a unit test holds the two equal bit for bit over a run with a jump and a dash. This is a property of one build on one machine, and not the deterministic core that AGENTS.md R16 leaves undecided: prediction with correction tolerates a difference, and the test is there to keep corrections rare.
- **Each input frame says what moment of the fight the client was looking at** when it was played: `viewTick` and `viewFraction`, the server tick and the part of the way to the next one, in steps of 1/256, at which the client was drawing the other soldiers. This is protocol version 2 and adds five bytes to a frame.
- **An instant shot is tested against where its targets were at that moment.** The simulation keeps the feet of every soldier for the last `MAX_REWIND_TICKS`, twelve ticks or 400 milliseconds, and interpolates between two of them as the client's drawing does. The server turns the view moment into an age and clamps it to that range, so a client that lies about it can at most shoot at a target where it truly was within the last 400 milliseconds. The shooter's own position, the ground and the cover are never rewound.
- **A bolt flies through the fight as its shooter saw it.** *Amended 2026-12-22; before that a bolt was never rewound.* Each bolt carries the age of its shooter's picture and, for the whole of its flight, meets every soldier where that soldier stood that long ago, within the same `MAX_REWIND_TICKS`. The first play tests showed why: with 100 milliseconds of round trip the player sees a soldier about five ticks in the past, so a bolt aimed with exactly the lead its visible flight asks for passed behind a soldier running across by nearly a meter more, a lead nothing on screen showed. The player landed 18% of its bolts and 39% of its slugs with the same aim. A bolt can still be dodged by whoever moves after it is fired; what is gone is the hidden part of the lead. An AI soldier sees the fight as it is, so its bolts are not rewound.
- **`Simulation::Place` moves a soldier to a point**, at rest, and wipes its past positions so that no rewound shot finds it on the way. It exists so that a wave can arrive at a distance, which ADR-014 names as its first thing to revisit; the waves do not use it yet.

## What it forecloses

- More than one client. The server holds one connection, one player and one input queue. A second player needs these per client, and the waves need to know whom to fight. *Since 2026-12-23 it holds a session for each client ([ADR-055](ADR-055-a-session-for-each-client.md)); what is said here about inputs and rewind holds for each session.*
- Hit boxes that depend on a pose. Only feet are remembered, which is enough for the two boxes that do not turn. The six boxes that match the model need the facing and the pose remembered too.
- Favoring the one who is shot. Rewind lets a shot, and since the amendment a bolt, land on a target that has, on its own screen, already reached cover, by up to 400 milliseconds. Against AI soldiers nobody is there to mind; it has to be weighed again when a human can be the target.

## What it leaves open

- Whether three waiting inputs and 400 milliseconds are the right bounds. Both are constants and neither has met a real network.
- Shots from the muzzle to the point under the crosshair. Shots still leave from chest height along the aim, and the camera that makes the difference visible does not exist yet.
- What the client is told about the waves, and when a fight ends.
- A server on a thread or in an executable of its own. `GameServer` is stepped by whoever owns it and holds no clock.
