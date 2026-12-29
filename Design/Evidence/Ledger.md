# Implementation ledger

Where every assignment of the [multi-agent implementation plan](../07-multi-agent-implementation-plan.md) stands. The lead keeps it, and changes a row in the same pull request as the evidence for it. **Last changed on 2026-12-29.** Baseline: `83ccd46`.

The states are the plan's. **Accepted** means that the lead reviewed the change and that all of the card's acceptance is met. **Needs evidence** means that the work is done and a run that only a person or a Windows machine can make is not. **Needs decision** means that the owner has a choice to make. **Remaining** means that a card before it is not accepted.

## Gates

| Gate | State | What is missing |
|---|---|---|
| G0, the baseline | **Needs evidence** | Three samples of each route on the x64 laptop, and the crowd matrix in a Windows Release build |
| G1 to G6 | Not started | The gate before each |

No gate has passed.

## Cards

| Card | What | State | Evidence | Next, or what it waits for |
|---|---|---|---|---|
| VD-01 | The existing picture | Needs evidence | [Protocol and script](G0/VD-01-capture.md), measured minute in the run report ([ADR-023](../ADR/ADR-023-measuring-a-run.md)) | Stefan: nine samples on the x64 laptop, about 40 minutes |
| VD-02 | The rifle switch | Accepted | [Notes](G0/VD-02-rifle-switch.md), two tests in `SimulationTests.cpp` | None. Its finding goes to VD-16 |
| VD-03 | The crowd baseline | Needs evidence | [Notes](G0/VD-03-crowd-baseline.md), harness and four tests in `GameLogicTests`; Linux figures only | Run the matrix in a Windows Release build, unattended |
| VD-11 | Ground the Print Hall | Needs decision |  | G0, and how static occlusion is stored |
| VD-12 | Attach the case to the carrier | Needs decision | Built and reviewed ahead of G0, on a branch ([ADR-108](../ADR/ADR-108-the-case-on-the-back.md)). Not seen in the game | G0, the owner's yes to the look of the harness, and a run on Windows |
| VD-13 | Make danger audible | Needs decision | Built and reviewed ahead of G0, on the same branch, with protocol 17 ([ADR-109](../ADR/ADR-109-cues-that-say-danger.md)). Nobody has heard it | G0, the owner's yes to what each cue means, and a run on Windows |
| VD-14 | Highlight roll-off | Remaining |  | VD-11, and approval of the render target experiment |
| VD-15 | Stage the way home | Remaining |  | VD-12, and approval of the staging |
| VD-16 | Decisions under pressure | Remaining |  | VD-13, and approval of the temporary switch cost |
| VD-21 | Two remote clients | Remaining |  | G1, and the test topology and identities |
| VD-22 | Response time in a group | Remaining |  | G1, and the support module |
| VD-23 | Target readability | Remaining |  | G1, and how stranger, ally and hostile are marked |
| VD-24 | Interest and session boundaries | Remaining |  | VD-21, and the visibility and reconnect policy |
| VD-25 | Eight-player trial | Remaining |  | VD-22, 23 and 24, and eight people |
| VD-31 | Durable ownership | Remaining |  | G2, and account identity, storage and backup |
| VD-32 | The shared salvage site | Remaining |  | G2, and protection, loss by band and disconnect rules |
| VD-33 | What is at risk | Remaining |  | G2, and the loss matrix |
| VD-34 | Contested pickup and death | Remaining |  | VD-31, 32 and 33 |
| VD-35 | One loop without an order | Remaining |  | VD-34, and recipe, cost and trade terms |
| VD-41 | Replacement costs and supply | Remaining |  | G3, and goods, price bounds and sinks |
| VD-42 | The conflict keeps moving | Remaining |  | G3, and patrol behavior |
| VD-43 | Indirect light in one district | Remaining |  | G3, and probe storage |
| VD-44 | The 50-player test | Remaining |  | VD-41, 42 and 43, and 50 people |
| VD-51 | The campaign clock | Remaining |  | G4, and ties, weights and windows |
| VD-52 | The rollover | Remaining |  | G4, and vault, purse and backups |
| VD-53 | The handover | Remaining |  | G4, and what is disclosed when |
| VD-54 | A compressed campaign | Remaining |  | VD-51, 52 and 53 |
| VD-61 | The 200-player ceiling | Remaining |  | G5 |
| VD-62 | One more district | Remaining |  | G5, and which one |
| VD-63 | The release rehearsal | Remaining |  | G5, and a human release owner |

## What G0 found

- **The ideal rifle switch kills in 2.63 seconds, outside the decided band of 3 to 5.** The server charges a player nothing for changing weapons, while the table in [combat and the arena](../02-combat-and-arena.md) assumes half a second. AI soldiers do wait that long. VD-16 compares the two, and the owner decides.
- **200 players with 600 awake AI are far over the server's budget** on Linux: 95 ms at the 99th percentile for a target of 20, and 101 KB/s to a client for a target of 35. The floor under a runner is the largest single cost, because it looks at all 3827 boxes of the land. 60 players with 120 awake AI stay within a tick at 17 ms.
- **No frame of the graphics work of 2026-12-28 has been measured** (ADR-098 to ADR-107). Whether 1080p holds 120 frames a second is not known, so no heavier effect is accepted before VD-01 has its samples.

## The thirteen techniques

The plan gives each an owner card. None has been judged, because each is judged against VD-01's samples.

| Technique | In the game at the baseline | Card |
|---|---|---|
| 01 Procedural noise, 02 normal mapping, 03 roughness maps | Yes, ADR-104 | VD-11 |
| 04 Ambient occlusion | For bodies, ADR-103. Not at corners and foundations | VD-11 |
| 05 Soft directional shadows | Yes, ADR-048 | VD-11 |
| 06 Subsurface scattering | No, deferred by the plan | VD-01 |
| 07 Planar reflections | An approximation on the river and the sky on the sea, ADR-106 and ADR-107 | VD-23 |
| 08 Global illumination | No | VD-43 |
| 09 Water caustics | No, optional | VD-43 |
| 10 Fresnel rim | Yes, ADR-103 | VD-14 |
| 11 Volumetric fog | Distance haze, and mist at the falls only, ADR-100 | VD-23 |
| 12 Emissive bloom | Yes, ADR-049 | VD-14, VD-23 |
| 13 Filmic tone mapping | No | VD-14 |

## Review of the first batch

The three cards were built by three agents in worktrees of their own, from the same commit, and reviewed by the lead, who wrote none of them. The lead then changed VD-01: the report of the unchanged build could not give a median or a minute of its own, so the run report got both, and the script no longer looks for a tool that would have filled the gap. That change is the lead's own and has had no second reader.

**To take the work up again:** put the archive of VD-01 and the CSV files of VD-03 beside their notes, fill in both tables, judge the frame against 8.33 ms, and close G0. VD-12 and VD-13 are then merged, once the owner has approved them, and VD-11 is next.
