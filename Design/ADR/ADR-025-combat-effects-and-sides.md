# ADR-025 — The fight's lights are flown on the client, and a soldier is colored by its side

Accepted on 2026-12-22, with the code that implements it. [ADR-027](ADR-027-effect-textures.md) adds textures to the pipeline: a vertex is 40 bytes since, and the flash and the impacts described here are what is drawn when the textures are not found.

## Context

[The MVP](../03-mvp.md) has a pulse rifle whose bolts fly at 120 meters a second so that they can be seen and stepped out of the way of, and until now nothing drew one. Nothing drew a muzzle flash, an impact or a dash either, and the player's soldier and the soldiers it fights are one model in one set of colors.

Two things the earlier decisions fix. [ADR-012](ADR-012-renderer-shape.md) has one pipeline per look and no textures. And a bolt in flight is not on the wire ([ADR-009](ADR-009-transport-seam-and-wire-protocol.md), `Game::CombatEvent`): the server says that a weapon fired, from where and which way, and later that something was hit.

The rule the fight turns on is that bolts break shields and slugs break plating, so which layer a hit landed on is worth showing at the target, as the HUD ([ADR-022](ADR-022-hud-overlay.md)) and the sounds ([ADR-021](ADR-021-sound.md)) show it at the player.

## Decision

**The engine**

- **`Neuron::EffectPipeline` in `NeuronClient` is the look of things that are light and not matter.** Triangles placed in the world, each corner a position and a light (`Neuron::EffectVertex`, 28 bytes). It has its own pair of shaders, `EffectVS` and `EffectPS`, and bends neither of the other two world pipelines.
- **A light is red, green and blue in linear light, and a cover.** The blend dims what is behind a triangle by its cover and then adds its light. With no cover a triangle is a glow; with full cover it keeps its own color against a bright sky, which a light that is only added cannot do: a red bolt added to this sky is pale pink. Light may be brighter than white.
- **Depth is tested and not written, and nothing is culled.** Light is hidden by what is solid and hides nothing by depth, so it is drawn after everything solid and before the overlay. Effects are not sorted among themselves; they are small and mostly glow.
- **Fog takes light and cover away and adds none.** The pipeline reads the camera's matrix, its position and the fog's density from the flat pipeline's `FrameDesc`, and nothing else of it: an effect is not lit by the sun.
- **One draw a frame, of at most 18,000 vertices**, copied into a buffer the CPU writes, one slot for each frame in flight: 504,000 bytes a slot. Vertices past the limit are not drawn.
- **`Neuron::SkinnedPipeline::Draw` takes the materials to draw a mesh's parts with**, one for each part, or none for the mesh's own. The mesh on the GPU is shared; what differs between two soldiers is twelve floats a part.
- Neither knows what it draws. The pipeline is not a bolt and the materials are not a side (R9).

**The game: the lights**

- **`Game::CombatEffects` in `GameApp` holds every light of the fight and makes triangles of them.** It touches no Direct3D type, so all of it is unit tested. It is fed what the client already has: the step's `CombatEvent`s once a step, and the soldiers drawn once a frame.
- **The shapes are solids and crossed sheets made in code** (`Game::AppendSpindle`, `AppendBeam`, `AppendRing`), not sheets turned to the camera. Making them needs no camera, and a spindle flying straight at the eye still shows its width, which is the view a bolt has to be dodged from.
- **A bolt is flown on the client from the event that says it was fired**: along the same line, at the weapon's speed, to where the arena or the weapon's reach ends it. The client holds the same arena as the server ([ADR-008](ADR-008-computed-terrain.md)), so where a bolt ends on ground or cover is known without being told, and is marked with sparks.
- **A hit ends a bolt.** The server does not say which one, so it is the bolt of that shooter that has flown about as far, by the clock the events arrive on, as the hit is from where the bolt started, within 8 meters. A pulse rifle's bolts are 20 meters apart, so the next one is not mistaken for it.
- **A bolt is drawn leaving the muzzle and is on the server's line 8 meters out.** The server's shot starts at the chest (`Game::ShotOriginAt`); a bolt that appeared there would come out of the soldier's breastplate.
- **A bolt somebody else fired is drawn ahead by the round trip.** The player's own soldier is played ahead of the server by a round trip ([ADR-016](ADR-016-client-prediction-and-view.md)), so a bolt drawn where the event's arrival puts it reaches the player on screen that much after the server has already decided whether it hit: at 50 milliseconds each way, 12 meters late. The caller passes the lead; such a bolt starts at the muzzle, flies at twice its speed until it has made the lead up, and from then on is seen to arrive when the server will have it arrive. No lead is believed past a quarter of a second.
- **A bolt drawn ahead ends on a soldier as drawn**, because the server's word on it comes after it has arrived. It is then no longer drawn, and is kept until that word could no longer come. A bolt on the events' clock, which is every bolt of the player's own, ends on the server's word and on nothing else: the soldiers it flies at are drawn a little in the past, and whether it hit is the server's to say.
- **A slug is a tracer**: a thin streak from the muzzle to where the slug stopped, for 70 milliseconds. A hit among the same step's events is where it stopped; otherwise the arena or the weapon's reach is.
- **A muzzle flash** is five short spindles at the muzzle for 60 milliseconds.
- **An impact shows the layer it landed on.** A ring that spreads in the shield's cyan for a hit on a shield, sparks of hot metal thrown back for a hit on plating, a wide ring and shards when the shield goes. The event does not say which layer, so the effects remember, for each soldier drawn: a shield is up until the server says it broke or it is seen empty, and down until it is seen to refill. A soldier is drawn a little in the past and may still show points after its shield broke; the server's word wins.
- **A dash** leaves a ring where it starts, facing along it, and a streak behind the soldier that fades over 0.3 seconds.
- **A death has no light.** The body says it ([ADR-020](ADR-020-soldier-animation.md)).
- **The colors are the concept art's** ([`EnvironmentConcept01.png`](../Art/EnvironmentConcept01.png)). The player's bolts, sparks and dash are the lime green its side glows in, and everyone else's are the red of the towers on the far hill, so a bolt says at a glance whether it is one to get out of the way of. A shield answers in the cyan of the hologram and plating in the amber of the ground lamps, whoever's they are.
- Vertices, counted from the code: a bolt is 48, a muzzle flash 120, a tracer 12, a hit on a shield 72, a hit on plating 144, a shield breaking 264, a bolt ending on cover 96, a piece of dash streak 12 and its ring 72. Bolts are built first, so they are the last to be lost when a frame holds more than the pipeline takes.
- No more than 256 bolts, 64 tracers, 64 flashes, 128 impacts and 256 pieces of streak are kept; one more takes the place of the oldest.
- Sizes, colors, brightness and times are constants in `CombatEffects.h` and `CombatEffects.cpp`, to be tuned by eye. A bolt is drawn 2.4 meters long and 0.3 across at its head, far larger than the line the server tests.

**The game: the sides**

- **A soldier is colored by its side** (`Game::SoldierSide`, `Game::TintsOf`, `Game::TintedMaterials`). The model is authored in the player's green, which is the concept art's, so the player's own soldier is drawn as it is. The model's notes say to tint the material named Glow for ownership, and the lights a hostile soldier and its rifle wear take the red of its side's bolts.
- **A hostile soldier's armor is recolored too**, from green to red. The Glow parts are a few centimeters across; at forty meters the armor is what is seen, and "which of these is me" should not depend on reading a strip of light.
- `Game::SoldierRenderer::Draw` is told which soldier is the player's own. Not told, it draws everyone as authored.
- The model files are untouched. A tint names a material, and a test holds the names against the real files.

## What it forecloses

- Textured effects: smoke, a soft-edged glow, a sprite. Everything is hard-edged triangles, as everything else is. *Lifted by [ADR-027](ADR-027-effect-textures.md): a flash, sparks, a hit on a shield and a glow may show a texture.*
- Effects that hide each other correctly. With cover and no sorting, a light behind another light may be drawn over it.
- More than one effect draw a frame. A second user of the pipeline adds its triangles to the same list.
- A third side. `SoldierSide` is the player's and everyone else's; teams are a decision of their own.

## What it leaves open

- **Bolts on the wire.** The client's bolt is a picture of the server's, made from the same numbers. If the two ever have to agree exactly, the bolt, or at least which bolt a hit ended, has to be sent.
- **The player's own shots are drawn when the server confirms them**, a round trip after the trigger. Drawing them at once, from the predicted shot, is client-side prediction of firing, which ADR-016 leaves out.
- **The lead needs a number from `Game::GameClient`**: how far the player's own soldier is ahead of the newest snapshot. Until the client gives one, the caller passes zero and every bolt is on the events' clock.
- **A bolt on the events' clock may be seen to pass through a soldier**, when the server says it missed someone who is drawn where they were a moment ago.
- A light that lights what is near it. A flash does not brighten the rifle, and a bolt does not light the ground.
- A second weapon model, footsteps and dust, and anything for a jump.

## What was and was not checked

Checked without a GPU: the shapes, the effects and the tints, by 40 unit tests, run on Linux under g++ 13 with the address and undefined-behavior sanitizers before the Windows build. A picture was made on the CPU from the real triangles, with boxes standing in for soldiers, to see that the pieces are the right size and the right way round. The two shaders compile without warnings under the DirectX Shader Compiler for shader model 6.0 on Linux, which is not the `fxc` at 5.1 that the build uses.

Not checked: `EffectPipeline` and its shaders have not drawn a frame, and nothing calls any of this from the executable yet. Whether a bolt can in fact be dodged by eye, and every color, size and time, is for a person at the keyboard to say.
