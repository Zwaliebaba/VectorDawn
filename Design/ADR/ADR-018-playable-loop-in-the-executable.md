# ADR-018 — The executable runs the fight: a fixed tick, a grabbed mouse, and soldiers as boxes

Accepted on 2026-12-21, with the code that implements it.

## Context

The server ([ADR-015](ADR-015-game-server-and-rewind.md), [ADR-017](ADR-017-server-host-and-aim.md)), the client ([ADR-016](ADR-016-client-prediction-and-view.md)) and the renderer ([ADR-012](ADR-012-renderer-shape.md)) exist and have never met. [The MVP](../03-mvp.md) is the three of them in one executable, with the latency dial switched on.

## Decision

- **`WinMain.cpp` starts a `ServerHost`, connects to it over QUIC on localhost, and puts a `DelayedTransport` of 50 milliseconds each way between the connection and the `GameClient`.** F2 switches the delay off and on, so that the difference can be felt. The client accepts the server's certificate unchecked, which [ADR-011](ADR-011-development-certificate.md) allows for this one case.
- **The client's tick is fixed at thirty a second and the frame rate is free.** Frame time is gathered and spent a tick at a time; what is left over is the part of a tick by which the picture is drawn ahead, for the player's own soldier and for the others alike. A frame longer than a tenth of a second counts as a tenth, so a breakpoint does not become a burst of ticks.
- **The view turns every frame and the fight reads it once a tick.** Yaw and pitch belong to the executable, change with each mouse movement, and are copied into the tick's input. The camera therefore turns at the frame rate while movement and shots stay at the tick rate.
- **The aim is computed at the tick**, from the camera as it stands on the predicted soldier at that tick and the others as drawn at that tick.
- **The window can grab the mouse** (`Window::SetMouseGrab`): the pointer is hidden and held inside the window, and movement is read as raw input, in the device's own counts and without the desktop's acceleration. The grab is let go when the window loses the focus and taken again when it gets it back. Mouse buttons are reported with the keys, under their virtual-key codes.
- **Controls**: the mouse to look, W A S D to move, Shift to sprint, Space to jump, Q to dash, the left button to fire, 1 and 2 for the pulse rifle and the autorifle, F11 for the window's frame, Escape to leave. They are constants in `WinMain.cpp`. *Since 2026-12-23 Escape opens a menu ([ADR-087](ADR-087-a-menu-before-leaving.md)).*
- **A soldier is drawn as its two hit boxes** until the skinned soldier is, and a fallen one is not drawn. What is seen is exactly what shots are tested against.

## What it forecloses

- Nothing that the pieces did not already. This is wiring, and each choice above is a few lines in one file.

## What it leaves open

- Everything a player needs to read the fight: a crosshair, health, a sign that a shot landed, sound. Until those arrive the only feedback is a box that disappears.
- Key bindings and mouse sensitivity as settings.
- A minimized window. The fight goes on and the client keeps playing ticks; nothing is drawn.
- What happens when the connection is lost. The executable stops with a message.
