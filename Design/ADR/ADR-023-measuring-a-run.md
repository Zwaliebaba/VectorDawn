# ADR-023 — A run measures itself: the server's pace, the corrections, and how far the fight got

Accepted on 2026-12-22, with the code that implements it.

## Context

[The MVP](../03-mvp.md), section 8, passes when the server keeps thirty steps a second with the player and a full wave "with the step time recorded", and section 7 names the wave at which the fight stops being fair as one of the things the MVP measures. [ADR-016](ADR-016-client-prediction-and-view.md) counts corrections so that the need to smooth them is measured before it is built. [ADR-017](ADR-017-server-host-and-aim.md) had the client and the server share nothing but the network, and noted that the wave count would have to go on the wire.

## Decision

- **`Game::StepRecord` holds how long steps took** as a count for each tenth of a millisecond up to 50, with the mean, the longest, any quantile to a tenth of a millisecond, and the number of steps that outlasted a tick. Its size does not grow with the run.
- **`ServerHost` keeps two of them**: the work of each step, and how long after its due time each step started. The second is what a sleeping thread's imprecision looks like, which ADR-017 left open. Steps before a client is in the fight are not counted.
- **`ServerHost::PaceSoFar` hands out a copy under a lock.** This is the one thing of the server's that another thread may read, and it is an exception to ADR-017 made on purpose: it is a measurement of the thread and says nothing of the fight, so it gives the client no knowledge a remote one would lack. A server in an executable of its own writes the same record itself.
- **How the fight stands goes on the wire**: a snapshot carries the wave, the soldiers of it still standing, and the player's deaths. This is protocol version 4 and adds five bytes to a snapshot. `GameClient::FightStanding` is the newest of them. *Since protocol version 10 without the wave ([ADR-057](ADR-057-the-land-is-the-only-ground.md)).*
- **The executable writes `VectorDawn-last-run.txt` when it is closed**, in the system's directory for temporary files: the two records, the client's ticks, the snapshots that corrected the prediction, the wave reached and the deaths. One file, overwritten by each run.
- **A unit test steps the player and eight soldiers for a minute of the fight** and holds the mean step under 5 milliseconds and 99 in 100 under 15, in a debug build on the build machine. It guards against a step that has become ten times slower; the run's own record is the measurement.

## What it forecloses

- Nothing. The record is a few counters and the report a few lines.

## Amended on 2026-12-22: the report says what it was a report of

The first report that came back could not say which soldiers it was fought against, because an easier enemy was merging while the game was being played. The report now opens with the time the run ended and with the soldiers' and the waves' tuning as the build has them, and it counts the shots: what the player fired, landed and felled, and what the soldiers fired and landed on the player (`Game::FightTally`, from the events the server reported). The build's commit is not in it: that needs a build step that asks git, and the tuning says what matters of the build for this purpose.

## Amended 2026-12-22: the difficulty, and bolts apart from slugs

The report names the difficulty as it was left and the soldier of that difficulty, the bolt's speed, and how many of the player's shots were bolts and how many of those landed. A bolt has to be led and a slug does not: two runs with the same aim gave 18% with the pulse rifle and 39% with the autorifle, and one number for both hid which weapon had been in hand.

## Amended 2026-12-23: what the corrected snapshots were

Two reports of one morning, a debug and a release build, each counted one snapshot that corrected the prediction for every order brought home (5 with 4 orders, 3 with 3). The server stopped the player to make it whole (`Simulation::Restore`, made for a player that reappears), the client had predicted the step at the speed it had, and the player saw a jolt as the money arrived. Coming home now uses `Simulation::Mend`, which fills shield, plating and energy and leaves the rest of the body as it moves.

The debug report also had 52 steps longer than a tick where the release report had none (mean step 1.85 against 0.20 milliseconds). The ways to the player (ADR-034), worked out every tenth tick of a fight, are what a debug build is slow at; nothing was changed for it.

## What it leaves open

- A history of runs. Each run overwrites the last; comparing two is copying a file.
- Shown on screen. The HUD has no text, and the wave and the deaths can be drawn as pips from `FightStanding`.
- Whether shots land where they are aimed, the MVP's second test. The run does not measure it; a person with the latency switched on does.

## Amended on 2026-12-23: the frame as the player has it, and the machine

For the baseline that [the open world](../06-open-world.md) asks of the machine that sets its floor (section 6, phase 1), the report says three more things. They are what its budgets are written in, and the GPU's own time is only part of each.

- **The build and the graphics card**: Debug or Release, x64 or ARM64, and the adapter by the name its driver gives (`GraphicsDevice::AdapterName`). Two reports could not be told apart by machine before.
- **The frame**: how long it was from one drawn frame's start to the next, and how much of that the CPU was at work before it handed the frame over (`GraphicsDevice::EndFrame`). The rest is the wait for the screen. Both are a `StepRecord`, so anything past 50 milliseconds counts as one step in the last bucket and shows in the longest.
- **Video memory at the end of the run**: what the process holds and what the system grants it (`GraphicsDevice::VideoMemoryNow`, the local segment group of `IDXGIAdapter3::QueryVideoMemoryInfo`). On a machine whose graphics card shares the system's memory, that is the shared memory.

Not in it: how many draws and triangles a frame has. Each pipeline issues its own draws today, and the count belongs with the one draw list that the renderer's groundwork brings (phase 2).

## Amended on 2026-12-28: a measured minute

[The implementation plan](../07-multi-agent-implementation-plan.md) judges a picture by its median and its 99th percentile over 60 seconds of a named route. The report had neither: no median but the server's, and one record for the whole session, in which the way to the route and the loading weigh as much as the route.

- **F8 starts a measured minute, and starts it over.** Its frames are counted beside the session's, and it stops by itself after 60 seconds. Windows' own sound says that it has begun and that it is over. The report says whether it was whole, where the camera was at both ends, and the most video memory the process held, asked for once a second.
- **Every record of frames is given as mean, median, 99th percentile and longest**, the GPU's parts among them, and there is a line for all of the GPU's work on a frame, because quantiles of parts cannot be added.
- **Nothing that is drawn, simulated or heard changes.** What it adds to a frame is a second set of counters and, once a second in that minute, one question about video memory. *Not measured.*

The server's records still cover the whole session.
