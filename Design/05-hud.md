# Vector:Dawn — The HUD

What the player sees over the picture: where it is, what it means, and how it is built. Asked for by the owner on 2026-12-22, with Earthrise's HUD as the example for how one can work, icons as DDS textures (*Decided*) and the art in line with the [mood board](Art/Style/MoodBoard.jpg) (*Decided*).

It uses the statuses of the [design foundation](00-foundation.md). Everything here is *Proposed* unless marked otherwise, and every size is a first guess to be tuned on a screen. Nothing of it is built. The pictures are mockups, drawn over the game's own land and models; how they were made is in [Art/Hud](Art/Hud/README.md).

![A fight at an outpost](Art/Hud/fight.png)

## 1. What it has to do

Earthrise's HUD serves a game of many abilities, chat and guilds, where the player looks at the interface as much as at the world. Vector:Dawn is won with the crosshair. So its *order* is taken over and its *amount* is not.

1. **The eye stays in the middle.** What changes in a fight is at the crosshair or straight below it. What changes once in a minute is at the top.
2. **Marks before words** (style guide, section 10). A word is for a name: which site, which order.
3. **Nothing over an enemy.** *Decided*, in the style guide.
4. **A color means one thing,** as it does in the world.

## 2. What is taken from Earthrise

| In Earthrise | Here | When |
|---|---|---|
| Bars at the top left with a portrait | The bars, but at the bottom middle, 460 pixels under the crosshair and not 830 away. No portrait: one soldier has nothing to tell apart | Now |
| Slots with an icon and a key | Five: two weapons and three modules | Now |
| Bars around the slots | One, the energy, cut into dashes | Now |
| Banner for system messages | How an order ended and what it paid | Now |
| Round minimap | A compass strip at the top. It gives the direction without taking the eye to a corner | Now, and a map later |
| Second row of slots | Nothing to put in it: a loadout is seven things | Not at all |
| Chat with tabs | Needs other players | Later |
| Experience bar | Needs XP, which waits for the rest of the arena | Later |
| Metal frame around the picture | Covers the world and says nothing | Not at all |

The same fight laid out as Earthrise does it, with our marks and colors, to compare:

![The Earthrise layout](Art/Hud/earthrise.png)

It is a good layout for a game with groups, and its weak point here is measurable: to see that the shield is gone the eye travels about 830 pixels up and to the left, away from who is shooting.

## 3. The parts

Sizes are pixels in a picture 1,080 lines high.

### The base, bottom middle

A dark mass that stands on the lower edge of the picture, with a leaning middle and two lower wings, as the buildings do. 904 wide and 98 high. It covers the soldier's boots and no more.

- **Middle: shield, plating, energy.** An icon, a bar and a number each. The shield is cyan and the plating amber, as the bars are now. Energy is pale and cut in three, because a dash costs 40 of 120: **a bright piece is a dash you have**, a gray one is still filling.
- **Left wing: the two weapons.** The one in hand stands higher under a pale edge. The small mark beside each says what it is good against, a shield or plating. That is the one rule the fight turns on, and nothing on the screen teaches it today.
- **Right wing: the three module slots.** Icon and key. An icon goes dim while it cannot be used, and a line along the bottom fills until it can, whether it waits for energy or for its own recharge. A slot with nothing bought is an empty plate. The keys are those of the change that sells the modules: Q for the dash (40 energy), R for Overcharge (no energy, 20 seconds to recharge) and F for the jump jet (50 energy). The slots replace the text lines that change draws under the credits.

![The base in four states](Art/Hud/states.png)

When the shield breaks, its bar flashes white. It flashes red today, and red is the Apocrypha's (style guide, section 5).

### At the crosshair

The crosshair and the hit marks stay as they are ([ADR-022](ADR/ADR-022-hud-overlay.md)). Two things are new:

- **Where a hit came from.** A wedge 130 pixels from the middle, on the side of whoever fired, for a second. Cyan when the shield took it and amber when the plating did.
- **What is left of who you hit.** Two thin bars 44 pixels below the crosshair, for a second and a half after a shot of yours lands. In the picture the shield is gone, which is the moment to change weapons. They show at a fixed place, only after a hit and never by aiming, so they point nobody out.

### The top

- **Compass.** 560 wide, 120 degrees of the horizon, with the hub and the order's site on it. A place out of its reach waits at its end with an arrow to turn by. It replaces the hollow mark at the edge of the picture. No enemies on it, ever: finding them is the scanner's work.
- **Order line.** The order's mark, its name, and one red mark for each enemy still standing. The marks replace "4 STANDING" and the separate row above it. Without an order the line is not there; "NO ORDER" goes. Once the site is cleared it shows the emblem and RETURN TO THE HUB.
- **Credits,** top left, always. They count up when an order pays, as now.

![On the way to a site](Art/Hud/way.png)

### In the world

The order's mark over the site with the distance under it, or the emblem over the hub on the way home. It floats over the tower and not at two meters, so that the site itself is not behind it.

### For a moment

- **Banner,** 236 from the top, four seconds: ORDER COMPLETE with the pay, or ORDER FAILED. A failed order has a pale edge and not a red one.
- **Prompt,** 96 below the crosshair: a key and what it does.

![An order is paid](Art/Hud/paid.png)
![At the terminal](Art/Hud/terminal.png)

### What goes

The deaths at the top right. Dying fails the order and the terminal already counts failed orders. In the arena on F8, where waves are fought, the wave and the deaths stay as they are.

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

Everything scales with the picture's height, down to half, as now, and hangs from the middle or a corner. Checked at 1280 × 720, 1920 × 1080 and 3440 × 1440:

![3440 by 1440 and 1280 by 720](Art/Hud/sizes.png)

On a wide screen the base and the compass stay in the middle and do not spread to the corners. At 720 lines the small numbers are 7 pixels high, which is the smallest the block font can do.

## 6. The icons

Icons are DDS textures. *Decided.* The eleven for this design exist, in [Art/Hud](Art/Hud/README.md):

![The icons](Art/Hud/icons.png)

- **One file for each icon, and not an atlas.** They become the layers of one texture array, as the effect textures do ([ADR-027](ADR/ADR-027-effect-textures.md)). An atlas saves nothing here, bleeds between neighbors in the small mips, and needs a table of where everything is.
- **128 × 128, `BC4_UNORM`, one channel, 8 mips,** 11,084 bytes each and 122 KB for all. That is the format the game's own reader already takes. The largest icon is 58 pixels at 1080 lines and 116 at 2160, so 128 is enough.
- **The color is on the vertex.** One file serves bright, dim, cyan and lime.
- **They go in `VectorDawn/Assets/Hud/`,** a new folder for `.dds`. The project rules allow `.dds` in `Assets/Effects` only, so this takes a line in `AGENTS.md`, one in `Build/CheckProjectFiles.py` and a test. Putting them in `Assets/Effects` needs no rule, but the effects have to share one size and the icons have another.
- **If they cannot be read,** the slots show their keys and the bars their colors. The game stays playable.

## 7. What it costs to build

| Step | What | Size |
|---|---|---|
| 1 | Icons in the overlay pipeline: a texture array, a place in it and a layer on each vertex, both shaders, the loader, the new folder | The only step with new GPU code. A vertex grows from 12 to 20 bytes, a frame's buffer from 295 to 492 KB. Still one draw |
| 2 | The base, the credits and the order line | Mostly `Hud.cpp` and `OrderGuide.cpp`. Nothing new from the server: energy, owned modules and the recharge are there once the modules are merged |
| 3 | The compass, the mark over the site, the banner and the prompt | As step 2 |
| 4 | The wedge and the target's bars | As step 2: the hit event already carries its direction and its layer, and the snapshot already carries every soldier's shield and plating |

The busiest picture here is about 2,400 vertices of the 24,576 there are. Each step can be played on its own. Step 1 gets the decision record, and the HUD starts after the modules are merged, because both change the same files.

**The font stays the block font.** It fits the facets, and it is what the pictures show. A real font would be one more DDS texture through step 1's path, and the letters would cost 6 vertices each and not 57. It is worth it when the game has sentences to show, such as chat or descriptions. A font under a license needs the owner's approval (`AGENTS.md`, R14).

## 8. Open questions

1. **The layout.** Bars under the crosshair, as proposed, or at the top left as in Earthrise?
2. **The target's bars.** They help a player learn when to change weapons. They also tell more than the game does now, and against other players that may be too much.

## What was and was not checked

The pictures were drawn at three sizes and looked at beside the mood board. The icons were decoded from their files with the generator's own decoder, not by the game or a GPU. The hit event and the snapshot were read in the code for what step 4 needs. Not checked: anything in motion, how it reads in a real fight, and how it looks on the owner's screen.
