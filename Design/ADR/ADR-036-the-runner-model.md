# ADR-036 — The runner is drawn as its model, with whole-body clips and lights the game colors

Accepted on 2026-12-22, with the code that implements it.

## Context

[ADR-031](ADR-031-body-kinds-and-the-runner.md) put the runner into the fight as a box, because [the first outing](../04-first-outing.md) asks for the behavior to be judged before anything is modeled. The model arrived the same day: `VectorDawn/Assets/Models/runner.cmo`, made by `Design/Art/Model/tools/runner.py` and described in [the model notes](../Art/Model/README.md), and the owner asked for it to be in the game already. It has the soldier's first 18 bones, five materials and five clips, each of which moves the whole body.

The soldier is drawn by `SoldierRig`, `SoldierAnimator`, `SoldierCast` and `SoldierRenderer` ([ADR-020](ADR-020-soldier-animation.md)). Its animator layers an upper body that aims and fires over legs that walk, hangs a rifle from a hand and picks among six gaits. None of that is true of a runner.

## Decision

- **The runner has its own four types beside the soldier's, and shares none of the soldier's animation.** `RunnerRig` loads and mirrors the mesh and finds the five clips. `RunnerAnimator` blends them whole: Idle and Run by how fast the feet go, Strike over both, Flinch over all of it for its 0.15 seconds, and Death in place of everything, started from the pose the body was in. `RunnerPack` keeps an animator for each runner the client shows, as `SoldierCast` does for soldiers. `RunnerRenderer` holds the mesh on the GPU. A base type under both was not made: what the two animators have in common is three lines of pose blending, which `Neuron::BonePose` already owns.
- **The stride follows the ground covered,** one cycle of Run for every 3.4 meters, as the soldier's does. A runner slowed by its difficulty level, or leaping, does not slide.
- **The blow is drawn from the wind-up the server sends, and not from an event.** `SoldierView::windUp` runs from 0 to 1 over a number of ticks that differs by difficulty level (9 to 18, ADR-031). The animator maps it onto the first 0.4 seconds of Strike, which is where the clip lands its hit, so the arm comes down when the blow lands at every level. At the easiest level the arm rises at two thirds of the speed it was authored at. When the wind-up returns to 0 the rest of the clip plays in its own time.
- **The game colors the lights.** The material named Glow holds the soldier's green in the file. `RunnerTints` makes it white, the color of no side, and `RunnerGlow` says how brightly it burns: between 0.30 and 0.55 of full on a new value 18 times a second, nearly out about one time in eight, each runner to its own rhythm, and rising to full with the wind-up. The lights at full are what the white box of ADR-031 was: the sign that a blow is coming. A fallen runner's lights are out.
- **Runners are drawn with the soldiers' skinned pipeline.** A frame begins a `Neuron::SkinnedPipeline` once and counts its draws together (ADR-019), so `SoldierRenderer` hands its pipeline out and `RunnerRenderer::Draw` uses it after the soldiers are drawn. A runner takes one of the frame's 128 draws.
- **What fell lies where it fell.** The server shows a fallen body with no plating and may place it elsewhere for a later fight. The pack follows a killed body only as far as it falls ([ADR-060](ADR-060-the-killed-fall.md); until 2026-12-23 it stopped following at the kill, and one shot in a leap hung in the air), and keeps it for `CORPSE_SECONDS` after the server stops showing it.
- **The box stays as the fallback.** When `runner.cmo` or the soldier's models are not found, a runner is drawn as the box of ADR-031.

## What it forecloses

- A runner's upper body cannot do one thing while its legs do another. A misprint that aims while it runs needs the soldier's kind of animator.
- The model has to face +Z after mirroring and keep its clips' names and the 0.4 seconds at which Strike lands. `RunnerRigTests` holds the file to that.

## What was checked

Twenty-one tests run against the real file with g++ 13 on Linux: the model is what its notes say, the stride, the wind-up mapping, the flinch, the fall, the lights and the pack. Nothing here has been drawn on a GPU, and `RunnerRenderer.cpp` and `WinMain.cpp` were first compiled by CI.

## What it leaves open

- Materials other than Glow are drawn as authored. The first file had one shoulder plate in the soldier's green, the player's color in this game ([ADR-025](ADR-025-combat-effects-and-sides.md)); the model's next version takes it off.
- No sound for a runner yet, as in ADR-031.
- The pose is not fitted to the ground: on a slope or the edge of a block the hands and feet stay on the plane of the feet.
