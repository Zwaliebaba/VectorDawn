# ADR-108: The case rides on the back, on a latch

Status: **approved by the owner from the pictures on 2026-12-29**, with a case that is put down behind the player. It waits for gate G0. Built ahead of gate G0 as card VD-12 of the [plan](../07-multi-agent-implementation-plan.md), on a branch. It changes one part of [ADR-097](ADR-097-recover-orders.md): how a case that is carried is drawn.

## Context

A carried case floated 0.55 m before the carrier and turned with the view. Measured, the rifle went into it in every clip, in some as deep as its middle. The place that a copy of a mesh has ([ADR-078](ADR-078-many-copies-of-one-mesh.md)) turns around the vertical axis only, so such a copy cannot lean with a body.

## Decision

- **The case hangs on the soldier's back,** from the chest bone, its long side across the back and its middle 1.40 m over the ground. Both hands and the rifle stay as they were.
- **A harness holds it:** a rail on the pack the soldier has, a carriage that runs in it, and two claws over the upper edge of the case. It is 528 triangles made in code (`MakeCaseHarnessMesh`), every edge cut once at 45 degrees, in the soldier's own `Black`, `ArmorDark` and `Glow`. No asset and no material is new. It is worn while a Recover order is out.
- **Its lines are lit while it holds,** in the green of the Canon, and out while it does not. Ownership is a line, as the style guide has it. The amber of the case's lamp stays.
- **The latch runs up the rail, by up to 0.35 m, as the body leans back** to aim steeply up. Without that the legs of a runner go into the case somewhere between 40 and 60 degrees.
- **The case travels between the ground and the latch:** 0.45 s up, around the carrier and not through it, and 0.30 s down. The claws open for that and are folded otherwise. This is drawn only, by `CaseHarness`, from the state on the order board. The server's decision holds from the moment it arrives, and nobody waits for the picture.
- **A case that is put down lies half a meter behind the player** (`CASE_BEHIND_METERS`), where it comes off the back, and not between the feet. The server says so. Where a wall or a crate leaves no room behind, it lies at the feet, so it never lies in or beyond a wall.
- **Only a change that is seen moves it.** A board that is there on joining, that comes again or that belongs to another order shows the case where it is. So does a lift from more than 6 m away, which no player can make.
- **It is drawn with the skinned pipeline,** as a rifle is: one matrix takes a mesh anywhere. No shader, no pipeline and no `MeshCopy` changed. The order's case is drawn this way wherever it is, so that nothing changes look at the lift; the others stay copies.
- **It throws a shadow,** and so does the harness, because what goes through the skinned pipeline can go into the map of what moves. That is two draws more in each of the two passes, of 128 that a frame has.
- **Without the soldier's model** there is no back, and the case floats as before.

## Why the back

The least distance in centimeters between the case, as a box of the model's size, and the triangles of the rifle, the head and the legs, over idle, walk, run, back, strafes, dashes, a jump, turns, reload, hits, and firing at -80 to +80 degrees standing, running and backing up. Less than nothing is an overlap, and -12.5 is the most the measure can say.

| Place | Rifle | Head | Legs | Remark |
|---|---|---|---|---|
| **Back, with the rail** | **30.1** | **9.9** | **4.2** | -5.3 to the legs in a dash forward with an aim 80 degrees up |
| Back, without the rail, at 1.33 m | 29.4 | 13.2 | -12.5 | Somewhere between 40 and 60 degrees up, running |
| Back, upright | 29.4 | 11.7 | -10.7 | |
| Left hip | 2.3 | 24.2 | -12.5 | The legs in strafes, the left arm in a reload |
| Behind the hips | 8.6 | 3.0 | -12.5 | The heels in every run |
| Chest | -12.5 | 3.7 | -12.5 | The rifle and both arms in every clip |
| Before (ADR-097) | -12.5 | -12.5 | 8.0 | The rifle in every clip |

From the chase camera, over the right shoulder, the case adds nothing to the disc of a tenth of the picture's height around the crosshair, from 75 degrees down to 75 up. Its nearest pixel is 258 of 1080 lines from the crosshair on the level and 93 at the worst, where the soldier alone is nearer. It covers 0.7% of the picture beyond the soldier on the level, and 7.9% at 60 degrees up. Over the left shoulder, which only the tuning keys give, it comes into that disc from about 45 degrees down and at about 60 up.

## Checked, and not

*Checked* with g++ 13 in the cloud: `CaseHarnessTests`, and the pictures in the report of the card, which are made by the game's own classes and shaders on a software driver. *Not checked:* a build with MSVC, the renderer of the harness on Direct3D, the game itself and what it costs in a frame.

## What it leaves open

- **The cases at other sites throw no shadow.** They stand still, so the map of what stands still could hold them as copies that are drawn once.
- **Other players see neither,** as in ADR-097.
- **The harness comes and goes with the order.** Putting it on is not shown.

## How to undo it

Revert the commit, and the change to `WinMain.cpp` with it. Without that change alone, the game draws the case as ADR-097 did.
