# HUD icons and pictures

What the HUD looks like, for [Design/05-hud.md](../../05-hud.md). The icons are the files the game loads, from its copy in `VectorDawn/Assets/Hud`. The pictures are mockups.

![The icons, read back from the .dds files](icons.png)

| File | What it is |
|---|---|
| `pulse_rifle.dds`, `autorifle.dds` | The two weapons. One has vents and no magazine, the other a magazine and no vents |
| `dash.dds`, `overcharge.dds`, `jump_jet.dds` | The three modules |
| `shield.dds`, `plating.dds`, `energy.dds` | The three bars, and which layer a weapon is good against |
| `credits.dds` | Money: a printed chit with the emblem cut out of it |
| `order_clear.dds` | An order to clear a site, on the order line, the minimap and over the site |
| `hub.dds` | The Canon's emblem with all its steps, for the way home |
| `portrait_armor.dds`, `portrait_visor.dds` | The soldier's head, drawn from the game's own model. Two files because an icon has one color |
| `icons.png` | Every icon decoded from its file, at three sizes, on slate and on sky |
| `fight.png`, `way.png`, `paid.png`, `terminal.png`, `states.png`, `sizes.png` | The design |
| `tools/build.py` | Makes the icons. `python Design/Art/Hud/tools/build.py --preview` rewrites them and `icons.png` |

**Format.** The same as the [effect textures](../Effect/README.md), so the game's reader takes them: a DX10 header, `BC4_UNORM`, one channel, all mips. 128 by 128 texels, 8 mips, 11,084 bytes a file. A texel is how much of the vertex's color there is, so the color is not in the file and one icon serves bright, dim, cyan and lime.

**How they are drawn.** The portrait is a render of the soldier's model in gray. The others are flat polygons on a square of 128 units, in three tones, with straight edges and 45 degree cuts. No photograph, no painted source and nothing under a license; none is traced from Earthrise. A new icon is a new entry in `ICONS`.

**How the pictures were made.** The game's own ground, buildings, soldier and runner, from the files in `VectorDawn/Assets`, with the camera, sun, sky and fog of the code, drawn by a small rasterizer on the CPU. It is not a screenshot. Over it the HUD, in the game's block font and with the icons decoded from their `.dds` files.
