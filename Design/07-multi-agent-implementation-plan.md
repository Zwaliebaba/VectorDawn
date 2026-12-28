# Vector:Dawn multi-agent implementation plan

**Status — Proposed.** This plan sequences the director’s review of [`aae58fb`](https://github.com/Zwaliebaba/VectorDawn/tree/aae58fb207aadd22ab14eb132317054780b6abeb). The [foundation](00-foundation.md), subsequent owner decisions, [engineering rules](../AGENTS.md) and [decision records](ADR/) govern implementation. Refresh the baseline against current main before starting. All 30 assignments start unclaimed. No gate has passed by virtue of this document.

**Player promise.** Your body can be reprinted. Someone else can walk away with your rifle.

Start with a ten-minute solo return through Tessel. The player leaves the Print Hall, reads two paths, lifts a case, hears the printer start ahead and chooses whether to abandon the load to fight. In the later shared version, a stranger can reach the dropped salvage first. A surviving rifle keeps its maker’s mark. Use the existing personal Recover order for solo tests and a distinct shared object for the online experiment.

## Execution prompt

Copy this into an agent session with repository access.

```text
Act as Vector:Dawn's integration lead. Read AGENTS.md, Design/00-foundation.md and Design/07-multi-agent-implementation-plan.md. Execute the plan, starting at the earliest unpassed gate. Use one lead and up to three concurrent worker agents. On a fresh run, give VD-01, VD-02 and VD-03 to separate agents in isolated worktrees from the same main commit. Implement the assignments, run the applicable checks and review each handoff. Preserve decided rules, obtain owner decisions for unresolved design choices and continue independent work. Never substitute simulated results for Windows or human playtests. Continue through each evidenced gate. If blocked, deliver completed changes, outstanding evidence and an exact resume point. Keep implementation commits on focused branches for review. Do not push to main, publish or touch live services without separate authorization.
```

For one milestone only, append “Stop after G0 and return the evidence bundle.” For a resumed run, supply the last accepted task ledger and commit. The lead reads the evidence before skipping any assignment.

## Who owns what

- **Lead** owns sequencing, cross-project contracts, gameplay decisions escalated to the owner, integration and gate sign-off. Only the lead edits `VectorDawn/WinMain.cpp`, shared protocol definitions, solution structure and shared release configuration. Coordinate any public header change before consumers use it.
- **Three workers at most** take the specialties named on ready cards. A specialist role can change between batches. Assign one owner per file, including tests and project metadata. Use isolated branches or worktrees at the same recorded revision. With fewer workers, run ready cards in ID order.
- **Reviewer** is the lead or a worker who did not author the change. Review diffs, rerun affected tests and compare the integrated build with the same baseline. Human testers judge feel and visibility. The owner resolves open design rules and accepts the release.
- **Before coding** read the entire `AGENTS.md`, the cited design sections and the relevant ADRs. A label such as “ADR 097” means the file with that number under `Design/ADR/`. A library filename without a directory is relative to the owning project. Ask for unresolved owner choices only when the work depends on them. Continue independent tests and reversible comparisons.

## Dispatch and integration

1. Record the base commit and check current changes. Do not overwrite another contributor’s work. Give each worker its card, scope, upstream evidence and the common worker prompt below.
2. The table shows a safe default schedule. A task may start as soon as every listed prerequisite has been accepted, its files are free and required choices are recorded. Each gate requires all tasks in its row. Read-only research can run ahead. The first three tasks are independent.
3. Before parallel work that crosses a boundary, have the lead record the minimal interface, validation, compatibility and test fixtures. For personal orders the order board remains authoritative. For shared salvage the server owns object ID, revision, owner or world location, and the result of each action. The client renders the last authorized state. Do not expose hidden player data. Keep client and server communicating through the existing transport.
4. Reserve shared files explicitly. The lead assigns ADR numbers from the latest main and coordinates any `.vcxproj` and `.filters` edits with the owning worker. Land each engineering decision with its implementation. Use a single owner for each binary source asset and deployed copy. Split broad cards into focused changes and review one change per PR.
5. Review the dependency producer first. Merge accepted changes into a local candidate in dependency order, then by ID where independent. Rerun checks after each integration. If a candidate fails, isolate its change and return it to its owner. Keep passing work. Never reverse unrelated edits or reset live data.
6. Maintain a ledger in the execution handoff. Use one row per card and gate. Record Ready, Active, Needs decision, Needs evidence, Failed or Accepted, with revision, owner, tests, evidence location and next action. An optional effect can close with a measured rejection. A missing required test cannot pass a gate.

| Gate | First parallel batch | Follow-up by dependency | Result |
|---|---|---|---|
| [G0](#g0) | 01, 02, 03 | Lead consolidates baseline | Comparable runs and fixtures |
| [G1](#g1) | 11, 12, 13 | 11 → 14, 12 → 15, 13 → 16 | Solo vertical slice |
| [G2](#g2) | 21, 22, 23 | 21 → 24, then 22 + 23 + 24 → 25 | Remote arena |
| [G3](#g3) | 31, 32, 33 | All three → 34 → 35 | Durable loot and trade |
| [G4](#g4) | 41, 42, 43 | All three → 44 | 50-player district |
| [G5](#g5) | 51, 52, 53 | All three → 54 | Campaign rehearsal |
| [G6](#g6) | 61, 62, 63 | Lead reviews combined staging build | Expansion decision |

Numbers abbreviate task IDs, so 01 means VD-01. In G1, VD-15 and VD-16 share the route only as data. Use the frozen map for the comparison, then repeat against the integrated route to isolate the effect of geometry.

## Worker prompt

```text
You own [ID] on [BASE SHA]. Read the execution plan, AGENTS.md and your cited files. Check each predecessor against the supplied evidence. Declare exactly which files you will edit and coordinate overlaps with the lead. Implement only this assignment and its tests. Keep proposed experiments reversible. Request shared interfaces from the lead before depending on them. If a choice or runtime is unavailable, complete independent work and describe what remains. Return your focused diff or commit, verified evidence, failed or skipped checks, assumptions, rollback and the next dependency. Do not merge or publish.
```

## Verification contract

- **All changes.** Follow the existing project layers and C++ rules. Keep MSBuild project and filter registrations aligned. Use the existing toolchain and the repository’s approved packages. Run the Linux checks in [checks.yml](../.github/workflows/checks.yml). Use the pinned clang-format version from `Build/CheckFormat.py`.
- **Windows work.** Restore NuGet packages as in [build.yml](../.github/workflows/build.yml), use Developer PowerShell, build the root solution and run every test DLL from all six library suites with `vstest.console.exe`. Check actual test counts and failures. Run the game after rendering, input, audio or presentation changes. Capture performance on Release x64. Report unexecuted checks as pending.
- **Graphics.** Use the project’s 1080p, 120 fps goal on the target x64 laptop, approximately 8.33 ms per frame. Proposed acceptance is a warmed median frame interval at or below 8.33 ms per route and no repeatable p99 regression over 5% against its matched baseline. Report presentation limits, CPU and GPU separately. Repeat with the same settings, seed and route. Investigate existing budget failures before accepting heavier effects.
- **Visibility.** Alternate baseline and candidate order without disclosing which is which. Measure recognition time and errors at 40, 60 and 120 m for bright and shaded targets, plus dusk when available. Hold geometry, cover, fog and faction information constant across presets. Reject a repeatable advantage or a hidden-player leak. Include muted and reduced-flash play.
- **Combat.** The review’s 2.63 s ideal switch kill is an isolated estimate. Compare it with measured server ticks and human duels. Keep the 3–5 second design goal under review using real reaction data. Test three players against three and AI-assisted five against five once the arena supports them, then repeat at each multiplayer milestone.
- **Player evidence.** The four-of-five replay screen and three-run benchmark protocol are proposed early signals. Test with both modules unlocked too. Track the existing 25–75% Press On range over a larger sample and record the denominator. A crowd of bots can validate load only. A 50-person community test needs people.
- **Operations.** Exercise interrupted saves, replayed actions, world-pack mismatches and campaign resets against disposable data. Keep backups, version the format and verify a restore. Publish no credentials, personal playtest data or raw dumps in Git.

```powershell
python Build\CheckProjectFiles.py
python Build\TestCheckers.py
python Build\CheckFormat.py
msbuild VectorDawn.slnx /p:Configuration=Debug /p:Platform=x64 /m /v:minimal /nologo
python Build\RunClangTidy.py
# Run the six suites using the discovery and vstest steps in .github/workflows/build.yml.
msbuild VectorDawn.slnx /p:Configuration=Release /p:Platform=x64 /m /v:minimal /nologo
```

## Graphics decisions

All thirteen techniques from the reference have an assignment. The observations describe the reviewed commit. Preserve the clean printed aesthetic and use changes in light to convey ownership, activity and danger.

| Technique | Current evidence | Proposed action | Owner |
|---|---|---|---|
| 01 Procedural noise | Generated tiles and water | Keep clean print variations and check repetition in motion | VD-11 |
| 02 Normal mapping | Nearby relief tiles | Check glints and the 45–75 m fade | VD-11 |
| 03 Roughness maps | Tone and roughness tiles | Keep paving matte, plate satin and visors bright | VD-11 |
| 04 Ambient occlusion | Local body grounding | Prototype static corner and foundation shading first | VD-11 |
| 05 Soft directional shadows | Fixed filtered static and moving maps | Inspect attachment and shimmer before variable softness | VD-11 |
| 06 Subsurface scattering | No dedicated pass found | Defer unless a close-up needs translucent material | VD-01 |
| 07 Planar reflections | Approximate river planes and sky on sea | Defer a mirrored scene draw. Test for information leaks | VD-23 |
| 08 Global illumination | Sky, ground, lamp and combat fill | Try sparse baked probes under the hall | VD-43 |
| 09 Water caustics | No dedicated pass found | Optional shallow riverbed comparison only | VD-43 |
| 10 Fresnel rim | Angle-dependent character and water highlights | Keep the sky-colored rim readable in shade | VD-14 |
| 11 Volumetric fog | Distance haze and local mist | Keep visibility invariant. Restrict any light shafts to safe scenery | VD-23 |
| 12 Emissive bloom | Alpha-selected halo | Preserve its mask through resolve. Test reduced flashes | VD-14, VD-23 |
| 13 ACES filmic tone mapping | 8-bit sRGB scene | Test FP16 and a fixed-exposure curve before the HUD | VD-14 |

## Handoff template

```text
ID / gate | owner | reviewer | status | base and result commits
Prerequisites and decision references
Paths changed and interface changes
Commands, platform, test counts and evidence links
Baseline, observed result and remaining uncertainty
Rollback procedure and data compatibility
Next ready IDs or exact blocker and resume step
```

## Assignment cards

## G0

**Establish the baseline.** Reproduce the reviewed build and capture comparable evidence before tuning it.

**Gate review.** Three unmodified Windows runs per route, a reproducible damage fixture and an uncensored server timing baseline. If hardware is unavailable, retain the fixtures and keep runtime sign-off pending.

### VD-01 — Capture the existing picture

**Rendering** · **Requires** Ready at kickoff

- **Write scope** — Capture notes and run reports only
- **Read** — VectorDawn/WinMain.cpp, ADR 023, 101, 107, Design 06 §5
- **Implement** — Use the unchanged x64 Release build. Record the Print Hall exit, a relay fight with a shield break and a shoreline sprint. Archive VectorDawn-last-run.txt after each run before it is overwritten. Save route inputs, camera pose, sun, driver, settings and seed or save copy.
- **Acceptance** — Three 60-second samples per route after warm-up. Log CPU, GPU and frame intervals, p50, p99, worst frame and VRAM. Flag missing counters. Keep unedited clips.

### VD-02 — Reproduce the rifle switch

**Combat** · **Requires** Ready at kickoff

- **Write scope** — Tests/GameLogicTests/SimulationTests.cpp
- **Read** — GameCommon/Weapon.h, Vitals.cpp, GameLogic/Simulation.cpp, Design 02 §4
- **Implement** — Script a stationary light frame 25 m away, body hits only, no abilities. Compare pulse, auto and the earliest legal switch. Use the real server tick order. Keep current tuning.
- **Acceptance** — Report shot counts and first-trigger-to-kill ticks. Reconcile any difference from 109, 102 and 79 ticks in the isolated review. Do not make those estimates permanent balance requirements.

### VD-03 — Establish the crowd baseline

**Server** · **Requires** Ready at kickoff

- **Write scope** — Benchmark harness outside the shipping build and timing tests
- **Read** — GameLogic/StepRecord.cpp, GameServer.cpp, ADR 059 and 061
- **Implement** — Repeat spread and clustered sessions at 8, 60 and 200 simulated players. Include 200 plus 600 awake AI. Measure navigation, encoding and events separately. Capture raw step times.
- **Acceptance** — Report p50, p99, max, missed ticks, per-client bytes and sample count. StepRecord reports the maximum if p99 reaches its overflow bucket. Check a trace with 98 fast ticks, one 60 ms and one 280 ms. Nearest-rank p99 must be 60 ms.

## G1

**Make the return trip memorable.** Polish the ten-minute solo Recover route. Preserve Clear as a separate test of the Press On gamble.

**Gate review.** Play Recover from two pads and Clear with a second offer. Keep the approved visual variant only if it meets the frame and visibility tests. Confirm that at least four of five fresh testers voluntarily start another order.

### VD-11 — Ground the Print Hall

**Rendering** · **Requires** G0

- **Write scope** — NeuronClient/Shader/FacePS.hlsl and approved shading inputs
- **Read** — ADR 048, 103, 104, Design/Art/Style/README.md
- **Owner choice** — Approve how static occlusion is stored before altering the asset format.
- **Implement** — Bake subtle occlusion at kit seams and wall bases in a prototype. Affect indirect light only. Retain foot shading and the unmodified comparison path. Check existing relief, roughness and filtered shadows in motion.
- **Acceptance** — Provide matched A/B shots on the plaza and in cover. No doubled foot shadows, dark halos or shimmer through the 45–75 m tile fade. Report cost per frame.

### VD-12 — Attach the case to the carrier

**Presentation** · **Requires** G0

- **Write scope** — GameApp/SiteMesh.cpp, SoldierAnimator.cpp and related GameApp tests
- **Read** — ADR 097, GameApp/SiteMesh.cpp, GameLogic/OrderDirector.cpp
- **Owner choice** — Confirm harness treatment with the art owner.
- **Implement** — Replace the floating placement with a visible latch on a powered harness. Match pickup, carried and dropped poses. Preserve existing aim, sprint restrictions, shooting and dash. Request moving-shadow work separately if required.
- **Acceptance** — No rifle clipping in idle, run, turn, jump or dash. Drop and relift restore the right pose. Case casts or receives a convincing contact shadow. Capture both camera shoulders where supported.

### VD-13 — Make danger audible

**Audio** · **Requires** G0

- **Write scope** — GameApp/SoundCue.*, SoundTable.*, BodySound.*, audio assets and corresponding tests
- **Read** — ADR 039, 096, 097, GameApp/CombatAudio.cpp
- **Owner choice** — Approve cue meanings. If a state is unavailable, request the contract before editing any protocol.
- **Implement** — Add separate latch, printer activation and generator-under-attack cues from confirmed state transitions. Preserve the runner rasp and shield break. Supply a short list of equivalent muted-play cues to the presentation agent.
- **Acceptance** — No duplicate cue after a repeated snapshot, no phantom activation on join. Record a noisy mixed encounter and verify spatial direction, warning lead time and muted equivalents.

### VD-14 — Test highlight roll-off

**Rendering** · **Requires** G0, VD-11

- **Write scope** — NeuronClient/GraphicsDevice.*, render pipelines and Halo shaders
- **Read** — ADR 049, 101, NeuronClient/HaloPipeline.cpp, GraphicsDevice.h
- **Owner choice** — Approve the render-target experiment. Record the adopted pipeline in an ADR.
- **Implement** — Prototype FP16 scene color with compatible 4× MSAA resolve and emissive alpha. Compare fixed-exposure ACES-style mapping and a gentle curve against sRGB. Keep overlay after mapping. Inspect sky, water, armor and bright signs.
- **Acceptance** — A/B captures at identical poses. Preserve faction hues and HUD reference colors. Verify resize, fallback, sample support and VRAM. Return a keep or revert recommendation using the frame gate.

### VD-15 — Stage the way home

**World art** · **Requires** G0, VD-12

- **Write scope** — Design/Art/Hub, Citizen and approved matching deployed art
- **Read** — Design 04, Design/Art/Style/README.md, ADR 052, 097
- **Owner choice** — Approve the staging and any change to route geometry.
- **Implement** — Frame the exit with repeated citizens, a warm terminal and distant faction tower. Make two return paths legible on Pads 4 and 5 using existing hard cover. Ask the lead for scene wiring. Preserve procedural site rules.
- **Acceptance** — At 40 m players identify the exit and faction emblem in grayscale. Check traversal, projectile collision, AI paths and no added concealment. Save a reversible scene diff.

### VD-16 — Test decisions under pressure

**Combat** · **Requires** G0, VD-13

- **Write scope** — GameLogic order and encounter tests, playtest script
- **Read** — Design 02 §4, Design 04 §9, ADR 058 pressing on, 097
- **Owner choice** — Approve the temporary switch variant before exposing it to testers. Permanent rules require a separate decision.
- **Implement** — Compare equal pack sizes on Pads 4 and 5. Log first warning, first contact, dropped cases and survival. Run the existing switch rule against a temporary half-second comparison. Test a separate Clear run with Press On.
- **Acceptance** — Match the results to the 3–5 s duel intent. Show whether players can react and can explain why they lost. Recommend at most one reversible tuning change. Log Press On offers and accepts.

## G2

**Prove remote combat.** Bring two remote clients into the same simulation, then raise the test to eight. Keep orders personal and saves disposable.

**Gate review.** Two and eight remote clients connect and rejoin without cross-session rewards. Maintain 30 Hz with eight players and about 60 NPCs. Review focused fire, support and visibility results before funding persistent loot.

### VD-21 — Connect two remote clients

**Networking** · **Requires** G1

- **Write scope** — GameLogic/ServerHost.*, NeuronServer/QuicListener.*, NeuronCore/QuicConnection.*
- **Read** — ADR 005, 009, 011, 055, 063, VectorDawn/WinMain.cpp
- **Owner choice** — Approve remote test topology and test identities. Never expose the development trust bypass remotely.
- **Implement** — Keep an in-process local mode. Add a private remote test configuration with authenticated peers and validated certificates. Lead owns startup selection. Reject mismatched protocol and world hashes.
- **Acceptance** — Two Windows hosts exchange real inputs and snapshots. Invalid trust or version is refused. Reconnect yields one live body. Local mode still works. Record RTT and packet loss.

### VD-22 — Prove response time in a group

**Simulation** · **Requires** G1

- **Write scope** — GameLogic/Simulation.*, SoldierAi.*, related simulation tests
- **Read** — Design 02 §§5 and 11, ADR 015, 098
- **Owner choice** — Support is decided. The specific module and values require owner selection. Lead lands any common fields first.
- **Implement** — After choosing a support action, simulate 3v3 and 5v5 focused fire with bots filling empty seats. Compare timing across 0, 60 and 100 ms RTT, jitter and loss. Keep one hit test for people and AI.
- **Acceptance** — Report shield breaks, focus start, support response and deaths. Only count 5v5 trials where bots demonstrably focus. Supply the lead with the human validation script.

### VD-23 — Protect target readability

**Presentation** · **Requires** G1

- **Write scope** — GameApp/Hud*, OrderGuide.*, SoldierLook.*, presentation tests
- **Read** — Design 05, Design 06 decision 11, ADR 051, 102
- **Owner choice** — Confirm how a stranger, ally and hostile are marked under friendly fire.
- **Implement** — Implement symbols independent of red and green, the muted cues from VD-13 and a reduced-flash variant. Use existing disclosed status only. Keep cover and distance fog identical between presets.
- **Acceptance** — Record silhouettes at 40, 60 and 120 m, bright and shaded. Spotting tests include color-vision simulations, muted audio and all presets. No extra through-cover marker or hidden threat.

### VD-24 — Test interest and session boundaries

**Server** · **Requires** G1, VD-21

- **Write scope** — GameLogic/GameServer.*, Interest.*, GameServerTests and InterestTests
- **Read** — ADR 055, 061, GameLogic/GameServer.cpp, Interest.cpp
- **Owner choice** — Approve a visibility and reconnect policy for the remote test.
- **Implement** — Keep personal orders independent. Exercise two clients at one site, disconnect during combat, and extend to eight. Define which visible bodies and audible events may be sent without disclosing hidden state.
- **Acceptance** — Trace simultaneous orders and disconnects. No crossed payouts, transferred first-player save, stale bodies or unauthorized tracking. Verify reacquisition around hard cover under latency.

### VD-25 — Run the eight-player trial

**QA** · **Requires** G1, VD-22, VD-23, VD-24

- **Write scope** — Remote trial logs, reproduction cases and performance report
- **Read** — Design 02 §11, Design 04 §9, ADR 055
- **Implement** — Exercise eight clients and about 60 NPCs. Schedule real 3v3 and focused 5v5 with AI filler. Compare two parties at the same sites while retaining personal garrisons. Record p99 timing, corrections, disputed hits and support decisions.
- **Acceptance** — 30 authoritative steps/s without accumulating backlog. Report whether reactive support lands in over half of eligible cases and whether both team compositions win. Escalate unresolved combat choices.

## G3

**Make a loss trustworthy.** Enable a separate, shared salvage object outside the personal order system. Prove the complete journey from collection to a crafted, transferable rifle.

**Gate review.** Two people finish the loop without an order. Every crash, reconnect, death and contested pickup resolves to one lawful owner or an explicit consumption record. Restore a backup and reconcile the same inventory.

### VD-31 — Make ownership durable

**Persistence** · **Requires** G2

- **Write scope** — GameLogic/Save.*, new approved persistence files and tests
- **Read** — GameLogic/GameServer.cpp, Save.cpp, ADR 042 pay and save, Design 00 §5
- **Owner choice** — Settle account identity, storage technology, migration and backup policy before writes.
- **Implement** — Separate authenticated per-world characters from connections. Assign durable identities to items and record transaction IDs, owner, maker and disposition. Isolate old solo saves. Document recovery and schema change.
- **Acceptance** — Prove player isolation, duplicate-request handling, crash recovery and restore from backup. No economy write is acknowledged before durable commit.

### VD-32 — Design the first shared salvage site

**World** · **Requires** G2

- **Write scope** — GameLogic site selection and matching tests
- **Read** — Design 00 §§4–5, ADR 055, 097
- **Owner choice** — Resolve secured-zone protection versus permanent friendly fire, loss by band and disconnect rules.
- **Implement** — Place one system-selected salvage opportunity with two readable routes. Preserve per-player Recover cases, order payouts and garrisons. Mark three proposed risk bands on a test map and specify the safe return path.
- **Acceptance** — Map fixtures prove the site is reachable and cannot be farmed from the hub. Log the band at each boundary, including the instant of death.

### VD-33 — Show exactly what is at risk

**Presentation** · **Requires** G2

- **Write scope** — GameApp item inspection, cache presentation and tests
- **Read** — ADR 099, 097, Design 00 §5
- **Owner choice** — Use the approved loss matrix and visibility contract. Do not assign item authority to the client.
- **Implement** — Prototype the second-player view with fixtures. Show one carried case, a world drop and a loot cache after body breakup. Display maker, owner where permitted and loss terms before entry.
- **Acceptance** — Another client sees the correct object only when authorized. No double case, lost prompt, invisible cache or UI leak of unseen players. Check camera occlusion.

### VD-34 — Resolve contested pickup and death

**Server** · **Requires** G2, VD-31, VD-32, VD-33

- **Write scope** — GameLogic shared-object transitions, GameServer.*, tests
- **Read** — ADR 055, 097, GameLogic/GameServer.cpp, Design 00 §7
- **Implement** — Bind the shared case to the durable store. Validate range, ownership, life and area rules on the server. Resolve simultaneous pickup, handoff, death, disconnect, deposit and retry using stable IDs.
- **Acceptance** — Two remote clients agree after every transition. Exactly one claimant wins each race. Forced restarts before and after commitment produce the same reconciled state. Personal orders still pass.

### VD-35 — Complete one order-free loop

**Economy** · **Requires** G2, VD-34

- **Write scope** — GameLogic fabrication and trade rules with tests
- **Read** — Design 00 §§4, 5 and 7, Design 01 §2
- **Owner choice** — Approve recipe, cost, condition, loss and trade confirmation terms.
- **Implement** — Consume salvage exactly once, fabricate one marked rifle, then exchange it hand to hand. Lead coordinates the approved client prompt and delivery. Keep currency and item moves atomic.
- **Acceptance** — Players A and B complete the loop without orders, then risk the rifle again. Replayed confirmations, cancellation and restart cannot create a second rifle. Maker identity survives transfer.

## G4

**Make the district feel inhabited.** Run a small player economy and a local faction conflict. Test whether a player who ignores the war has a reason to return.

**Gate review.** At 50 real concurrent players, record field encounters, trade completion and off-peak replacement times. Check voluntary next-day returns without orders. Hold expansion if empty routes or predatory loops dominate.

### VD-41 — Test replacement costs and supply

**Economy** · **Requires** G3

- **Write scope** — GameLogic marketplace and quartermaster logic, economic tests
- **Read** — Design 00 §§4–5
- **Owner choice** — Approve goods, price bounds and sinks. Leave market expansion for later.
- **Implement** — Pilot a small order book, a starter-kit fallback and a limited player-made upgrade. Simulate an absent specialist and one dominant supplier. Track material sources, sinks and abandoned orders.
- **Acceptance** — Report time to replace an issue-equivalent kit, fill rates and inflation in peak and off-peak cohorts. Compare the 20–30 minute hypothesis with observed income.

### VD-42 — Keep the conflict moving

**World AI** · **Requires** G3

- **Write scope** — GameLogic encounter scheduling, SoldierAi.*, WayField.* and tests
- **Read** — ADR 043, 061, 092, Design 00 §4
- **Owner choice** — Select patrol behavior, faction response and which sites can attract it.
- **Implement** — Prototype a bounded Canon and Apocrypha patrol encounter around rotating salvage. Add a readable flank or retreat and a distress signal. Measure shared navigation work before replacing per-session searches.
- **Acceptance** — Encounter can advance without an order. Verify reset, path recovery, bounded awake counts, safe-zone compliance and no duplicate payouts. Trace cost with zero and many observers.

### VD-43 — Test indirect light in one district

**Lighting** · **Requires** G3

- **Write scope** — NeuronClient lighting prototype and approved probe data
- **Read** — ADR 103, 106, 107, Design 06 §§2 and 5
- **Owner choice** — Approve probe storage and trial lighting conditions. The water comparison is optional.
- **Implement** — Compare sparse indirect probes at the Print Hall against the accepted baseline. Test two sun angles, avoiding baked ownership colors. If justified, compare a shallow-water caustic at the ford in a separate run.
- **Acceptance** — Submit clips and deltas for each variant. Keep only changes that improve depth within the frame and recognition gates. Record rejected tests as decisions.

### VD-44 — Run the 50-player test

**Research** · **Requires** G3, VD-41, VD-42, VD-43

- **Write scope** — Anonymous cohort summaries and decision memo
- **Read** — Design 00 §4, Design 06 §3
- **Owner choice** — Agree retention, density and market thresholds before recruitment. Obtain permission for identifiable recordings.
- **Implement** — Run a compact district with 50 people. Separate those ignoring orders from regulars. Measure encounters, voluntary return next day, lost kits, market fills and trips abandoned at the boundary.
- **Acceptance** — Compare observations with the design estimates of 1.6 minutes per encounter at 4 km² and 7.9 at 20 km². Record sample sizes, distribution and confounders. Recommend keep, concentrate or expand.

## G5

**Rehearse the first Dawn.** Prove territory control, scoring, Dusk, carryover and recovery on disposable copies of world data.

**Gate review.** Repeat a compressed eight-week Dawn and one-week Dusk. Verify historical records, prestige, inventory caps and deterministic recovery. Require a reviewed answer for ties and the odd territory count.

### VD-51 — Implement the campaign clock

**Territory** · **Requires** G4

- **Write scope** — GameLogic territory, standing and scoring rules and tests
- **Read** — Design 01 §§1–7, Design 00 §5
- **Owner choice** — Resolve ties, weighting, holder rules, vulnerability windows and starting split for an odd number of territories.
- **Implement** — Implement capture windows, daily territory credit, later-week weighting and prestige-only standings. Separate permanent reputation from contribution. Make Dusk capturable but scoreless.
- **Acceptance** — Boundary tests cover late ticks, tied totals, holder changes, repeated jobs, off-hours defense and the last scoring instant. Compare against hand-worked examples.

### VD-52 — Rehearse the rollover

**Persistence** · **Requires** G4

- **Write scope** — GameLogic save migration and recovery tests on disposable data
- **Read** — Design 01 §§1–4, GameLogic/Save.cpp
- **Owner choice** — Approve exact vault and purse caps, surplus conversion, backup retention and recovery targets.
- **Implement** — Snapshot the world. Reset holdings, structures, wanted status, guild storage and contribution. Keep characters, skills, patterns, reputation, guilds, history and marks on retained items. Apply vault, purse and prestige rules.
- **Acceptance** — Replay the same rollover twice. Match expected balances, specialties, starting holders and history. Interrupt midway and restore from a checked backup. Reconcile all items.

### VD-53 — Show the handover

**Presentation** · **Requires** G4

- **Write scope** — GameApp campaign map, territory record and tests
- **Read** — Design 01, Design 05
- **Owner choice** — Approve the disclosure and timing of campaign notifications.
- **Implement** — Use fixtures to show current control, time to Dusk, prestige winners and the item-by-item carryover preview. Conceal next-cycle specialties until opening.
- **Acceptance** — A muted, color-blind player can read the holder and reset time. Reconcile the preview with the migration result before integration. No future seed leak.

### VD-54 — Run a compressed campaign

**QA** · **Requires** G4, VD-51, VD-52, VD-53

- **Write scope** — Isolated campaign rehearsal and incident log
- **Read** — Design 01, handoffs from VD-51 to VD-53
- **Implement** — Accelerate the clock through a full cycle in staging. Reconcile the score, history and vault display with storage. Include a failed cutover, rollback and resumption.
- **Acceptance** — Two repeatable runs match the approved expected outcomes. Operators can restore from the runbook. Do not change a live world.

## G6

**Earn expansion.** Test the current build under load and grow the playable footprint one district at a time.

**Gate review.** On representative Windows hardware, meet the graphics and server targets, preserve visibility and pass the 50-player experience test again. Ship only after a staged rollback rehearsal and staffed operations review.

### VD-61 — Recheck the 200-player ceiling

**Performance** · **Requires** G5

- **Write scope** — GameLogic benchmark harness and targeted bottleneck tests
- **Read** — Design 06 §5, ADR 059 and 061
- **Implement** — Replay VD-03 against current code. Profile spread, single hotspot, 30v30 and mass reconnect. Separate AI navigation cost and event bandwidth from snapshots. Optimize one measured bottleneck per change.
- **Acceptance** — At 200 players plus 600 awake AI report p99 under 20 ms and downstream under 35 KB/s per client or record a failed gate. Include the worst client, tick debt and visibility regression results.

### VD-62 — Open one more district in staging

**World art** · **Requires** G5

- **Write scope** — Design/Art/Blender, landscape assets, traversal and pack tests
- **Read** — ADR 063, 072, 082, 092, Design 06
- **Owner choice** — Owner identifies the next district and approves the expansion criterion.
- **Implement** — Prepare one reversible district. Rebuild distant forms from real geometry, verify spawn connectivity and compare 50-person field traffic before and after. Keep the 20 km² island staged.
- **Acceptance** — Clients reject incompatible packs. No route exploits or collision gaps. Compare recognition and frame times on the three routes and in the new district. Restore the prior pack and verify hashes.

### VD-63 — Prepare the release rehearsal

**Operations** · **Requires** G5

- **Write scope** — Staging build notes, support checklist and restore drill
- **Read** — README.md, AGENTS.md §§3 and 7, Design 00 §§7–8
- **Owner choice** — Human owner selects publisher identity and release scope. No publishing or production change is delegated.
- **Implement** — Verify Release packaging, signed distribution path, queue behavior, crash reporting, moderation, abuse intake, support ownership and backup restore. Exercise the incident response without public access.
- **Acceptance** — Clean-machine install, reconnect, failed upgrade and rollback demonstrated. Name a human release owner and an on-call contact. Any missing coverage is a launch blocker.
