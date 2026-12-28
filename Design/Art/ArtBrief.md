# Art brief for the first outing

Everything that has to be modeled for [the first outing](../04-first-outing.md): what each piece is, how it looks, its exact size, its materials, its clips and how it is exported. **The [style guide](Style/README.md) is leading.** *Decided.* It says how everything looks, and this brief applies it to each piece. Where the two differ, the guide is right and this brief is wrong.

**Decided** are Blender, the concept's faceted look, misprints that look like failed prints, a terminal in the hub, and the solo slice this belongs to. **Every size, name, layout, color value and budget below is Proposed.** The sizes are the part to challenge before modeling starts, because the game collides with them. Changing a shape later costs nothing; changing a size moves the fight.

## 1. The short answer

**There are two kinds of Blender file.**

- **One landscape scene.** It holds the ground and named markers, and nothing else. No buildings are modeled in it.
- **One file for each piece:** a building, a wall, the terminal, a weapon, a creature. The game places them at the markers. The same wall stands in all three kinds of site, and sites move between sessions, so a building that was sculpted into the ground could not.

| # | Piece | Kind | How often it is used | Needed at build step |
|---|---|---|---|---|
| 1 | Landscape | Ground and markers | 1 | 2 |
| 2 | LowWall | Site | 4 or 5 per site | 2 |
| 3 | HighBlock | Site | 1 or 2 per site | 2 |
| 4 | GuardHut | Site | Up to 2 per site | 2 |
| 5 | LightTower | Site | 1 per site | 2 |
| 6 | RelayHouse | Site | Relay sites | 3 |
| 7 | DepotHall | Site | Depot sites | 3 |
| 8 | Fabricator | Wilderness | 3 | 3 |
| 9 | Case | Prop | 1 | 3 |
| 10 | Terminal | Hub | 1 | 3 |
| 11 | PrintHall | Hub | 1 | 3 |
| 12 | Workshop | Hub | 1 | 3 |
| 13 | Pylon | Hub | 2 | 3 |
| 14 | Plaza | Hub | 1 | 3 |
| 15 | Lamp | Hub and sites | About 25 | 3 |
| 16 | Marksman rifle | Weapon | Each marksman | 4 |
| 17 | Runner | Creature, rigged | Up to 5 | 5 |
| 18 | Emblem, EmblemBroken | Site | 4 on each tower | 3 |
| 19 | FarLand | Scenery | 1 | *Made* |
| 24 | River | Scenery | 1 | *Made.* |
| 28 | FallRock | Scenery | 1 | *Made.* |
| 23 | Capital | Scenery, part of FarLand | 1 | *Made* |
| 25 | Trees, twelve models | Scenery | Hundreds of copies | *Made.* The game draws them all, the two simple ones in the far woods |
| 26 | GrassA, GrassB | Scenery | Many copies | *Made.* |
| 20 | Citizens | People, rigged | A crowd, from 8 models | Not tied to a step |
| 21 | JumpGate, JumpField | Held places | 1 at each | In the hub and on both islands since 2026-12-24 ([ADR-094](../ADR/ADR-094-the-printer-island.md)) |
| 27 | Generator, GeneratorCore | An island | 3 | *Made.* The core is there while the generator runs ([ADR-096](../ADR/ADR-096-the-gate-island.md)) |
| 22 | SignOrders, SignMarket, SignWorks | On a Terminal | 1 on each | SignOrders 3, the others not in this outing |

The build steps are those of the design, section 8. Step 1 needs no art. **Pieces 2 to 16, 18 and 21 to 23 are modeled,** by [make_pieces.py](Blender/make_pieces.py), and piece 19 is built by [build_landscape.py](Blender/build_landscape.py). They lie as `.blend` and `.cmo` in [Site](Site), [Hub](Hub) and [Model](Model). They are a first version to work on by hand. The runner (17) did not wait for its test, *Decided*, and is made in code too, by [runner.py](Model/tools/runner.py): [runner.cmo](Model/runner.cmo), [preview](Model/runner_preview.png). If that test changes how it moves, its clips change with it. The citizens (20) are described in section 13 and made by [citizens.py](Model/tools/citizens.py).

![The pieces of the sites](Site/preview.png)

![The hub](Hub/preview.png)

![A jump gate that is on and one that is off, and the terminal with its three signs](Hub/gate_preview.png)

![The fronts of the pieces, with the soldier for scale](Landscape/sizes.png)

The drawing fixes sizes and large shapes. The detail is yours.

## 2. Style

The guide has the rules. These are the ones that decide most about these pieces:

- **Large flat planes with hard edges.** Every big edge has one flat 45 degree chamfer of 5 to 10 cm. Round things are prisms of 8 to 16 sides.
- **Walls lean 8 to 15 degrees above 2.5 m, and roofs step.** Section 3 has what the game needs from that.
- **Dark mass, lit edge.** At least half of every face stays empty. About 70% of the outline is one mass, 25% secondary blocks and 5% small parts.
- **Glow is a line and shows who holds the place.** It covers at most 5% of what is seen of a landmark, 1 to 3% of any other building, and 5% of a prop in one place. In the hub it is twice that: 10% of PrintHall and 6% of Workshop.
- **Lamp is a block and shows people and work.** It is a solid rectangle that ends below 4 m, and never a line. The chimney rims are the one exception.
- **A strip of light is at least 10 cm high** on a building, which reads from 50 m. The game has no antialiasing, so a thinner one breaks up.
- **Doors, windows and light sit 0.3 m deep in a frame.** The frame around a strip is wide enough for the strip to be seen from the side. A door is about 3.4 m high with amber inside. Windows are bands of 2 to 6 equal panes of 0.6 to 1.2 m.
- **Nothing smaller than 5 cm on a building.** The camera is several meters away. On weapons and the terminal the limit is 1 cm.
- **No textures and no painted shade.** Color comes from the material alone, and detail is geometry: recessed panels, ribs, bolts as small octagons.
- **Printed, not built.** No bricks, planks, rust or dirt. The Fabricator and the runner are errors, and every error is cut clean.

### Materials

Use these names exactly, on every model. The colors are sRGB hex values, as typed into Blender's hex field. They are the palette of the style guide, and the game reads them from the file.

| Material | Base color | Emission | For |
|---|---|---|---|
| Slab | `#4A5560` | | Walls, the main color |
| SlabLight | `#758187` | | Chamfers, roofs, buttress faces |
| SlabDeep | `#2B343E` | | Recesses, plinths, machinery, masts |
| Pavement | `#3A4759` | | The plaza |
| Glow | `#6ED914` | `#8CFF1F` | **Whatever shows a side.** The game tints it in the color of the faction that holds the piece, the same for every player: green for the Canon, red for the Apocrypha, white for misprints. *Decided* for the two factions |
| Lamp | `#F0B040` | `#F0B040` | Amber: ground lamps, windows, the inside of a doorway. Never tinted |
| Archive | `#46C8FF` | `#46C8FF` | Cyan: the field in an open jump gate. Never tinted, and never on an edge or in a window |
| Screen | `#2B343E` | `#483513` | The terminal's screen, a dim amber on which the game draws |
| Rock | `#8F8C88` | | The far land |
| Sea | `#3E5568` | | The sea, one flat tone |
| Bark | `#5E5A58` | | Trunks and branches |
| LeafLight, Leaf, LeafDeep | `#86A79A`, `#658A80`, `#4B6E68` | | The top, the rim and the underside of a slice of a crown |

**How many a piece may use:** a building 5 (*Decided*), and the tower, cover, pylon and props 3.

Glow is the soldier's own material with its own values. Model it in green, and look at it in red and violet as well. A piece that has no side has no Glow.

## 3. Rules for every piece

**Scale and axes in Blender.** Metric, 1 unit is 1 meter, scale applied. +Z is up and **the front looks along -Y**, which is Blender's front view. The export turns that into the file's axes, +Y up and front along +Z, as in the [soldier's notes](Model/README.md).

**Origin.** The middle of the footprint, at ground level. For anything that stands on the ground the walls continue 0.5 m below the origin, so that no corner floats on uneven ground. Heights below are counted from the origin.

**The solid size is exact.** Where a part leans, the solid is as wide as the part halfway up. The sizes the exporter checks are in [pieces.py](Landscape/tools/pieces.py), and changing a number there is enough. The game stops people and shots with upright blocks that never turn at an angle, and the model has to fill them. If it does not, shots stop in the air or go through a wall.

- **Up to 2.5 m high, every outer face is vertical and within 5 cm of the solid size.** Bumps outside it are at most 10 cm. A recess is 0.3 m deep and no deeper, because a shot into it stops at the frame. The Fabricator's mouth and the gate of PrintHall are the exceptions.
- **Above 2.5 m, walls lean inward by 8 to 15 degrees.** The piece then has a second, narrower solid.
- **A roof that can be stood on is flat** and at exactly the given height. That is every roof up to 6 m, because the jump jet reaches them. Nothing stands on such a roof except where a piece says so.
- **Doors are closed.** No building has an inside. A doorway is a recess that ends in an amber or a closed panel.
- **A quarter turn and a mirror image have to look right,** because sites are turned and mirrored. So no letters or numbers, and nothing that is wrong when flipped. All four sides are seen, and so is the roof.

**Mesh.** As many objects as is handy, and with modifiers: the export applies and joins them. Normals face out. Shade flat. Only the runner and the citizens are shaded smooth, with sharp edges at 32 degrees as on the soldier. No loose or hidden faces, and no underside.

**Budgets.** In triangles, as a ceiling, from the style guide. They are guesses until a full scene has been timed. The hard limit is 65,535 vertices to a file, and with flat shading every triangle has three of its own.

## 4. The landscape

**The land is drawn as lines, and a script builds it.** *Decided.* [Layout.blend](Landscape/Layout.blend) holds the lines and is the source. [build_landscape.py](Blender/build_landscape.py) makes four things from it: the ground of 512 by 512 meters that is walked on, the water on it, the far land around it (section 9), and `Landscape.blend`, where the ground can be corrected by sculpting. [How to work with it](Blender/README.md).

![Six views at eye level, a mock-up and not the game](Landscape/views.jpg)

| In Layout.blend | What it is |
|---|---|
| `Ridge.*` | The line of a crest. The height of each point is the height of the crest above the ground around it |
| `Path.*` | The middle of a path. It has to touch the hub or a pad |
| `Coast` | Land to the east of it, sea to the west |
| `River` | The middle of the river, from the fall down. The radius of a point is half the width of the bed there, and the line is drawn that wide |
| `Bluff.*` | The brink of a cliff. The height of each point is the height of the brink above the land before it. The land behind it, seen from the hub, is lifted, stays level for `depth_meters` and is gone at twice that |
| `Fall.*` | A waterfall on the nearest bluff. Its size is half its width |
| `Peak.*` | A far mountain: a circle at the height of its top, as wide as its foot. `flat_top_meters` cuts it off level |
| `Hub`, `Pad.*`, `Nest.*`, `Fabricator.*` | The markers below. The height of a pad is its lift. A nest is a site around an abandoned fabricator, with misprints and no holder ([ADR-092](../ADR/ADR-092-sites-nests-and-woods-on-the-wide-land.md)) |
| `Printer.*` or `Station.*`, `Gate.*`, `Feed.*`, `Generator.*` | An island in the sea around a printer or a station of soldiers: the script raises it. The gate, the feeds and the generators belong to the printer or station nearest to them, and each needs one gate ([ADR-094](../ADR/ADR-094-the-printer-island.md), [ADR-096](../ADR/ADR-096-the-gate-island.md)) |
| `Capital` | Where the Canon's capital stands |

**The ground is a grid of exactly 257 by 257 vertices, 2 m apart,** centered on the origin, from -256 to +256 in X and Y. +Y is north, which is +Z in the game, and +X is east. One triangle pair for each square of 2 m, so a ridge or a path narrower than about 6 m cannot be formed.

- **Correct it in Landscape.blend, and only up and down.** In Sculpt Mode X and Y are locked. No dynamic topology, no remesh, no added or deleted vertices, no overhangs and no caves. The object is called `Ground`. The script keeps the corrections when it builds the land again.
- **Heights stay between -10 and +120 m.**
- **Shade flat.** Slightly uneven heights make the facets read. A perfectly smooth slope looks poured.
- **Do not paint it.** The game colors it ([ADR-046](../ADR/ADR-046-rock-and-who-holds-a-site.md)): cool rock `#8F8C88`, level or steep, as the far land has it.

| Part | Where and how big | Why |
|---|---|---|
| Hub | Middle at (0, -185). Flat within 5 cm to a radius of 34 m, then 16 m of gentle slope | The plaza lies on it |
| Pads, eight | At the points below. Flat within 10 cm to a radius of 22 to 26 m, then 16 m of slope | Any site has to fit on any pad |
| Paths | About 10 m wide, below 20 degrees, from the hub to every pad | Soldiers and the case carrier walk here |
| Open ground | Rolling, 2 to 4 m from hollow to crest, below 30 degrees | Hides a crouch, not a standing soldier |
| Ridges | 11 to 19 m high, 40 to 52 m wide at the foot, steeper than 45 degrees | They stop people and hide one approach from the other |
| Edge | A steep bank, 5.4 m high, between 988 and 992 m from the middle, where the land does not end in the sea ([ADR-082](../ADR/ADR-082-the-walked-land-reaches-a-kilometer.md)). Until 2026-12-23 it stood between 244 and 248 m, and 2.6 m high in the west | The end of the land. It stops people, and the view goes over it to the sea and the mountains. *Decided.* In the west the ground lies lower and the bank is lower, because the sea is below eye level |

**The river** comes down a fall of about 28 m on the northern edge into a pool 49 m wide, runs 150 m west and ends in a lagoon behind the western bank. It is 435 m on foot from the hub, crosses no path, and leaves every way to a pad as long as it was. The water never climbs and is 0.35 m deep. The cliff cannot be walked up, and its ends turn to the edge so that nobody gets onto it from the side.

**`FallRock` is the rock the near fall comes down between:** dark columns, their ledges, and boulders in the pool and the river, up to 6,000 triangles of the materials DarkRock and WetRock. `build_landscape.py` makes it, with the solids that stop people and shots, from the tables above `make_fall_rock` ([ADR-105](../ADR/ADR-105-the-falls-are-triangles-that-fall.md)). The parts the fall comes down in are in a table there too.

**`River` is one model of the water,** up to 2,000 triangles and two materials: River and RiverLight. It is for `Layout.blend` and the pictures. The game draws facets of its own, with the flow that the build works out ([ADR-106](../ADR/ADR-106-the-river-runs-through-its-facets.md)).

**Stay out of the range from 35 to 45 degrees.** Up to 40 a soldier can walk and beyond it not, so a slope in between looks climbable and is not. 40 degrees is a rise of 1.7 m from one vertex to the next.

| Marker (an Empty) | X, Y | Lift above the ground around it |
|---|---|---|
| `Hub` | 0, -185 | |
| `Pad.001` | -165, -95 | 0 m |
| `Pad.002` | 150, -110 | 1 m |
| `Pad.003` | -60, -45 | 0 m |
| `Pad.004` | 85, -5 | 2 m |
| `Pad.005` | -175, 60 | 4 m |
| `Pad.006` | -45, 120 | 3 m |
| `Pad.007` | 70, 165 | 8 m |
| `Pad.008` | 180, 105 | 18 m, the high one |
| `Pad.009` to `Pad.020`, among them `Nest.010`, `.013`, `.016` and `.019` | Beyond the heights, out to 880 m from the middle, in four arms: a pad, a nest, a pad | The build levels the ground there; it cannot be sculpted |
| `Printer.021`, `Gate.021`, `Feed.001` to `.003` | In the sea to the west, 790 m from the middle | An island 210 m across whose top is 11 m over the sea |
| `Station.022`, `Gate.022`, `Generator.001` to `.003` | In the sea to the west, further south | An island as large as the other |
| `Fabricator.001` to `.003` | Suggested on the map, yours to move | Flat to a radius of 8 m, at least 60 m from any pad, at the foot of a ridge. Its -Y looks at open ground, in steps of 90 degrees |

Markers stand at ground level. Move them in Layout.blend: keep pads 110 m apart. [The map](Landscape/map.png) shows the ground as the game has it, with red where it is too steep to walk.

**To judge the view while sculpting,** press **Show buildings** in the add-on. It stands the hub and the sites on their markers, and the export leaves them out. Judge it from eye level and not from above.

## 5. The sites

![Plans of the three sites, the nest and the hub](Landscape/plans.png)

A site is assembled by the game from pieces 2 to 7, in one of four layouts. **The plans are for judging sizes, and are not modeled as a whole.** Every site but the nest has one LightTower, and every gap is at least 2.5 m wide. The layouts are in [kits.py](Landscape/tools/kits.py), which checks that.

- **Relay:** a listening post around a dish. One GuardHut, one HighBlock, four LowWalls.
- **Depot:** a long hall with loading doors. Two HighBlocks, four LowWalls.
- **Outpost:** the tower in the middle, two GuardHuts, one HighBlock and a broken ring of five LowWalls.
- **Nest:** an abandoned Fabricator with three HighBlocks and three LowWalls around it. Nobody holds it, so it has no tower.
- **Printer:** the same around the printer of an island. The lines that feed it end in a Pylon each, 57 to 65 m from it. There is no Case, because none goes through a gate.
- **Station:** the Relay on an island, without a Case. Each of its generators has two LowWalls to its sides and a HighBlock behind it.

Sizes are width (X) by depth (Y) by height (Z) in Blender's axes.

### LowWall — 6.0 x 1.2 x 1.2 m, up to 300 triangles
The cover used most. A thick barrier that a standing soldier shoots over. Three slab segments with deep joints 15 cm wide between them, which are grooves and not gaps, and a flat lighter cap. Both long sides are alike. The cap is flat: people stand on it. No Glow, because cover shows no side.

### HighBlock — 4.0 x 4.0 x 2.6 m, up to 400 triangles
Cover that cannot be seen over. A sealed machine housing or stack of printed stock: chamfered slab, a recessed SlabDeep panel in each side, a lighter band around the top. Flat roof. No Glow.

### GuardHut — 6.0 x 4.0 x 4.0 m, up to 2,000 triangles
A guard post. A door 1.8 m wide and 3.4 m high with its frame in the front, amber inside. Right of it a band of two Lamp panes of 0.6 m, and the same band on the back. Above the door a heavy edge with a Glow line 12 cm high runs along the whole front, and the same on the back. On each side two small Glow panes over a vent. Vertical to 2.5 m, then leaning in to 5.4 x 3.4 m at the flat roof.

### LightTower — 4.0 x 4.0 x 26 m, up to 1,500 triangles
The landmark, as the red towers on the ridge in the concept. It can be recognized from 400 m, so its outline matters more than its detail.

| Part | Solid size | From to |
|---|---|---|
| Foot | 4.0 x 4.0 | 0 to 2.5 m |
| Shaft, spreading towards the foot | 3.0 x 3.0 | 2.5 to 9 m |
| Shaft, narrow | 2.1 x 2.1 | 9 to 17 m |
| Head, wider than the shaft | 4.6 x 4.6 | 17 to 20.4 m |
| Mast | None | 20.4 to 26 m |

**The head is the light:** four Glow panes 1.1 m high on all four sides, which is more than the 0.7 m that was *Decided* for reading it from the hub, and a thin lit rim above them. Three small panes in the shaft and two crosses on the mast are the only other light. The foot is SlabDeep and leaves the middle of each side flat for an Emblem. When a site is cleared the light changes to the color of the faction that cleared it, so from red to green when the Canon takes it from the Apocrypha.

### RelayHouse — 8.0 x 8.0 x 6.0 m, and a dish on top to 13 m, up to 4,000 triangles
The building with the radar dish in the concept. Vertical walls to 2.5 m, then leaning in to 6.8 x 6.8 m at the roof. A doorway 2.4 m wide and 3.4 m high with its frame in the front, amber inside, a Glow line 12 cm high all around at 3.6 m with a band of four Glow panes above it, and one band of Lamp windows below it on the back and on each side. On the roof a SlabDeep pedestal, 1.2 m wide and 2 m high, with a lit ring at its foot carries the dish: 8 m across, sixteen sides, 1.2 m deep, tilted 50 degrees upward and pointing to the front, with three struts to a receiver. Pedestal and dish do not stop shots. The dish does not move in this step. Make it a separate object named `Dish` because it will turn one day.

### DepotHall — 14.0 x 6.0 x 4.5 m, up to 4,000 triangles
A long, low store. Three loading doors 3.6 m wide and 3.4 m high with their frames in the front, closed and with ribs, each with a band of Lamp panes at its top under one heavy edge with a Glow line 12 cm high. It is a work building, so it shows more amber than Glow. Shallow upright ribs on the back with vents and bands of three Glow panes between them, and one such band on each side. Vertical to 2.5 m, then leaning in to 13.2 x 5.2 m. Flat roof with three raised hatches of at most 10 cm.

### Fabricator — 8.0 x 6.0 x 5.0 m, up to 4,000 triangles
The abandoned machine that misprints come out of. It stands alone in the wilderness and belongs to no site. It is the one piece that looks wrong: **a building whose print failed partway.** The left half is finished. On the right the slabs are shifted, one wall is printed twice 20 cm apart, and layers are missing near the top. A bent mast leans over the roof to 7.4 m and stops no shots.

In the front is a mouth 4.8 m wide, 2.8 m high and 1.5 m deep, dark, in which runners appear. Around it are broken slivers of Glow, some in the wrong place, which the game makes a weak, flickering white. It has no other light, as no abandoned place has. The body is vertical to 2.5 m and leans in to 7.2 x 5.2 m at 4.4 m. The right quarter rises to 5.0 m.

### Case — 0.6 x 0.25 x 0.45 m, up to 400 triangles
What a Recover order brings home. A hard case with chamfered corners, a handle on top and one Lamp pane of 15 by 9 cm in the middle of each large face, so that it can be seen on the ground at 30 m. Its origin is the middle of its underside. It has no part below the ground.

**It is carried on the back,** because both hands hold the rifle. The soldier's pack reaches 0.29 m behind the spine, so the case hangs behind that, upright, and its large flat face is the one toward the pack.

### Emblem — 0.8 x 0.05 x 1.1 m, up to 200 triangles
Until buildings can glow, a place that is held also shows an emblem, says the guide. This is the stepped lozenge of [`Emblem.svg`](Style/Emblem.svg) without its frame, in squares of 10 cm, all Glow. The origin is the middle of its lower edge at the back. The game hangs one on each side of a tower's foot, 0.8 m above the ground. It is a piece of its own because an emblem belongs to a faction and no faction is built into a model. **It is the Canon's.** The Apocrypha's is a second piece of the same size, `EmblemBroken`: the same lozenge with a crack through it and its halves slipped. *Decided.*

## 6. The hub

The plaza of the concept, small: one large building with a lit gate behind the player, a workshop on the right, and the way out between two pylons to the north. The hub is never turned. It is fixed, so an emblem can be part of a building here. Lettering is not used anywhere.

**On the west side stand three pieces of the sites, in the Canon's green:** a DepotHall that faces the workshop across the plaza, a RelayHouse beside the way out, and a LightTower at the back corner of the print hall, with the Canon's emblem on its foot. They are the same models as at a site. The ground is level only to 34 m from the middle, so nothing fits behind the print hall. Seen from the middle, the relay house stands between two towers of the front and hides neither. The places are in [pieces.py](Landscape/tools/pieces.py), and the game's copy in `SiteKit.cpp` has the same numbers.

**A JumpGate stands on the east side,** between the way out and the workshop, 14 m east and 2 m north of the middle, and is walked through toward the workshop.

**25 lamps** stand in pairs along the way from the gate out between the pylons, beside the doors, and where the paving ends.

### PrintHall — 26 x 16 x 34 m, up to 10,000 triangles
The large building on the left of the concept, and the place where the player is printed. A low wide mass with buttresses at 45 degrees, a bastion in front of it with the gate and the emblem, and a slim tower that rises out of both, with a crown of two setbacks and two masts, 1.5 to 2 times thicker than real ones. The buttresses stand on the base and stop no shots.

| Part | Solid size | Middle, to the back | From to |
|---|---|---|---|
| Base | 26 x 16 | 0 | 0 to 4 m |
| Low mass with the flank towers, narrowing | 18 x 13.2 | -0.6 | 4 to 13 m |
| Two stacks, 6.9 m to either side | 1.2 x 1.2 | 4.1 | 13 to 19 m |
| Foot of the tower with the bastion, narrowing | 9.5 x 9.7 | -0.45 | 13 to 17 m |
| Tower, narrowing | 8.1 x 7.2 | 0 | 17 to 23 m |
| Crown | 5.6 x 5.6 | 0 | 23 to 27 m |
| Masts | None | | 27 to 34 m |

The gate in the front is 7.2 m wide and 5 m high, 1 m deep, with a Lamp panel at the back that ends below 4 m, and a Glow frame 18 cm wide. Above it is the emblem in a frame of 5.6 by 6.2 m: the stepped lozenge of the concept, as drawn in [`Emblem.svg`](Style/Emblem.svg), 3.2 m wide and 4.4 m high, in Glow. Never a plain cross.

Glow lines about 25 cm wide follow the leaning edges and the rims of the low mass and the bastion. Beside the emblem stands a pair of towers, each with two slits of Glow in one frame. A rib of Glow runs up between two fins from the bastion past the crown. The base, the tower and the crown have bands of Glow panes, and the corners of the roofs a block of Glow. This is a landmark of the hub, which may be lit up to 10%.

### Workshop — 20 x 8 x 5 m, up to 4,000 triangles
The low hall on the right of the concept. Four bays with a pair of amber panels along the front, each with a band of four Lamp panes above it that ends below 4 m, and a pair of buttresses beside it that stay inside the solid size, their tops cut at 45 degrees. Over all four lies one heavy edge with a Glow line 14 cm high. Vertical to 2.5 m, then leaning in to 19 x 7 m.

On the roof stands a second storey with a band of Glow panes on every side, solid at 11 x 4.2 m from 5 to 7.6 m, and beside it three chimneys with an amber rim, solid at 1.2 x 1.2 m, one to 9.4 m and two to 11.2 m. The rest of the roof is free to stand on. It is a work building, with more amber than Glow. It has no function in this step. It makes the hub a place, and it is the first to be dropped if time runs short.

### Pylon — 3.0 x 3.0 x 9 m, up to 500 triangles
Two of them mark the way out. A SlabDeep foot, vertical to 2.5 m, then narrowing to 1.1 m. One Glow band 0.3 m high near the top.

### Terminal — 1.2 x 0.8 x 2.1 m, up to 400 triangles
The machine that gives orders, pays and sells modules. A cash dispenser as the Canon would print it: a heavy foot, a slab body that leans back slightly, a shelf at 1.0 m and a deep slot below it. Materials: Slab, Screen and Glow.

- **The screen** is a flat rectangle, 0.95 m wide and 0.6 m high, with its middle 1.5 m above the ground, tilted back by 10 degrees. It has the material Screen and nothing in front of it. It is amber, because amber marks what can be used.
- **A Glow band** 8 cm high runs around the top so that it can be found from anywhere in the hub. It is the only Glow.
- This is the one piece the player sees from one meter. It may have detail down to 1 cm.

### SignOrders, SignMarket, SignWorks — 0.9 x 0.18 x 0.7 m, up to 400 triangles each
The plate on top of a Terminal that says what it is for. **Every function uses the same Terminal,** so a new one costs a plate and not a machine. *Proposed.* The game places the plate at 2.1 m above the Terminal's origin and turns it the same way. It stops nothing.

| Piece | Mark | Function |
|---|---|---|
| SignOrders | A list | The board, the pay and the quartermaster's modules, as in the first outing |
| SignMarket | A pair of scales | The market, later |
| SignWorks | A print head halfway along a layer | Production and research, later |

The marks are Lamp blocks in squares of 8 cm on SlabDeep, on the front and the back, with Slab around the edge. Amber, because amber marks what can be used, and it ends at 2.8 m, below the 4 m of the guide. There are no letters, and each mark can be read in a mirror. The three differ in shape and not in color.

### JumpGate — 10 x 3 x 8 m, up to 2,000 triangles
The frame a player walks into to come out of another one. Two horns with a lintel between them, so that the outline is unlike any other piece. The front and the back are the same, because people come out on both sides.

| Part | Solid size | From to |
|---|---|---|
| Two feet, their middles at 3.6 m left and right | 2.8 x 3.0 each | 0 to 2.5 m |
| Two horns, narrowing, their middles at 3.35 m | 2.3 x 2.25 each | 2.5 to 8 m |
| Lintel | 4.4 x 1.65 | 4.4 to 6.2 m |

**The way through is 4.4 m wide and 4.4 m high, and open.** There is no sill to trip over, and nothing solid stands in it. Each horn has a Glow strip 25 cm wide, which reads from 125 m. The dark block in the lintel stands out 1 m from the middle and carries an Emblem on both sides, hung by the game with its lower edge at 5.0 m.

**A gate leads only to another gate that the player's side holds, and nobody takes a Case or trade goods through.** *Decided,* in the [foundation](../00-foundation.md), section 6. So the strips and the emblem say whose gate it is, and the field says whether it is open.

### JumpField — 4.1 x 1.6 x 3.6 m, up to 400 triangles
What stands in an open gate, and only there. **A gate that is off has no field,** so on and off differ in shape and not only in light. Five hexagons, one behind the other and narrower toward whoever walks up from either side, all in the material Archive. The origin is the middle of the hexagons. The game places it 2.25 m above the gate's origin. It shows and hides it, and does no more yet: it can turn it slowly around the axis that runs through the gate, because it stays inside the opening at every angle, and can let it grow from nothing when the gate opens. It stops nothing.

With the field on, about 9% of the front is lit, against about 5% without it. The guide's limit for a landmark is 5%, and the field is counted as an effect, as a shield is.

### Generator — 3.2 x 3.2 x 5.6 m, up to 1,500 triangles
What feeds the gate of an island. A closed foot up to 2.5 m, and on it four claws that lean in over an empty middle. It is open to all sides and the same from each, so that from anywhere on the island it is seen whether it runs.

### GeneratorCore — 1.4 x 1.4 x 2.2 m, up to 100 triangles
What hangs between the claws while the generator runs, and only then: a long crystal of six sides in the material Archive, as the field in the gate it feeds. The origin is its middle. The game places it 4.15 m above the generator's origin and turns it once around in four seconds. It stops nothing.

### Plaza — a disc of 34 m radius, 3 cm above the ground, up to 1,500 triangles
Large square slabs of 4 m with joints 4 cm wide, in Pavement, cut off at the edge as an octagon, with a Glow line 15 cm wide along it. It has no solid size: people walk on the ground below, so it stays this thin. This is the exception to the 0.5 m below ground; 10 cm is enough.

### Lamp — 0.7 x 0.35 x 0.5 m, up to 100 triangles
The amber ground lamps of the concept: a SlabDeep box with two Lamp panes to the front and back. It has no solid size and stops no shot. People walk through it, so it stands where they rarely do. In the hub it stands at the places listed in `HUB_LAMPS`, and the sites have none yet.

## 7. The runner

**A soldier's print gone wrong, running low on all fours.** That it looks like a failed print is Decided. The rest is a proposal.

**What the player should see:** first something low and fast, then the shape of their own armor in it.

- **Waist high.** 0.8 m at the back and 0.9 m at the top of the head while running.
- **Asymmetrical.** The left arm is a third longer than the right. The right shoulder plate is there three times, each shifted by 6 cm. The pack is fused into the back and points the wrong way.
- **No face.** The helmet is closed where the visor should be, with a few thin, crooked slivers of Glow across it.
- **Weapons are its arms.** The long forearm ends in stacked, sharp plates.
- **No flesh, no blood, no insect.** Every fault is a printing fault: repeated, stretched, mirrored, left out or fused.

**Materials.** Slab, SlabLight and SlabDeep instead of the soldier's greens, because it belongs to neither side. **No green anywhere,** *Decided:* on a green soldier's side it would look like a friend, so the soldier shows in the shape of the armor and not in its color. The three shoulder plates are Slab, SlabLight and SlabDeep, so that each can be told from the next. Glow for the slivers on the helmet and one on the back. In this file it is the misprint's white, `#E8ECF0`, and the game makes it weak and flickering.

**Solid size.** One upright block 1.2 x 1.2 x 0.9 m that does not turn with it. Torso and head stay inside it in every clip except the falls. Hands and feet may reach 30 cm outside. That makes the body short: about 1.2 m from head to hip, with the legs folded under it.

**Rig.** Start from the soldier's skeleton and keep its bone names: 18 bones, without the two hand sockets. Bones may be moved and lengthened. At most 32 bones and four influences to a vertex. Origin on the ground under the middle of the body. Up to 5,000 triangles and 6 materials.

| Clip | Length | Loops | What happens |
|---|---|---|---|
| Idle | 2.0 s | Yes | Crouched, twitching. One movement repeats twice, as a stuck print would |
| Run | 0.4 s | Yes | A gallop in place, made for 8.5 m/s, which is 3.4 m for each cycle. Planted hands and feet move backward at that speed |
| Strike | 1.0 s | No | 0.0 to 0.4 s it rears up and draws back the long arm, clearly visible. **The hit lands at 0.4 s.** Then it recovers |
| Flinch | 0.15 s | No | The whole body jerks. It starts and ends in the first frame of Run |
| Death | 1.0 s | No | It falls apart sideways into a flat heap, and holds the last frame |

All clips stay in place, and the Root bone never moves. Key them at 30 or 60 frames a second.

## 8. Weapons

Weapons use the frame the present rifle has. In Blender's axes: the origin is the middle of the pistol grip, the barrel points along -Y, +Z is up. The left hand holds a point exactly 0.27 m in front of the origin at the same height, on every weapon, and there has to be something to hold there. Materials are the rifle's own: Gunmetal, Polymer, Glow and Lens.

**The present rifle is the pulse rifle.** It needs no change.

### Marksman rifle — up to 3,000 triangles
The player only sees it in enemy hands, at 40 to 120 m, so its outline has to say what it is. **Long and thin:** 1.25 m from butt to muzzle, a bare barrel for the last 0.45 m, a large optic with an amber Lens, a skeleton stock. It is kinetic, so it has a magazine and no vents. The muzzle is at 0.90 m in front of the origin and 0.10 m above it, the butt 0.35 m behind. A single Glow line along the barrel, which the game can brighten before the shot.

## 9. The far land

*Decided:* the land that is walked on stays 512 m wide for now, and is surrounded by land that is only looked at: the sea to the west, mountains to the north, and the Canon's capital on the skyline. It replaces the ring of peaks this brief first asked for, which stood behind a rim that hid it.

**`FarLand` is one model of rock and capital,** up to 22,000 triangles. Rock goes out to 2.7 km. The far fall and the sea are not in it: their water moves, and the game makes it from the pack (ADR-084, ADR-090). The facets grow with the distance, from 20 to 82 m. It shares every vertex of the ground's edge, so there is no gap, and it has to be built again when the edge of the ground is changed. It is written by build_landscape.py and not modeled. Its Glow is the capital's and belongs to the Canon. It uses 47,236 of the 65,535 vertices a file holds, so far woods need a file of their own.

**The far fall** comes down a bluff of about 110 m, 970 m north of the hub, and stands right above the near one when seen from there. It is the landmark, and the near fall is the place to walk to.

**The game draws it at the origin of the world, without a turn,** by the same path as a building. It needed three things of the engine, which it has since [ADR-040](../ADR/ADR-040-the-far-land.md): a far plane at 7 km, reversed depth so that distant faces do not flicker, and fog that ends in the color of the sky at the horizon.

### Capital — 360 m high, up to 6,000 triangles

A print hall at the scale of a mountain, with a city of plain blocks at its foot, 2 km from the hub across the bay. Walls lean 10 degrees, the crown has three setbacks, and the emblem is on all four sides. It is made for its distance: the lines are 3 to 4 m thick and a square of the emblem is 5 m. **Do not use it near a player.** It has no solid size.

### Trees and grass

![The trees, with a soldier for scale. A mock-up, not the game](Nature/preview.jpg)

The style guide, section 9, has the rules. They are made by [make_trees.py](Blender/make_trees.py) and lie in [Nature](Nature). Sizes, shapes and budgets are *Proposed.*

| Model | What it is |
|---|---|
| TreeOrchard | The Canon's tree, exact and 6.6 m high. Planted on a grid, always at the same size and turn |
| TreeTallA, B, C | Grown, narrow, 9 to 14 m high |
| TreeWideA, B, C | Grown, a few wide slices on branches, 6 to 9 m high |
| TreeMisprintA, B, C | Errors: the upper half jumped sideways, slices doubled and left out, the orchard's tree half printed |
| TreeFarTall, TreeFarWide | Simple ones of 48 and 38 triangles, for hills that nobody walks on. The landscape build places them beyond the walked land, 1 km from the hub and more (ADR-088); nearer, take a grown one |
| GrassA, GrassB | Tufts under 0.3 m |

- **A tree is up to 400 triangles and four materials,** a tuft up to 40 and two. The ones made have 156 to 344 and 21 to 33, and a far tree is up to 50.
- **Where they stand is *Decided*:** at the river, in the orchard and around the abandoned fabricators, on hills that are walked on, and simpler ones on hills that nobody walks on. On hills they stand in close woods with bare rock between them, because single trees spread evenly look like specks.
- **Only the trunk is solid:** an upright block of 0.9 by 0.9 m from the ground to the crown. Everything lower than 3 m stays inside it, and make_trees.py checks that. The game stops shots and people there.
- **Turn the grown ones freely and make them up to 1.2 times larger, never smaller,** because a smaller one hangs lower than 3 m.
- **Keep trees off slopes over 24 degrees.** Uphill the ground rises toward the crown, and past that angle the widest one can hide a soldier.

## 10. Still open for the MVP

These are separate from the outing and were already agreed to follow the MVP's play test. All three are made ahead of it.

| Piece | What it needs |
|---|---|
| **Autorifle** | *Made,* as [autorifle.cmo](Model/autorifle.cmo), [preview](Model/autorifle_preview.png). A second weapon, so that the two can be told apart. As long as the pulse rifle, with a thin barrel instead of its thick shroud, a large box magazine that hangs below, no vents, no optic and almost no Glow. Muzzle at 0.56 m in front of the origin and 0.10 m above, butt 0.31 m behind, as the present rifle. To reload with the soldier's clip it needs the bones Root and Magazine and the magazine in the same place as `rifle_animated.cmo`. Up to 3,000 triangles |
| **Jump clip** | *Made,* in [soldier.cmo](Model/soldier.cmo). 0.9 s, does not loop: push off in the first 0.1 s, legs drawn up at the highest point near 0.46 s, legs reaching down at the end. In place, holding the last frame |
| **RunBackward clip** | *Made,* in [soldier.cmo](Model/soldier.cmo). 0.4667 s, loops, made for 5.5 m/s backward, which is 2.567 m for each cycle. Shorter steps than Run, upright, weight over the heels |

The clips are in the existing file with its bones unchanged, because the game finds them by name. The game does not play them yet.

## 11. Export

**Models become `.cmo` files,** the format the soldier has and the game reads. Name a file after its piece, `LowWall.cmo`, and put it in `Design/Art/Site`, `Design/Art/Hub`, `Design/Art/Nature` or `Design/Art/Model`, with the `.blend` beside it. The export also puts it where the game loads it from, under `VectorDawn/Assets`.

**The add-on does the writing.** [Blender/vectordawn.py](Blender/vectordawn.py) sets up a file for a piece, with its materials, its solid size as a wire block and a soldier for scale, and exports it with a list of what differs from this brief. It also exports the landscape to a height file, as in the design, section 5, and checks that every pad can be reached. [How to use it](Blender/README.md). The land is built from [Layout.blend](Landscape/Layout.blend), as in section 4. Skeletons and clips are not in the add-on yet, so the runner and the citizens are written by the scripts in [Model/tools](Model/tools). The soldier and the rifles have no generator: their `.cmo` files are the originals.

**A limit to know:** the game draws at most 128 skinned models a frame, and a soldier with a rifle is two. Buildings do not count, because they are drawn by another path ([ADR-030](../ADR/ADR-030-buildings.md)).

## 12. Not needed

Interiors, a quartermaster, textures, signs, vehicles and aircraft, the light beam and hologram of the concept (an effect in code, if it comes), jump-jet flames and other effects, simpler versions for distance, a separate marksman body, and the heavy, the brute, the scatter caster and the heavy frame, which belong to the rest of the arena.

## 13. Citizens

**Men and women who walk around the city, so that it looks lived in.** The player cannot talk to them or use them. *Decided.* The rest of this section is Proposed. They are made: [the files and how to use them](Citizen/README.md), [preview](Citizen/preview.png).

- **They are prints, like everyone alive.** That is the foundation's rule, and it needs no mark on them. It also excuses that some of them look alike.
- **Nobody takes them for a soldier.** No helmet, no visor, no pack, no weapon and no plates. Shoulders are about 0.5 m wide where the soldier's are 0.77 m, and hems, hair and bare hands change the outline.
- **They have a face.** The visor belongs to armor. Theirs is a faceted block with a nose, brows and eyes, and nothing finer.
- **No Glow, no Lamp and no signal color.** Clothes are stone, sand, clay, chalk and dark blue-gray. They show no faction, because a citizen has none to fight for.
- **Variety comes from few models.** Two bodies, four outfits each, and colors for clothes, skin and hair that the game picks. A new outfit costs about ten lines in the script.

**Size.** Men 1.8 m, women 1.7 m, arms within 0.70 m from side to side. Up to 3,000 triangles and 6 materials. The soldier's first 18 bones, by the same names.

| Clip | Length | Loops | What happens |
|---|---|---|---|
| Idle | 8.0 s | Yes | Stands, shifts its weight from one leg to the other and looks around. Without it nobody could ever stop |
| Walk | 1.0 s | Yes | Made for 1.3 m/s, heel first, arms swinging |
| Run | 0.65 s | Yes | Made for 3.6 m/s. For someone in a hurry, or for a crowd that flees |

**A citizen stops a shot and is not hurt by it.** *Decided.* So no clip for being hit or for dying is needed. The server has to know where every citizen is, and a crowd is cover.

**Solid size.** *Proposed.* Two upright blocks that do not turn, as the soldier has: a body 0.60 x 0.60 m, and a head 0.32 x 0.32 m on top of it.

| | Body, from the ground to | Head, up to |
|---|---|---|
| Men | 1.50 m | 1.80 m |
| Women | 1.42 m | 1.70 m |

Trunk and head stay inside them, except that a running head leans up to 5 cm forward out of its block. Arms, legs and hems may swing outside.
