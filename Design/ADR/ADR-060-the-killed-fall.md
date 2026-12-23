# ADR-060 — Whoever is killed in the air falls to the ground

Accepted on 2026-12-23, with the code that implements it. Stefan found it in play: "when I shoot an misprint in air, it does not drop on the ground".

## Context

`Simulation::Step` passed over everyone without plating, so a body stopped in the tick it was killed. On the ground nobody sees that. A runner killed in a leap hung where it was, and so did a soldier or the player killed in a jump or on the way off a roof. The client added to it for runners: `RunnerPack` stopped following a body at the kill ([ADR-036](ADR-036-the-runner-model.md)), and the prediction did not step a dead player ([ADR-016](ADR-016-client-prediction-and-view.md)).

## Decision

- **The server lets the dead fall.** `Game::StepFallen`, beside `StepMotion` in `GameCommon`, moves a killed body by one tick: it keeps the speed it had, gravity pulls it down, and where it lands it stays. One killed on its feet drops where it stood and does not slide. One killed in a dash in the air goes on at sprint speed, which is how a dash ends.
- **One rule for every kind of body, with the kind's own gravity.** A runner falls with the 20 m/s² of its leap, so that the arc it was on does not change at the kill, and a soldier with the world's.
- **A dead runner lies on what is under its middle.** While it runs it counts as on a box up to 0.6 m outside the faces. Dead, that would leave it hanging beside the box, so it comes down.
- **The client predicts the player's fall with the same function**, and `RunnerPack` follows a killed runner. A jump of more than 5 m in one frame is the server putting the body somewhere for a later fight, and is not followed.

Nothing changes on the wire: positions of the dead were already sent.

## What it leaves open

- A body is a point when it falls. The pose is not fitted to a wall beside it or a slope under it, so a soldier who dies close to a wall can lie partly inside it.
