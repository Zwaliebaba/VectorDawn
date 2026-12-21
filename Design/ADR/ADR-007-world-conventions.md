# ADR-007 — World conventions and layer namespaces

Accepted on 2026-12-21, with the first simulation code.

## Context

The first types that hold a position had to pick a coordinate system, and the first types of all had to pick the two namespaces that R9 asks for and [ADR-002](ADR-002-project-layout.md) left open. The soldier and rifle under `Design/Art/Model` are authored right-handed and ship a conversion to left-handed that keeps the soldier facing +Z.

## Decision

- **The world is left-handed: +X right, +Y up, +Z forward, in meters.** This is Direct3D's and DirectXMath's default, so the renderer needs no flipped matrices or winding. The models are converted once at load with `cmo::ConvertHandedness(mesh, cmo::MirrorAxis::X)`.
- **A yaw of zero faces +Z and a positive yaw turns right, toward +X. A positive pitch looks up.** Angles are radians.
- **A character's position is the point between its feet.**
- **Engine code is `namespace Neuron`; game code is `namespace Game`.** Test suites stay `namespace <Project>Tests`.
- **Positions and velocities are `float`.** Timers that decide an outcome count ticks as integers. No deterministic core is declared (R16): the client predicts with the same compiled `Game::StepMotion` the server runs, and the server's answer wins wherever they differ.

## What it forecloses

- A right-handed world, unless every position on the wire and in the simulation is converted.
- Lockstep or replay from inputs alone. Either needs the deterministic core that R16 describes, and an ADR of its own.

## What it leaves open

Whether the server and a client built for a different architecture agree closely enough for prediction to stay quiet. In the MVP they are one executable, so the question cannot arise yet.
