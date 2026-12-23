# ADR-040 — The far land is drawn, behind reversed depth and fog that ends in the sky

Accepted on 2026-12-22, with the code that implements it. Stefan asked for it that day: "draw FarLand.cmo, with a far plane at 7 km and fog that ends in the sky's color". The art brief ([Design/Art/ArtBrief.md](../Art/ArtBrief.md), section 9) says what the model is. The fog's numbers are this change's own, picked from pictures, and are his to change.

## Context

[ADR-033](ADR-033-sculpted-ground.md) put 512 meters of sculpted land in the game. Past its edge there was sky, below the horizon too. `FarLand.cmo` is the land around it that is only looked at: rock to 2.7 km, sea to 6 km, the Canon's capital 2 km from the hub.

Three things stood in the way. The far plane was at 1 km. Depth ran from zero at a near plane of 10 cm to one at the far plane, which at 7 km leaves a 32-bit float with steps of meters in the distance, and faces flicker. And the fog was thick enough to hide the capital and did not close, so the sea would have ended in a line.

## Decision

- **`Game::MakeFarLandVertices` (GameApp, `SiteMesh`) reads `Assets/Sites/FarLand.cmo`** and turns it into the triangles the flat pipeline draws, at the origin of the world without a turn: the same reading, the same mirroring and the same colors as a building ([ADR-030](ADR-030-buildings.md)). Its Glow is a light of its own, as a tower's is. It is one draw of 20,432 triangles. It is drawn only around the sculpted land, whose edge it was built to. Without the file nothing is drawn and nothing else changes.
- **Nothing stops a shot or a foot there.** It is no part of `Game::Arena`. The field's edge keeps everyone on the 512 meters.
- **The far plane is at 7 km**, the default of `Neuron::Camera`. The far land's corners are farther than that and are in the fog long before.
- **Depth is reversed.** `Neuron::ViewProjection` gives the projection its two planes the other way round, so depth is one at the near plane and zero at the far one. The depth buffer is cleared to zero, and the flat, skinned and effect pipelines pass what is greater. The format stays `D32_FLOAT` and the near plane stays at 10 cm. A float has most of its steps near zero and a projection spends most of its range near the camera; reversed, the two even out. A test holds it: a centimeter at one meter and at fifty, ten centimeters at 500 m, a meter at 2 km and five meters at 6 km are each more than a thousand float steps apart.
- **Fog has an end.** `FlatPipeline::FrameDesc::fogEndMeters`: from half that distance the fog thickens, and at it nothing is left but the fog's color. It is set to the far plane, and the fog's color is the color the sky is cleared to, so what is farthest goes into the sky and the far plane cuts nothing that can be seen. Zero is no end, which is what the MVP's arena keeps. The flat and the skinned pixel stages do it; the value took a slot of the frame's constants that was unused.
- **The fog of the sculpted land is thinner**: 0.0005 for each meter where it was 0.0012. That is 1% at 25 meters, 7% at 150, 22% at 500 and 63% at the capital. At 0.0012 the capital was nine tenths fog. The MVP's arena keeps its own fog.

## What it forecloses

- A second convention for depth. Anything that reads or writes depth from now on, a shadow map or a decal or a depth prepass, is written for one at the near plane.
- A stencil. The format has none; it had none before.

## What it leaves open

- **A sky.** The sky is one color. "The sky's color at the horizon" is that color until there is a sky with a horizon in it, and then the fog takes its color from there.
- **Fog on effects.** A bolt or a flash is dimmed by the plain fog and knows nothing of its end. No effect is seen from kilometers.
- **The capital's color by holder.** Its Glow is the Canon's green in the file, like every glow ([ADR-030](ADR-030-buildings.md)).
- **Keeping the two files together.** The far land is built to the ground's edge. A test fails when the deployed `FarLand.cmo` and `Landscape.ground` do not meet, which is all that guards it.
- **Culling.** The far land is drawn whole every frame. Stefan found the frame rate of the land without it "perfect"; with it has not been timed.

## What was and was not checked

Checked in the cloud, with g++ 13 and sanitizers against a stand-in for the test framework:

- `CameraTests.cpp`: depth is one at the near plane and zero at the far one, and the precision test above.
- `SiteMeshTests.cpp`: the far land is read, has no vertex over the walked ground or past six kilometers, meets the ground's edge within 2 cm at every edge vertex, and is nothing without its file.
- The order guide's tests pass unchanged: it reads how far ahead a point is and not its depth.
- The four changed shader stages compile under DXC.
- Pictures from a rasterizer that is not in the repository, at four fog settings, are what the 0.0005 was picked from.

Not checked:

- Nothing was drawn by a GPU before CI, and CI draws nothing. A mistake in the reversal shows as a world drawn inside out or not at all, at the first run.
- Whether enemies at fighting distance and the order marker read as before. The fog between the player and both is thinner than it was, so they should read better; it has not been seen.

## Amended on 2026-12-22: thinner fog, and lights fade less

The picture was held against [the concept](../Art/EnvironmentConcept01.png), where the far mountains keep their light and shade.

- **The fog of the sculpted land is 0.0003 for each meter**, where it was 0.0005. That is 1% at 25 meters, 4% at 150, 14% at 500 and 45% at the capital. The MVP's arena keeps its own.
- **A light is fogged as if it stood half as far away**: `LIGHT_FOG_SHARE` in `FlatPS.hlsl`, for faces that are a light of their own. The green of the capital is 26% fog. The closing of the fog at the end of sight holds for lights as for everything else, so nothing shows at the far plane.
- **Lights of soldiers are left as they were.** They are never far enough away for it to show.

Checked on pictures drawn on the CPU with the shaders' formulas, and not in the running game.
