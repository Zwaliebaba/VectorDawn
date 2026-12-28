# VD-03 — The crowd baseline

Measured on 2026-12-28 for gate G0 of [the implementation plan](../../07-multi-agent-implementation-plan.md), on production code as of commit `83ccd46`. The harness is in `Tests/GameLogicTests` (`CrowdBench.h`, `CrowdBench.cpp`, `CrowdBaselineTests.cpp`) and in nothing that ships.

**These are Linux numbers and not Windows evidence.** They were built with g++ 13.3 at `-O2 -mavx2 -mfma` against a stand-in for the test framework. The Windows Release column is pending, and G0 is not signed off for the server until somebody fills it.

## What it says

- **With 200 players and 600 awake AI neither target is met.** The 99th percentile of the step is 95 ms with everybody at one site and 67 ms with everybody spread out. The target is 20 ms. Every one of the 1200 timed ticks was over 33.3 ms, so the server never catches up: after 40 seconds of the fight it is 58 and 28 seconds behind.
- **A client is sent 101 KB/s at one site** and 51 KB/s on average spread out, where the worst client is sent 71. The target is 35. In the clustered case events are three quarters of it.
- **Without AI the step is within its target**: 12.5 ms at the 99th percentile for 200 players at one site. The bytes are not: 65 KB/s there, and 36.6 KB/s for the worst client when they are spread.
- **The largest single cost is new since ADR-061**: the floor under a runner. `RunnerFloorMeters` walks through all 3827 boxes of the landscape for every place it is asked about. In a profile it takes about three tenths of the step.

## The figures

Each scenario ran three times, on one core. The step times are the median of the three runs, and in brackets is the range of the 99th percentile over them. The awake AI, the bodies and the bytes were the same in all three, as they have to be with fixed seeds.

| Scenario | Players | Awake AI, least to most | Bodies | Samples in a run | p50, ms | p99, ms | Longest, ms | Missed ticks | Debt at the end | KB/s to a client, mean | Worst client | Windows Release |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| spread-8 | 8 | 0 | 8 | 1800 | 0.04 | 0.09 | 0.10 | 0 | 0 | 5.8 | 6.3 | pending |
| spread-60 | 60 | 0 | 60 | 1800 | 0.47 | 0.61 (0.6 to 0.7) | 0.81 | 0 | 0 | 8.7 | 13.7 | pending |
| spread-200 | 200 | 0 | 200 | 1800 | 3.3 | 3.9 (3.7 to 4.9) | 4.6 | 0 | 0 | 21.2 | 36.6 | pending |
| clustered-8 | 8 | 0 | 8 | 1800 | 0.04 | 0.07 | 0.09 | 0 | 0 | 6.0 | 6.0 | pending |
| clustered-60 | 60 | 0 | 60 | 1800 | 0.93 | 1.1 (1.1 to 1.6) | 1.9 | 0 | 0 | 25.2 | 25.2 | pending |
| clustered-200 | 200 | 0 | 200 | 1800 | 11.9 | 12.5 (12.3 to 12.9) | 14.2 | 0 | 0 | 64.9 | 64.9 | pending |
| ai-spread-200 | 200 | 614 to 620 | 1020 | 1200 | 56.1 | 67.3 (67.2 to 68.2) | 72.4 | 1200 | 27.8 s | 51.3 | 70.8 | pending |
| ai-clustered-200 | 200 | 612 | 812 | 1200 | 82.0 | 94.9 (92.6 to 130.8) | 112.6 | 1200 | 58.2 s | 101.2 | 101.6 | pending |
| ai-clustered-60, beside the task | 60 | 120 to 124 | 184 | 1800 | 9.8 | 17.2 (14.3 to 18.1) | 20.4 | 0 | 0 | 47.7 | 47.7 | pending |
| bursts-clustered-200, beside the task | 200 | 612 | 812 | 1200 | 80.8 | 95.8 (89.8 to 125.3) | 133.4 | 1200 | 57.2 s | 66.9 | 67.3 | pending |

- A **missed tick** is a step longer than 33.3 ms. **Debt** is how late a server is that begins a step every tick and is never forgiven: each step adds its length less 33.3 ms, and it does not fall under zero. `ServerHost` forgives more than 250 ms, so the running game would be slow and not a minute late.
- **The 99th percentile is the nearest rank over the raw steps**, not `StepRecord`. The record counts everything over 50 ms together and answers with the longest of it. A test holds both to that: of 98 quick steps, one of 60 ms and one of 280 ms the nearest rank is 60 and the record says 280. With 1200 samples twelve lie above the 99th percentile, and with 1800 eighteen.
- KB are thousands of bytes handed to the transport. What QUIC, UDP and IP add is not in them.
- The step in which 200 clients say hello at once takes 0.7 s. It is before the timed ticks and in none of the figures. `VD-61` measures reconnecting.

What the bytes are, and how crowded each scenario is:

| Scenario | Snapshots, KB/s | Events, KB/s | Worst client in its worst second, KB | Events in a tick | Most bodies near one client | Players the server leads ways to | Sites held | Most AI at one site |
|---|---|---|---|---|---|---|---|---|
| spread-8 | 3.4 | 2.4 | 6.3 | 2.7 | 7 | 0 | 8 | 0 |
| spread-60 | 4.5 | 4.1 | 13.8 | 18.4 | 23 | 0 | 20 | 0 |
| spread-200 | 10.1 | 11.1 | 37.2 | 51.1 | 79 | 0 | 20 | 0 |
| clustered-8 | 3.6 | 2.4 | 6.3 | 2.4 | 7 | 0 | 1 | 0 |
| clustered-60 | 12.9 | 12.3 | 26.3 | 13.0 | 59 | 0 | 1 | 0 |
| clustered-200 | 27.0 | 37.9 | 67.0 | 40.5 | 199 | 0 | 1 | 0 |
| ai-spread-200 | 24.8 | 26.5 | 74.6 | 87.7 | 520 | 172 | 17 | 132 |
| ai-clustered-200 | 25.9 | 75.3 | 107.8 | 80.6 | 811 | 153 | 1 | 612 |
| ai-clustered-60 | 27.5 | 20.2 | 49.9 | 21.5 | 183 | 31 | 1 | 124 |
| bursts-clustered-200 | 25.9 | 41.0 | 76.2 | 43.9 | 811 | 153 | 1 | 612 |

The summary of each run, with every column the harness writes, is in [VD-03-crowd-baseline.csv](VD-03-crowd-baseline.csv). The raw step times are not in Git; a run writes them again.

## Where a step goes

**Timed in isolation.** After the timed ticks the server is stepped on for 300 ticks more, or 160 in the cases with 200 players and AI. After each of these steps but the first 60 the harness does parts of the step again, with the same public components, on the state the step left. Mean milliseconds for one tick, the median of three runs:

| Scenario | Step in the same ticks | Leading the ways | Who is told of whom | Snapshots, filled and encoded | Events, chosen and encoded | `Simulation::Step` | Rest, by subtraction |
|---|---|---|---|---|---|---|---|
| spread-200 | 3.5 | 0 | 0.4 | 1.6 | 0.2 | 1.0 | 0.3 |
| clustered-200 | 12.1 | 0 | 1.7 | 8.8 | 0.4 | 0.6 | 0.6 |
| ai-clustered-60 | 10.5 | 3.1 | 0.5 | 2.4 | 0.1 | 3.7 | 0.8 |
| ai-spread-200 | 59.0 | 18.1 | 2.4 | 9.9 | 0.4 | 19.2 | 9.0 |
| ai-clustered-200 | 82.4 | 15.8 | 7.5 | 13.2 | 0.8 | 31.3 | 13.7 |
| bursts-clustered-200 | 80.8 | 15.5 | 7.5 | 13.1 | 0.5 | 30.6 | 13.7 |

How each part is done, and how far it can be trusted:

- **The ways** are `WayField::LeadTo` for every party with an awake rifleman, once in ten ticks as `OrderDirector` does it. Which parties are due in one tick the server does not tell, so they are dealt out evenly: the mean holds and the spread between ticks does not. The fields are 24 used in turn, so that they are not all in the near cache. The processor has a very large shared cache, which a smaller one would not match.
- **Asking the ways** (`WayField::Toward`) is part of the rest. The server asks only for a rifleman who cannot see its target and holds no cover, and does not say who that is. Asking for every awake rifleman would cost 44 ms in the clustered case, which is only an upper bound and more than the whole rest. The profile below puts what is really asked at about 5 ms.
- **Snapshots** go through encoders of the harness's own, which are given what the server's were given. Where everything fits in a datagram all of them came out at the size the server sent. In the crowded cases an encoder that started later picks other bodies first, and between 13 and 38% had the same size to the byte. The work is the same.
- **Events** came to exactly the bytes the server sent, for every client in every tick.
- **Who is told of whom** gave the same bodies as the server's in every clustered case. Spread out it differs by bodies between 300 and 320 m, which depend on who held them before.
- **`Simulation::Step`** runs on a copy of the fight in every tenth tick, so on ten samples in a run with 200 players and AI. The copy is made before the clock starts.
- **The rest** is thinking, taking inputs, looking bodies up by number, and copying messages into the loopback wire. It holds the errors of all the other parts too.

**Under a profiler.** A second build of the clustered case with 200 players and AI, with `gprof`, over the whole run and not only the timed ticks. It gives shares and no times. Of `GameServer::Step`:

| Part | Share, about |
|---|---|
| `RunnerFloorMeters`, inside `Simulation::Step` | 31% |
| `WayField::LeadTo` | 20% |
| `GameServer::SendSnapshot`, with the encoder | 19% |
| `Interest::Update`, two thirds of it sorting | 14% |
| `WayField::Toward` | 6% |
| `GameServer::SendEvents` | under 1% |

The two methods agree on the ways, the snapshots and the events. **Events cost bytes and hardly any time.**

## The top bottleneck

`RunnerFloorMeters` (`GameLogic/RunnerMotion.cpp`) goes through every box in `Arena::Cover()`. A runner asks it about fifteen times a tick, along the way it is running, and about 300 runners were awake. `Arena::FloorMeters`, which soldiers use, reads only the boxes of the square the feet are in (ADR-058). A change that asks for the boxes near a runner in the same way is one measured change for VD-61. *Calculated* from the share, it could save up to about 25 ms of the 82, which does not reach 20 ms by itself. The ways, about 21 ms with the asking, the snapshots, 13 ms, and the sorting in `Interest`, about 5 ms, come after it.

Two more things showed up on the way:

- **A `WayField` of the deployed landscape is 9 MB**, measured as resident memory over fifty copies, because it holds the whole ground at 2 m. The server keeps one for each player, so 200 players hold about 1.8 GB, and copying one 200 times takes 0.69 s by itself, which is nearly all of the 0.7 s in which 200 clients join. ADR-055 foresaw this.
- **The bodies of a garrison that was dismissed stay in the fight.** In the spread case about 200 of the 1020 bodies are ones that lie at a site for a player who has gone on to another order. They are told of, and looked at for every pair.

## Beside ADR-059 and ADR-061

ADR-059 measured 200 players and 600 AI on level ground: 101 KB/s to a client, 75.6 of it events, a median step of 27 ms and a 99th percentile of 284 ms.

- **The bytes agree**: 101.2 and 75.3 KB/s. The players here shoot as they did there, an autorifle without a pause. With bursts of 20 ticks and rests of 45, as the soldiers of the garrison shoot, it is 66.9 KB/s and still over the target. At 60 players it was 43.3 KB/s and is 47.7.
- **The median step is three times as long**, 82 ms for 27. The old ground was level with nothing on it. The deployed one has 3827 boxes, and the floor under the runners alone is about 25 ms. Whether the old program had runners is not written down. How its 27 ms were made up is not either, so the remainder is not explained further than that the ground now has facets and buildings.
- **The 99th percentile is a third**, 95 ms for 284. There the ways of all players were led in the same tick, every ten ticks, and *presumably* that was the slow one. Here the garrisons wake one after the other as the players arrive, so the ways are spread over the ten ticks. The mean pays for them all the same. A fight in which all garrisons wake in one tick would have the old spikes, and this baseline does not show them.
- **At 60 players** the median was 3.3 ms and is 9.8, and the 99th percentile was 65 ms and is 17.2, for the same reasons.

The processor is of the same clock as the one in ADR-061, an Intel Xeon at 2.3 GHz, and need not be the same model.

## What was driven, and how

- **The server** is the real `GameServer` on the arena read from `VectorDawn/Assets/Landscape`, called by one thread. Only `GameServer::Step` is on the clock. What the simulated clients do is not in it, though they share the core and its cache.
- **The clients** each have a loopback wire and a `SnapshotDecoder`. A snapshot is read three ticks after it was written, a round trip of 100 ms, and every input names the newest snapshot held, repeats the three ticks before, and carries the moment the client was drawing. The harness checks that every message decoded and that every input named the right snapshot. Nothing is lost or reordered.
- **The players walk.** They take orders at the terminal and go on foot to their places; nothing reaches the server but messages. Where a player goes is decided by reading the server's state, which a client cannot. At their place they run in circles around a point of their own and shoot steeply upward when nobody stands over them, so that a shot costs an event and seldom a hit. **Clustered** is all of them within 21 m of the middle of one site. **Spread** is the mainland sites in turn. With AI a player goes where its order is. Every board starts with the same offers, so before anything is timed the players shoot each other at the terminal: that fails an order that is not wanted, and the next board has other sites.
- **The AI are the garrisons of the players' orders**, riflemen and runners. The harness counts, after every timed step, those that are awake and stand. The timing starts when at least 95% of the players are in place, at least 600 AI are awake, and three seconds have passed. No timed tick had fewer than 612.
- **The orders are tuned so that the crowd lasts.** Garrisons wake from 60 m, riflemen shoot at random, runners come close and do not strike, and the AI stand up with a hundred times the strength. With the game's own numbers players and AI fell faster than they came. So there are fewer hits, broken shields and deaths in the events than in a real fight, and the strength of a wounded AI is not seen to change in a snapshot. Two players fell in the timed ticks of the spread case and one in that of 60 with AI.
- **The machine**: a cloud machine with four virtual cores of an Intel Xeon at 2.3 GHz, 15 GB of memory. The run was pinned to one core with `taskset`. The load average was 1.0 to 1.5 before each scenario, which is the benchmark itself and the tail of a build. Other tenants of the host are not visible, and the first run of ai-clustered-200, at 130.8 ms for the 99th percentile, may show one.
- **How long it takes**: the timed ticks of the largest case are over in 100 seconds. Before them it steps the players to their places, which takes another one to five minutes.

## Run it

`VECTORDAWN_CROWD_MATRIX` is `all` or the name of one scenario, and `VECTORDAWN_CROWD_OUT` is a directory. Without the first only a small scenario runs, in every run of the suite: six players and eight awake AI at the hub, twice, which must come out the same. A run writes `<scenario>-steps.csv` and adds a line to `summary.csv`, so each repetition gets a directory of its own.

The command that fills the Windows column, from a Developer PowerShell in the root of the repository, on a quiet machine:

```powershell
msbuild VectorDawn.slnx /p:Configuration=Release /p:Platform=x64 /m /v:minimal /nologo
$env:VECTORDAWN_CROWD_MATRIX = 'all'
foreach ($run in 1..3) {
  $env:VECTORDAWN_CROWD_OUT = "$env:TEMP\VD-03\run$run"
  vstest.console.exe x64\Release\GameLogicTests.dll /Platform:x64 /Tests:TheWholeMatrixIsMeasuredWhenItIsAskedFor
}
```

## Not checked

- Anything on Windows: the build with MSVC, the Release figures, and the command above, which has not been run.
- The cost of QUIC. A loopback wire copies a message and nothing more.
- A mass reconnect, thirty against thirty, and a fight with the game's own tuning. The first two are VD-61's.
