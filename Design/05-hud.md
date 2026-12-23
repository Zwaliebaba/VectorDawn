# Vector:Dawn — The HUD

What the player sees over the picture: where it is, what it means, and how it is built. Asked for by the owner on 2026-12-22, with Earthrise's HUD as the example for how one can work, icons as DDS textures (*Decided*) and the art in line with the [mood board](Art/Style/MoodBoard.jpg) (*Decided*).

It uses the statuses of the [design foundation](00-foundation.md). Everything here is *Proposed* unless marked otherwise, and every size is a first guess to be tuned on a screen. It is built, and nobody has played with it yet ([ADR-050](ADR/ADR-050-hud-icons.md), [ADR-051](ADR/ADR-051-the-hud-as-designed.md)). The pictures are the mockups it was built from, drawn over the game's own land and models; how they were made is in [Art/Hud](Art/Hud/README.md).

![A fight at an outpost](Art/Hud/fight.png)

## 1. What it has to do

The owner chose the arrangement of Earthrise on 2026-12-22: the bars with a portrait at the top left, a minimap at the top right, weapons and modules at the bottom (*Decided*). The proposal had been the bars under the crosshair and a compass strip.

That arrangement has one cost to design around. To see that the shield is gone, the eye travels about 830 pixels up and to the left, away from who is shooting. So **what cannot wait is also told at the crosshair**, and the corners hold what is read between fights.

1. **Marks before words** (style guide, section 10). A word is for a name: which site, which order.
2. **Nothing over an enemy.** *Decided*, in the style guide.
3. **A color means one thing,** as it does in the world.

## 2. What is taken from Earthrise

| In Earthrise | Here | When |
|---|---|---|
| Bars at the top left with a portrait | The same: shield, plating and energy, beside the soldier's head | Now |
| Slots with an icon and a key | Five: two weapons and three modules | Now |
| Round minimap | An octagon, because nothing in the style is round. No enemies on it | Now, and a large map later |
| Banner for system messages | How an order ended and what it paid | Now |
| Second row of slots | Nothing to put in it: a loadout is seven things | Not at all |
| Chat with tabs | Needs other players | Later |
| Experience bar | Needs XP, which waits for the rest of the arena | Later |
| Metal frame around the picture | Covers the world and says nothing | Not at all |

## 3. The parts

Sizes are pixels in a picture 1,080 lines high.

### Top left: the soldier

- **The portrait,** an octagon 120 wide with the player's soldier in it. It is the game's own model.
- **Shield, plating, energy.** An icon, a bar and a number each. The shield is cyan and the plating amber, as the bars are now. Energy is pale and cut in three, because a dash costs 40 of 120: **a bright piece is a dash you have**, a gray one is still filling.
- **Credits** below it, always. They count up when an order pays, as now.

When the shield breaks, its bar flashes white. It used to flash red, and red is the Apocrypha's (style guide, section 5).

### Bottom middle: the slots

Five plates that stand on the lower edge of the picture, 508 wide and 84 high.

- **The two weapons.** The one in hand stands higher under a pale edge. The small mark beside each says what it is good against, a shield or plating. That is the one rule the fight turns on, and nothing on the screen teaches it today.
- **The three modules.** Icon and key. An icon goes dim while it cannot be used, and a line along the bottom fills until it can, whether it waits for energy or for its own recharge. A slot with nothing bought is an empty plate. The keys are those of the change that sells the modules: Q for the dash (40 energy), R for Overcharge (no energy, 20 seconds to recharge) and F for the jump jet (50 energy). The slots replace the text lines that change draws under the credits.

![The bars and slots in four states](Art/Hud/states.png)

### Top right: the minimap

220 wide. It shows the 100 meters around the player, with north up and the player as an arrow that turns.

- **The ground** as shaded relief in slate, drawn from the height file when the land loads. It is not a picture somebody made, so it is never out of date.
- **The hub** as the emblem and **the order's site** as the order's mark, both in lime. When one of them is farther than the map reaches, it waits at the edge with an arrow. This replaces the hollow mark at the edge of the picture.
- **The other sites** as pale squares.
- **No enemies, ever.** Finding them is the scanner's work, and the server is not to send what the player cannot see.

### At the crosshair

The crosshair and the hit marks stay as they are ([ADR-022](ADR/ADR-022-hud-overlay.md)). Two things are new:

- **Where a hit came from.** A wedge 130 pixels from the middle, on the side of whoever fired, for a second. Cyan when the shield took it and amber when the plating did. **The first amber wedge says that the shield is gone** without a look at the corner.
- **What is left of who you hit** (*Decided*, 2026-12-22). Two thin bars 44 pixels below the crosshair, for a second and a half after a shot of yours lands. In the picture the shield is gone, which is the moment to change weapons. They show at a fixed place, only after a hit and never by aiming, so they point nobody out.

### Top middle: the order

The order's mark, its name, and one red mark for each enemy still standing. More than ten are one mark and a number. The marks replace "4 STANDING" and the separate row above it. Without an order the line is not there; "NO ORDER" goes. Once the site is cleared it shows the emblem and RETURN TO THE HUB.

![On the way to a site](Art/Hud/way.png)

### In the world

The order's mark over the site with the distance under it, or the emblem over the hub on the way home. It floats over the tower and not at two meters, so that the site itself is not behind it.

### For a moment

- **Banner,** 236 from the top, four seconds: ORDER COMPLETE with the pay, or ORDER FAILED. A failed order has a pale edge and not a red one.
- **Prompt,** 96 below the crosshair: a key and what it does.

![An order is paid](Art/Hud/paid.png)
![At the terminal](Art/Hud/terminal.png)

### On Escape

A small plate in the middle with Resume and Quit, over everything else on the HUD ([ADR-087](ADR/ADR-087-a-menu-before-leaving.md)). The choice under the pointer is pale. The game does not pause behind it, and the plate says so.

### What goes

The deaths at the top right. Dying fails the order and the terminal already counts failed orders. The wave went with the waves ([ADR-057](ADR/ADR-057-the-land-is-the-only-ground.md)).

## 4. The look

The mood board wins wherever Earthrise pulls the other way: no brushed metal, bevels, glass or glow.

- **A plate is slate** (`#2B343E`, about 85% opaque) with one lit edge at the top and a dark outline. That is principle 2 of the style guide, dark mass and lit edge.
- **Cuts are 45 degrees,** on outer corners only. Nothing is rounded.
- **What can be chosen is pale** (`#E8ECF0`). Signal colors are never a highlight, says the style guide.

| Color | On the HUD |
|---|---|
| Lime `#8CFF1F` | The Canon's: its orders and its hub |
| Red `#FF3A2C` | The enemies of the order. A shade lighter than in the world, to read on slate |
| Cyan `#46C8FF` | Shield, yours and theirs |
| Amber `#F0B040` | Plating, yours and theirs |
| Pale `#E8ECF0` | Everything else |

No meaning rests on color alone: each bar has its icon and place, and lime and red marks differ in shape.

**The terminal's panel breaks one of these rules today:** the offer under the pointer is highlighted in lime. It should be pale. That belongs to a change of the panel, not of the HUD.

## 5. Other screens

Everything scales with the picture's height, down to half, as now. Checked at 1280 × 720, 1920 × 1080 and 3440 × 1440:

![3440 by 1440 and 1280 by 720](Art/Hud/sizes.png)

**On a screen wider than 16:9 the corners are those of a 16:9 picture in the middle of it.** In the real corners of an ultrawide the bars would be 1,700 pixels from the crosshair. At 720 lines the small numbers are 7 pixels high, which is the smallest the block font can do.

## 6. The icons

Icons are DDS textures. *Decided.* The thirteen for this design exist, in [Art/Hud](Art/Hud/README.md):

![The icons](Art/Hud/icons.png)

- **One file for each icon, and not an atlas.** They become the layers of one texture array, as the effect textures do ([ADR-027](ADR/ADR-027-effect-textures.md)). An atlas saves nothing here, bleeds between neighbors in the small mips, and needs a table of where everything is.
- **128 × 128, `BC4_UNORM`, one channel, 8 mips,** 11,084 bytes each and 141 KB for all. That is the format the game's own reader already takes. The largest icon in a slot is 58 pixels at 1080 lines and 116 at 2160, so 128 is enough. Only the portrait is larger, 110 pixels, and at 2160 lines it is a little soft.
- **The color is on the vertex.** One file serves bright, dim, cyan and lime. The portrait has two colors and is therefore two files, armor and visor.
- **They go in `VectorDawn/Assets/Hud/`,** a new folder for `.dds`. The project rules allow `.dds` in `Assets/Effects` only, so this takes a line in `AGENTS.md`, one in `Build/CheckProjectFiles.py` and a test. Putting them in `Assets/Effects` needs no rule, but the effects have to share one size and the icons have another.
- **If they cannot be read,** the slots show their keys and the bars their colors. The game stays playable.

## 7. How it was built

All five steps are done. Step 1 is ADR-050, and the others are ADR-051.

| Step | What | Size |
|---|---|---|
| 1 | Icons in the overlay pipeline: a texture array, a place in it and a layer on each vertex, both shaders, the loader, the new folder | New GPU code. A vertex grows from 12 to 24 bytes, a frame's buffer from 295 to 590 KB. Still one draw |
| 2 | The bars with the portrait, the credits, the slots and the order line | Mostly `Hud.cpp` and `OrderGuide.cpp`. Nothing new from the server: energy, owned modules and the recharge are there once the modules are merged |
| 3 | The minimap | A second texture for the overlay, 512 × 512 texels of one byte, made from the heights when the land loads |
| 4 | The mark over the site, the banner and the prompt | As step 2 |
| 5 | The wedge and the target's bars | As step 2: the hit event already carries its direction and its layer, and the snapshot already carries every soldier's shield and plating |

The busiest picture here is about 2,500 vertices of the 24,576 there are. Each step can be played on its own. Step 2 waited for the modules, because both change the same files.

**The font stays the block font.** It fits the facets, and it is what the pictures show. A real font would be one more DDS texture through step 1's path, and the letters would cost 6 vertices each and not 57. It is worth it when the game has sentences to show, such as chat or descriptions. A font under a license needs the owner's approval (`AGENTS.md`, R14).

## 8. For when others play too

The target's bars tell more than the game does now. Against other players that may be too much, and it is worth asking again then.

## What was and was not checked

The pictures were drawn at three sizes and looked at beside the mood board. The icons were decoded from their files with the generator's own decoder, not by the game or a GPU. The hit event and the snapshot were read in the code for what step 5 needs. Not checked: anything in motion, how it reads in a real fight, and how it looks on the owner's screen.
