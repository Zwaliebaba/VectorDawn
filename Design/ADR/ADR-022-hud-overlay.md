# ADR-022 — The HUD is flat triangles over the picture, without text

Accepted on 2026-12-21, with the code that implements it.

## Context

[The MVP](../03-mvp.md) asks for a minimal HUD. [ADR-012](ADR-012-renderer-shape.md) has one pipeline per look, no textures, and no text: "Text, and so any HUD that needs it" is among the things it does not have. A gunfight needs to show where the shot goes, whether it landed, and how close the player is to dying, and none of those needs a letter.

The rule the fight turns on is that bolts break shields and slugs break plating, so the moment a target's shield goes is the moment to change weapons. The HUD is one of the two places that can say so; the other is sound ([ADR-021](ADR-021-sound.md)).

## Decision

**The engine**

- **`Neuron::OverlayPipeline` in `NeuronClient` is the look of what lies over the picture**: triangles in the picture's own pixels, counted from the top left corner, blended over the frame by their alpha. No depth test, no depth write, no culling, no light and no texture. It has its own pair of shaders, `OverlayVS` and `OverlayPS`, and does not bend the flat pipeline.
- A vertex is `Neuron::OverlayVertex`: a position in pixels and an sRGB color with alpha, twelve bytes. Colors are made linear in the shader and blended in linear light, as everything else is.
- **One draw a frame, of at most 6,144 vertices**, copied into a buffer the CPU writes, one slot for each frame in flight. It is drawn after everything it lies over, into the same back buffer, in the same pass.
- The pipeline knows nothing of what it draws. It is not a HUD (R9).

**The game**

- **`Game::Hud` in `GameApp` holds what the HUD shows and makes triangles of it.** It touches no Direct3D type, so all of it is unit tested. It is stepped once for each step of the client with the player's `Vitals`, the step's `CombatEvent`s and the weapon in hand, and builds its triangles once a frame for the size the picture has.
- **What it shows:**
  - A crosshair at the middle of the picture, with a dark outline so that it reads against sky and ground alike. Its shape says which rifle is in hand: tight with a dot for the pulse rifle, open for the autorifle.
  - A mark around the crosshair when a shot of the player's lands, fading over a fifth of a second. It is white for a hit, yellow for a hit to the head, light blue when the target's shield went with it, and red and larger for a kill, which stays half a second. One shot that does several of these is marked as the most of them.
  - The player's shield and plating as two bars at the bottom, in the middle, shield above. The shield bar's back flashes red for half a second when the shield breaks.
  - A dead player has no crosshair. The bars stay, empty.
  - **How the fight stands, as rows of marks at the top** (added 2026-12-22, when the server began to send it): the wave as a tally in the middle, a block for every five and a bar for each of the rest; below it one mark for each soldier of the wave still standing, up to 24; and at the right the player's deaths as a tally of crosses. A tally shows at most 49. `Hud::SetStanding` takes `GameClient::FightStanding()` once a step. *Gone since 2026-12-23, with the waves ([ADR-057](ADR-057-the-land-is-the-only-ground.md)).*
- Sizes are set for a picture 1,080 pixels high and scale with the picture's height, down to half.
- The busiest HUD is 510 vertices, counted from the code: both bars, the flash, the crosshair with its dot, a mark, and the three rows at their fullest.
- A full bar is the light frame's shield and plating, because the MVP has no other frame.
- Colors, sizes and times are constants in `Hud.h` and `Hud.cpp`, to be tuned by eye.

## What it forecloses

- Text, still. A number, a name or a message on the HUD is a decision of its own, and brings a font with it.
- More than one overlay draw a frame. A second user of the pipeline adds its triangles to the same list.

## What it leaves open

- **An upright picture with the fullest tallies.** The wave's row and the deaths' row share a height and meet when the picture is higher than it is wide and both tallies are near 49. *No longer so: the rows are gone.*
- **The dash's energy.** The client has it, predicted, in `MotionState::energyPoints`, and the HUD does not show it. The MVP's list was crosshair, bars and hit marker.
- **Where a hit on the player came from.** The event carries the shot's direction; nothing draws it.
- Smoothing of the bars. They show the newest snapshot's values, which ADR-016 leaves unpredicted.
- Antialiasing. The mark's diagonal strokes are stair-stepped, as ADR-012 says everything is.
