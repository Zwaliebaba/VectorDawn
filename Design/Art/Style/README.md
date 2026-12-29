# Art style guide

The visual rules for everyone who makes an asset for Tessel. They are read from the committed art direction, [`EnvironmentConcept01.png`](../EnvironmentConcept01.png), and checked against what the game does today.

It uses the statuses of the [design foundation](../../00-foundation.md): **Decided**, **Proposed** and **Open**. Everything here is *Proposed* unless marked otherwise. **In the game** means that the value is in the code or the model files now; it is a fact and not a decision.

![First environment concept](../EnvironmentConcept01.png)

## 1. Five principles

1. **Printed, not built.** Everything on Tessel came out of a fabricator, and the facets are the resolution it prints at (*Decided*, in the foundation). If a shape needs a smooth curve or a texture to read, redesign the shape.
2. **Dark mass, lit edge.** Heavy slate volumes with thin lines of light on their edges. The mass gives weight and the line gives identity.
3. **Light is information.** Every glowing surface tells the player something. Light is never decoration.
4. **Outline first.** A player decides at 40 meters, in a fight. An asset is known by its outline in flat black before its color.
5. **Bright day, wrong underneath.** Blue sky, clean ground, perfect order. The unease comes from how orderly it is, not from grime or gloom.

## 2. Mood board

![Mood board](MoodBoard.jpg)

Would it look right standing on that plaza at noon? If it needs night, rain or smoke to look good, it is the wrong asset.

## 3. Shape language

![Shape language](ShapeLanguage.jpg)

| Move | Rule |
|---|---|
| Leaning wall | 8–15° inward. The bottom 2.5 m is vertical |
| Buttress | A diagonal slab at 40–50°, in pairs beside an entrance |
| Stepped crown | Two or three setbacks, small blocks on the roof edges |
| Recess | Doors, windows and light sit 0.3–0.6 m deep in a frame |
| Single chamfer | One flat 45° cut on outer edges. Never rounded, never two segments |
| Faceted ground | Large irregular triangles, one tone each |

The angles are read from a picture in perspective and are approximate.

**Why the foot of a wall is vertical.** Collision is upright boxes ([ADR-008](../../ADR/ADR-008-computed-terrain.md)). A 15° lean over 10 meters puts the visible wall 2.7 meters away from the one that stops a shot.

- **Detail in three sizes.** About 70% of the outline is one mass, 25% secondary blocks, 5% small parts. At least half of every face stays empty.
- **Exaggerate thin things.** Antennas, railings and barrels are 1.5–2 times thicker than real ones.
- **Round things are prisms** of 8–16 sides, and the sides show.

## 4. Color and value

The world is slate, stone and sky. Saturated color belongs to light.

**World colors.** Enter the sRGB value as the surface color. The other columns are what the game's sun and sky make of it, calculated from the constants in `WinMain.cpp` and `FlatPS.hlsl` without fog. Never paint shade into an asset.

| Name | Surface | Roof in sun | Wall in sun | Wall in shade | Use |
|---|---|---|---|---|---|
| Slate light | `#758187` | `#7B8792` | `#909799` | `#304055` | Chamfers, roofs, buttress faces |
| Slate | `#4A5560` | `#4C5867` | `#5A636C` | `#1B273A` | Main walls |
| Slate deep | `#2B343E` | `#293341` | `#313A44` | `#0B1422` | Recesses, plinths, machinery |
| Paving | `#3A4759` | `#3A485F` | `#455164` | `#131F35` | Plaza, roads, pads. *Decided* |
| Rock cool | `#8F8C88` | `#979293` | `#B0A49A` | `#3D4655` | Mountains, far ground |
| Fall rock | `#454A53`, near the water `#31353D` | | | | The columns and boulders at the near fall. *Proposed* |
| Rock warm | `#A18A7C` | `#AA9086` | `#C6A28C` | `#45454D` | Not used on the ground since 2026-12-23, when Stefan chose grey for steep rock too; kept for what may want it |
| Sea | `#3E5568` | | | | The sea in pictures and plans. In the game it runs from green at the shore to dark blue ([ADR-107](../../ADR/ADR-107-the-sea-has-waves.md)). *Proposed* |
| River | `#4A7488`, some facets `#8FB0BC` | | | | Rivers and pools. *Proposed* |
| White water | `#DDE7EA`, in shade `#A9C0CB` | | | | Falls. *Proposed* |
| Bark | `#5E5A58` | | | | Trunks and branches. *Proposed* |
| Leaves | `#86A79A`, `#658A80`, `#4B6E68` | | | | Light, middle and deep parts of a crown. Blue-green is *Decided*, the tones are *Proposed* |

**The sun stands at 33 degrees,** in the west and a little to the south. *Decided* for the height; the direction is [ADR-047](../../ADR/ADR-047-the-sky-and-the-light.md)'s. The sun is warm and the shade is lit blue by the sky, so facets show the shape of the land. The three calculated columns hold for this light, and are calculated again when it changes.

**Each faction has its own color, and everyone sees the same one.** *Decided.* The Canon is green and the Apocrypha is red, *Decided*; violet for the independents is *Proposed*. A new character is a print of the Canon, so the green base and soldier in the concept are the Canon's.

**Signal colors** are reserved for light. No paint, cloth or rock comes near them.

| Name | Color | Source |
|---|---|---|
| Canon | `#8CFF1F` | In the game: emissive of the `Glow` material, today for the player's own soldier |
| Apocrypha | `#FF1F14` | In the game: the tint in `SoldierLook.cpp`, today for every other soldier |
| Independents | `#B06BFF` | Proposed |
| Archive and shields | `#46C8FF` | In the game: the shield bar in `Hud.h` |
| People and work | `#F0B040` | In the game: the plating bar in `Hud.h` |
| Misprint | `#E8ECF0`, weak and flickering | Proposed |

**How much light.** Bright green covers 1.4% of the concept and bright amber 1.9%. The headquarters, its most lit object, is 5% bright green, measured on the pixels. So a landmark glows on at most 5% of what is seen, an ordinary building on 1–3%, a prop on 5% in one place, a character or weapon on less than 2%, and terrain not at all.

**The hub may be lit twice as much.** *Decided.* There a landmark glows on at most 10% of what is seen, and an ordinary building on at most 6%. The mood board is that bright: light and what it spills on the walls cover about 9 to 13% of its headquarters, depending on where dim green is cut off. The limits above stay for everything outside the hub, so that a red site stays easy to pick out.

**Squint test.** In grayscale the asset still reads beside its neighbors: dark buildings, mid-tone ground, bright sky.

## 5. Light is information

| Light | Means | Shape and place | Never |
|---|---|---|---|
| Green | The Canon holds it | Thin lines on edges, the emblem, window bands | On neutral objects, plants or liquids |
| Red | The Apocrypha holds it | The same places on the same models | Warning lamps on another faction's masts, or a general sign for danger |
| Violet | Independents hold it | The same places on the same models | On neutral objects |
| Cyan | Archive energy and shields | Volumes, wireframes, rings, hexagons | Edge lines or windows |
| Amber | People, work, something to use | Solid rectangles below about 4 m. Chimney rims are the one exception | A line that could pass for ownership |
| White | A misprint | Broken, flickering slivers in the wrong place | Any working machine |

**Color alone is not enough.**

![The concept in simulated green-blind vision](GreenBlind.jpg)

In simulated deuteranopia the difference between green and amber falls from 81 to 17, and between green and red from 147 to 31 (CIE76, Machado's 2009 matrices at full severity). What survives between green and red is brightness. Violet keeps its distance from both (142 and 128), but comes close to cyan (26). So:

- **Ownership is a line. Work is a block,** low to the ground.
- **Red stays dark.** Never brighten it towards orange or pink.
- **Cyan is a volume, never a line,** which also keeps it apart from violet.

**How wide a strip must be.** There is no antialiasing ([ADR-012](../../ADR/ADR-012-renderer-shape.md)), so a line under two pixels breaks up. At 1080 lines and the default view angle:

| Has to read from | Strip at least |
|---|---|
| 25 m | 0.05 m |
| 50 m | 0.10 m |
| 125 m | 0.25 m |
| 250 m | 0.50 m |
| 350 m | 0.70 m |

**A line on the ground needs far more,** because it is seen at a flat angle. From the camera's height of 2.5 m two pixels take 0.08 m at 10 m, 0.3 m at 20 m and 0.9 m at 34 m. The rim of the plaza is 0.5 m, which is about one pixel from its middle.

**Color does not say friend or foe.** Two players of one faction can be enemies, and friendly fire is always on. Allies carry a small mark, and an unmarked soldier is a threat (section 13).

**A wide light may have a pale core.** *Decided* for amber, green and cyan, never for red and never for a thin line. The game does it: the middle of a pane goes pale when it is wide on the screen, and its edge keeps the color. Amber panes take it from about 15 pixels, green from about 50. Do not model it or paint it.

**Never bake the faction into a model.** Everything that shows ownership is one material named `Glow`, which the game recolors. Amber and cyan parts get materials of their own. Look at every asset in green, red and violet. Color-blind players get another set of faction colors as a setting (*Decided*), which only works if this rule is kept.

## 6. Materials and daylight

Since 2026-12-28 there is a small shared palette of tiling surfaces (plate, rock, paving) laid over the facets close by and tinted by the colors below ([ADR-104](../../ADR/ADR-104-what-printing-leaves-on-a-surface.md), [how they are made](../Surface/README.md)). Nobody has judged them in the game yet. *Decided on 2026-12-23;* see [the open world](../../06-open-world.md), decision 15. No model gets a texture of its own, and principle 1 holds: a shape that needs a texture to read is redesigned. Each surface has a color, a normal and a roughness map (*Decided on 2026-12-23*). The relief is gentle: the facets stay the first thing seen, and the maps only add what printing leaves, such as layers, seams and clean cuts. Paving stays rough enough not to look wet. How each surface looks beyond that is *Open*. The model materials are in the game; reuse one before adding one.

| Material | Diffuse | Specular power | Use |
|---|---|---|---|
| `ArmorGreen` | `#458016`, red `#801A14` | 42 | Armor shell |
| `ArmorDark` | `#11230C`, red `#240A0A` | 34 | Trim and collars |
| `Undersuit` | `#06090C` | 10 | Cloth between plates |
| `Black` | `#030506` | 26 | Buckles, boots, dark parts |
| `Gunmetal` | `#161C27` | 56 | Weapon bodies |
| `Polymer` | `#05070A` | 20 | Grips, stocks, magazines |
| `Visor`, `Lens` | `#AD4706` | 96 | Gold glass, the shiniest thing in the game |
| `Glow` | `#6ED914`, emissive `#8CFF1F` | — | Ownership light |

**What the concept shows and what the game draws today.** An asset has to hold up without the missing effects.

| In the concept | In the game now | For the artist |
|---|---|---|
| Flat facets, sun and sky | Yes | Rely on it |
| Soft shifts across a face | Possible by vertex color | Subtle, on buildings and terrain |
| Glow on characters and weapons | Yes, with a halo | It does not light its surroundings. Shots and hits do ([ADR-102](../../ADR/ADR-102-the-fight-lights-what-is-near-it.md)) |
| Glow on buildings | Yes, with a halo and light on the ground before it ([ADR-049](../../ADR/ADR-049-halo-and-light-on-the-ground.md)) | Model the strips as a separate `Glow` part. Walls are not lit by them |
| Halo around lights | Yes | Do not fake it with geometry |
| Cast shadows | Yes, from everything the player can walk to ([ADR-048](../../ADR/ADR-048-cast-shadows.md)) | A recess shades itself when it is deeper than about 0.2 m; keep the darker color in shallower ones |
| Reflections | The sky and the sun, in slabs, glass, water, visors and metal, and barely in paving ([ADR-103](../../ADR/ADR-103-what-surfaces-throw-back.md)) | The material's name decides. Paving has to work as a matte surface |
| Holograms, light beams | The effect pipeline could; none is built | Deliver as separate meshes |

**Cast shadows were the first of these the engine got.** *Decided.* The glow of buildings came next. A held place still needs its emblem, because not everyone can tell the colors apart.

**Age and damage.** Damage is a missing corner, a coarser facet or a shifted slab, always cut clean. No rust, dirt, moss, scratches or decals.

## 7. Architecture

| Part | Rule | Size |
|---|---|---|
| Plinth | Vertical, slate deep | 2.5 m high |
| Body | Leaning, one main slate, large slabs | Steps of 2 m |
| Buttress | In pairs beside an entrance | 40–50° |
| Crown | Two or three setbacks | Top fifth of the height |
| Door | Deep frame, amber inside | About 3.4 m high, scaled from the soldiers in the concept |
| Windows | Bands of 2–6 equal panes | Pane 0.6–1.2 m |
| Bridge | Flat slab, one lit rail | 4 m wide |
| Mast | One or two per building | Up to a third of the height |
| Watchtower | Narrow waist, wide head, light on four sides | 22 m, as in [the first outing](../../04-first-outing.md); mast to 26 m; light at least 0.7 m high (*Decided*), now panes of 1.1 m, so that it reads from the hub at 350 m |

- **Sites are turned by quarter turns and mirrored,** so no lettering and nothing that is wrong when flipped.
- **What a player can touch matches a collision box** within about 10 cm. A step of up to 0.3 m can be walked up; anything higher has to look like a wall.
- **No interiors.** A doorway is a lit recess that ends in a wall.
- **Rank shows in the outline.** Landmark: three setbacks, emblem, masts. Main block: one or two setbacks and a roof object. Work building: long and low, more amber than green. Outpost: one mass and one tower.
- **Cover is honest.** Low cover is 1.0–1.2 m, high cover at least 2 m, nothing in between. Flat top, no holes, no ownership light.

**The Canon and the Apocrypha build from one kit.** *Decided.* The Canon's buildings are complete and symmetrical. The Apocrypha's use the same parts, asymmetrical and patched from mismatched ones: a buttress on one side only, a crown that stops early, slabs that do not line up. The parts themselves are unchanged, so no second set is modeled.

**The Canon's emblem** is the stepped lozenge on the headquarters wall, on a grid of 8 by 11 squares: [`Emblem.svg`](Emblem.svg). The soldier wears the same lozenge on the chest, where it replaced a plain cross (*Decided*). A cross in the `Glow` material is red on a red soldier, and a red cross is a protected emblem. Never reduce the lozenge to one.

**The Apocrypha's emblem** is the same lozenge, broken (*Decided*): a crack runs through it from side to side, squares are gone along the crack, and the halves have slipped. The drawing is the model [`EmblemBroken`](../Site/EmblemBroken.blend), in the same squares.

## 8. Characters and weapons

The [soldier and rifle](../Model/README.md) in the game are the standard, not the rougher figure in the concept.

- Hard plates over a near-black suit. The dark gaps make the pose readable.
- Head and boots slightly oversized, waist narrow, shoulders wide.
- One gold visor and no visible face.
- Large flat plates. No pouches, straps, cables or camouflage.
- Few, small glow strips. The armor's color carries the faction at a distance.

**Fair to shoot at.** The body is hit in a box 0.70 m wide up to 1.5 m, and the head in one 0.32 m wide above it (`SoldierShape.h`). Armor outside them looks hittable and is not, so keep it within about 10 cm.

**Light and heavy frame** differ in black outline. Light: narrow, gaps between plates. Heavy: block shoulders, thick lower legs, collar up to the chin. Same height and skeleton.

**Misprints** look like failed prints, and not like insects (*Decided*, in the first outing). Every error is a printing error: repeated, stretched, mirrored or missing.

| Weapon | Outline | Tell |
|---|---|---|
| Pulse rifle | Medium, thick shroud, no magazine | Faction-colored heat vents |
| Scatter caster | Short, wide square muzzle | Widest at the front |
| Autorifle | Medium, thin barrel | Magazine hangs below |
| Marksman rifle | Long, thin, large optic | Clearly the longest |

Energy weapons have vents and no magazine. Kinetic weapons have a magazine and no vents.

## 9. Terrain, props and aircraft

- **Terrain** is large flat facets, and they are what is walked on ([ADR-074](../../ADR/ADR-074-facets-are-the-ground.md)). Shape comes from the slope, not from small bumps. Rock is cool gray near and far (*Decided on 2026-12-23*; it was warm on slopes near the hub, and beside the far land that read as another land). Slopes over 40° are walls and look like it. Ridgelines stay calm.
- **Nature is printed too.** *Decided.* Trees are stacks of flat slices, like everything else on Tessel. The Canon plants one tree again and again on an exact grid. Trees that grew on beside the river differ from each other. Around the abandoned fabricators the slices are shifted, missing or doubled. They are in the game ([art brief](../ArtBrief.md), section 9).
- **Trees stand in three woods and on the hills.** *Decided on 2026-12-23, and for the hills that are walked on, on 2026-12-24.* The woods are at the river, in the Canon's orchard and around the abandoned fabricators. Hills that are walked on get grown trees, and hills that nobody walks on get simpler ones. The low ground and the ways between sites stay free of them ([ADR-092](../../ADR/ADR-092-sites-nests-and-woods-on-the-wide-land.md)), because every trunk is cover and would change the fights there.
- **The ground under trees is the same gray rock,** with tufts of grass. *Decided on 2026-12-23.* No facets in another color.
- **Plants never hide a player.** *Decided.* Trunks are solid and stop shots. Crowns start at 3 m, undergrowth stays under 0.3 m, and nothing soft stands between. A soldier run by the server sees through whatever is not solid, and a player does not.
- **Leaves are blue-green, never the Canon's green.** *Decided.* Measured between surface colors (CIE76), they lie 51 to 53 from the Canon's armor and 67 to 74 from the Apocrypha's. A natural green lies 18 to 26 from the Canon's, which would hide one side only.
- **Water that can be reached is ankle-deep,** 0.35 m, and nobody swims. *Decided on 2026-12-23.* Deep sea lies behind a bank or a cliff. So no river is a barrier.
- **A fall is faceted, also when it moves.** *Decided on 2026-12-23, and changed on 2026-12-28.* It is sheets of flat facets that fall, stretch and tear as water does, with foam and spray where they land and no smooth texture ([ADR-105](../../ADR/ADR-105-the-falls-are-triangles-that-fall.md)). The slabs it had first looked "not good at all" (Stefan), and the shards after them better, "but not breath taking". **Thin mist stands where water lands,** and only there: smoke, fire and dust stay out. It holds a rainbow opposite the sun. The rock at the near fall is dark columns, darker near the water, so that the white stands out. The rock stands close behind a fall so that nobody can hide there. *Nobody has judged the new look in the game yet.*
- **A river runs through its facets.** They are small and rise and sink a little, and foam drifts with the current, parts around rocks and trails behind them ([ADR-106](../../ADR/ADR-106-the-river-runs-through-its-facets.md)). It is clear at the bank and dark in the middle, and the sky, the cliff and the falls are seen in it. *Chosen by Stefan from a clip on 2026-12-28. Nobody has judged it in the game yet.*
- **Water is see-through.** *Decided on 2026-12-29.* A fall comes down in dense white strands with dark rock between them. In a river and at the shore the bed is seen, clear at the edge and gone where it is deep ([ADR-110](../../ADR/ADR-110-water-lets-the-rock-through.md)).
- **The skyline is planned.** Each direction has one shape that is known at once, such as a pointed peak, a level table or the capital. *Proposed.*
- **Facets are small where people fight and large between:** 11 m at the hub and the sites, 20 to 44 m on open land, and up to 82 m on land that is only looked at. The top and the foot of a cliff are edges of facets. *Decided on 2026-12-23.*
- **Haze ends in the color of the sky at the horizon,** never in a gray of its own. *In the game.* Lights fade less than rock, so that a tower still shows who holds it. *In the game,* at half the fog.
- **The sky is a gradient,** deep blue above and pale at the horizon, with white clouds. *In the game.*
- **The sea is dark, with waves.** *Decided on 2026-12-23 as a slow swell without breaking waves or reflections, and changed by Stefan from a clip on 2026-12-28.* Its facets rise and fall in waves that run to the land, with foam on the crests and lines of it at the shore, and the sky and the sun are seen in it ([ADR-107](../../ADR/ADR-107-the-sea-has-waves.md)). It is still where somebody can wade. A river is lighter. *Nobody has judged it in the game yet.*
- **The land ends in a low steep bank,** never in a wall that hides the view. *Decided.*
- **Far buildings keep the rules of near ones,** drawn coarser: a line has the width that the table in section 5 gives for its distance. *Proposed.*
- **Buildings cut into the ground** with a clean line. Paving is slabs of about 4 by 4 m, dark, with joints in slate light.
- **Abandoned districts** use the same kit, unfinished: missing slabs, repeated walls, no light.
- **Ground lamp:** a dark box about 0.5 m high with one or two amber panes. It never blocks a shot.
- **Monument:** one prism on a low basin with a lit rim and dark water. One per plaza at most.
- **Aircraft** are scenery and transport, never flown by players at launch. Stubby hull, short wings, pale white trails.
- **Every prop answers three questions:** what is it, can I hide behind it, can I use it? Only what can be used carries light.
- **Reuse before new.** Aim for a kit of about twenty pieces before the first special one.

## 10. Effects and interface

The [effect textures](../Effect/README.md) set the style: shards, spindles, rings and hexagons around a near-white core. No smoke, fire or dust clouds.

| Effect | How long | Color | Shape |
|---|---|---|---|
| Muzzle flash | 0.06 s, in the game | Faction color, pale gold for slugs | Uneven star |
| Bolt | 240 m/s, in the game | Faction color | Spindle 2.4 m long, 0.3 m wide |
| Slug tracer | 0.07 s, in the game | Pale gold with a faction tint | Thin streak |
| Dash | 0.3 s, in the game | Faction color | Ring and fading streak |
| Fabricator, spawn | 1–2 s | Cyan | Horizontal slices from the ground up |
| Hologram | Constant, slow turn | Cyan | Wireframe in a beam, no writing |

- A shield answers in cyan, plating in amber, at the target and on the bar.
- Nothing covers the crosshair or a target for longer than a blink.
- Check effects against bright sky and dark ground.
- The interface is flat fills, straight edges and 45° cuts with a dark outline. Marks before words. Signal colors are never used for buttons or highlights.

## 11. What not to copy from the concept

| In the picture | Why not | Instead |
|---|---|---|
| An emblem that is almost a cross | Simplified, it is a medical cross, or a red one in the Apocrypha's color | Keep all its steps |
| Glowing amber people in the bays | Light spill | Only a soldier's strips glow |
| Red tips on green masts | Red is another faction's | The holder's color, or nothing |
| Scribble inside the hologram | Not a language | A clean wireframe |
| Cyan engine trails | Cyan is the Archive and shields | Pale white |
| Glowing green liquid | Looks toxic or usable | Light the rim only |
| Brush texture on faces | The shared tiles are all the texture there is | One tone, or a very soft shift |
| Mirror-wet paving | The game has no reflections | Judge on matte ground |

## 12. Specification and checklist

The soldier and rifle are counted; the other budgets are guesses in proportion to them, and are revised once a full scene has been timed.

| Asset | Triangles | Materials |
|---|---|---|
| Soldier, in the game | 5,436 | 6 |
| Rifle, in the game | 2,356 | 4 |
| Runner | Up to 5,000 | Up to 6 |
| Landmark building | 6,000–10,000 | Up to 5 |
| Ordinary building | 2,000–4,000 | Up to 5, *Decided* |
| Watchtower | 800–1,500 | 3 |
| Kit part | 50–600 | Up to 3 |
| Prop | 50–400 | Up to 3 |
| Aircraft | 1,500–2,500 | 4 |

**Delivery.** Meters, right-handed, +Y up, front to +Z, counter-clockwise faces; the game mirrors X at load ([ADR-007](../../ADR/ADR-007-world-conventions.md)). Origin at ground level. Flat normals; on characters, smooth only across edges under 32°. sRGB material or vertex color, no texture maps. At most 65,535 vertices in a mesh. A list of upright collision boxes comes with the model. Licensed content needs the owner's approval and its license text (`AGENTS.md` R14).

**Before handing over**

- [ ] I can name it from a black outline at 5% of the screen's height.
- [ ] It uses the six shape moves and no smooth curves.
- [ ] At least half of each main face is empty.
- [ ] It works mirrored and turned by a quarter.
- [ ] Its colors come from the palette, without baked shade.
- [ ] Every light has one of the six meanings and strips are wide enough for their distance.
- [ ] I looked at it in green, red and violet, in grayscale and in green-blind simulation.
- [ ] It stands next to a 1.84 m soldier and the scale is right.
- [ ] What a player can touch matches the collision boxes within 10 cm.
- [ ] It holds up without halo, shadow or reflection, at 25, 50 and 150 m.

## 13. Open questions

None at the moment.

**How a player tells friend from foe** is *Decided*: a small interface mark over allies, and nothing over enemies. Faction color does not say it. The game still colors the player green and everyone else red, which works while the player is the Canon's and every enemy is the Apocrypha's, and stops working when players meet. The mark is needed before the first build with more than one player.

The owner answered this and the others on 2026-12-22, and each is marked *Decided* where it applies: one color for each faction (section 4), Canon green and Apocrypha red (section 4), a color setting for color-blind players (section 5), cast shadows first (section 6), one building kit for both factions, the stepped emblem on the soldier's chest, the broken one for the Apocrypha and a tower strip of 0.7 m (section 7), and five materials on an ordinary building (section 12).

## What was and was not checked

The game's values were read from the code and the model generator. The share of light and the color-blind figures were computed from the concept's pixels and the hex values above. The buildings and props of the first outing were made to this guide and looked at in Blender. Nothing here was looked at in the running game.
