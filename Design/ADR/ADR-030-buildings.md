# ADR-030 — A building is a stack of boxes to the server and a baked model to the client

Accepted on 2026-12-22, with the code that implements it. Stefan modeled the pieces, put them in `VectorDawn/Assets/Sites` and asked for them in the game the same day.

## Context

[Design/04-first-outing.md](../04-first-outing.md), section 5, says what stands on the land: a site is a kit of pieces, turned by quarter turns so that every box stays on the axes and "the collision the MVP has is enough". The pieces now exist as models: a low wall, a high block, a guard hut, a light tower, a relay house, a depot hall, a fabricator, a case and two emblems. Their sizes, and the blocks of each that stop people and shots, are in [`Design/Art/Landscape/tools/pieces.py`](../Art/Landscape/tools/pieces.py), which the export from Blender checks a model against. The three kits are in the same file.

The game had one kind of thing standing on the ground: a `Game::Box` in `Game::Arena`, drawn as an orange box. The flat pipeline ([ADR-012](ADR-012-renderer-shape.md)) draws a list of triangles that each carry a color, and has no material.

This is the first half of the ground step of the build order, pulled ahead of the runner test's verdict because the models were there. The sculpted landscape is the other half and is not in this decision.

## Decision

**What both sides share (GameCommon)**

- **`Game::SitePieceKind` names the pieces, and the name of a kind is the name of its file.** `Game::SolidsOf` gives the blocks of a kind: the same numbers as `pieces.py`, in the world's axes. A building is two or three blocks, because it leans in above 2.5 meters; a case and an emblem have none.
- **`Game::SitePlacement` is a piece standing somewhere**: a kind, a place, the height its origin is at, and quarter turns to the right. `Game::WorldOf` is the one transform from a piece to the world, and `Game::AppendSolids` puts the blocks through it. A block that stands on the ground reaches half a meter into it, as every model does.
- **`Game::Arena` takes pieces next to its boxes** and adds their blocks to its cover, so movement, shots, sound and the camera meet a building with no code of their own. `LooseCover` is the boxes that belong to no piece, and `Pieces` is what the client draws models for. *`LooseCover` is gone since 2026-12-23: every box now belongs to a piece ([ADR-057](ADR-057-the-land-is-the-only-ground.md)).*
- **`Game::PlaceKit` stands a kit on a level pad**: its pieces, the case at its place, and an emblem on each side of every tower's foot. All three kits are in `SiteKit.cpp`.
- **The MVP's arena has one outpost**, 86 meters north of where the player starts, straight ahead and clear of every box. The computed ground ([ADR-008](ADR-008-computed-terrain.md)) is made level for 20 meters around its middle and eased back to its own height over the next 12. Nothing else about that arena changes: the sixteen boxes stand where they stood. *That arena is gone ([ADR-057](ADR-057-the-land-is-the-only-ground.md)).*

**What the client draws (GameApp, NeuronClient)**

- **`Game::SiteModels` reads each piece from `Assets/Sites`** with the reader of [ADR-019](ADR-019-skinned-meshes.md) and mirrors it into the left-handed world as the soldier is mirrored.
- **`Game::MakeSiteVertices` bakes every placed piece into one list of triangles in the world's space**, once at start, drawn as one `Neuron::Mesh` with the flat pipeline. A vertex takes its normal from the file and the diffuse color of its material. The outpost is about 4,000 triangles.
- **A material that glows is drawn as its glow and lit by nothing.** The top byte of a vertex color, which was always 255, now says how much of the color the scene lights; `Neuron::PackLight` makes one of zero. That is one line in `FlatPS.hlsl`. A lamp is then as bright in shade as in sun, which is all "a light" can mean in a renderer without bloom.
- **A piece whose model is not there is drawn as its blocks**, in the orange of the old boxes. The fight is never against something unseen, and a missing file shows.

## What it changes in earlier decisions

- ADR-012's vertex: the alpha of `colorSrgb` has a meaning. Everything that existed keeps 255 and is drawn as it was.
- ADR-008's ground is still computed, with a pad cut into it.

## What it forecloses

- A piece at any angle but a quarter turn, and a block that is not a box. A ramp, a round tower or a leaning wall that stops shots where it is drawn would need another shape in `Arena`.
- A highlight on a building. The models carry a specular color and power, and the flat pipeline ignores both.
- Moving or changing a piece while the game runs. The triangles are baked once.

## What it leaves open

- **Who holds a site.** The models' glow is the Canon's green and the emblem hung on the tower is the Canon's. The art brief has the game tint Glow by faction and hang `EmblemBroken` for the Apocrypha. Baking makes that a choice of color at bake time, and a re-bake when a site changes hands. Nothing holds the outpost yet.
- **Mirrored kits**, and picking and turning a kit from a seed. `PlaceKit` stands a kit as it is drawn in the plan.
- **Cover marks.** The outing's spec has each low wall name the places behind it for a garrison. No garrison exists; the soldiers of the waves find their way around the outpost by going around what hides their target.
- **The hub's pieces, the backdrop and the fabricator in the wild.** `Backdrop.cmo` is in `Assets/Sites` and is not drawn: it is made for the 512-meter landscape. The fabricator has its blocks and its model here and stands in no kit.
- **Roofs.** The brief says every roof up to six meters can be stood on. A character can stand on any block it reaches the top of, and nothing reaches a roof yet.
- **Culling.** Everything is one draw whether it is in view or not, which is right for 4,000 triangles and wrong for a landscape of sites.

## What was and was not checked

Checked without a GPU, under g++ 13 with the address and undefined-behavior sanitizers: that a turned piece's blocks stay on the axes; that the kits fit their pads and leave 2.5 meters between pieces, as `kits.py` checks; that every one of the ten models loads, fills its lowest block to within 15 centimeters on every side and does not reach past it; that the fabricator's stack is on the same side in the model as in its blocks; and that every triangle of every model, at every turn, is wound the way its normal faces. A picture of the outpost was drawn by a throwaway rasterizer from the game's own triangles and lighting formula.

Soldiers were measured against a player standing still at eight places in and around the outpost, 24 soldiers at each, arriving from every side at 45 meters. Every one came to see the player, the slowest after ten seconds.

Not checked: anything on a GPU. The shader line compiles under the DirectX Shader Compiler, which is not the `fxc` the build uses.
