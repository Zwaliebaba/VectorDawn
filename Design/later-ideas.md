# Vector:Dawn — Ideas for later

Ideas the owner wants kept and not built yet. **Nothing here is design authority, and no code may rest on it.** An idea leaves this file when a numbered document takes it up.

*Decided* and *Proposed* below describe the design as it stands in the other documents. What this file adds is marked *Suggested*.

## Equipment, inventory and map

**The request** (owner, 2026-12-22): "this is also really nice to track, not to implement yet, but also lets not forget. This will increase the protection and the map is also great." It came with three screenshots of Earthrise: an equipment window, an inventory and a world map with a minimap. "Increase the protection" is read here as armor pieces that raise how much a character can take.

Only the mechanics are taken. Earthrise's artwork, window layouts and names are not, and the screenshots are not in this repository.

| Idea | Fits the design? | Earliest step it belongs to |
|---|---|---|
| World map | Yes | The first outing, with orders |
| Minimap | Partly: it must not show enemies | After the world map |
| Equipment window | Yes, for the loadout as designed | The rest of the arena, which has "loadout screens" |
| Armor pieces that add protection | Clashes with the frame and the time to kill | Economy, with chassis and parts |
| Inventory | Yes | Loop, when there is something to carry |
| Insurance | Clashes with full loot | Not recommended |

All of them need text, a pointer and a panel over the picture. The hub terminal needs the same three first ([the first outing](04-first-outing.md), section 4), so these windows should reuse what it builds.

### Equipment window

**Seen:** a figure with five armor slots (head, torso, arms or hands, legs, feet), three slots at the other side with a rifle in the first, four quick slots on function keys, a column of character values, a slider between two factions, and buttons to insure and to repair everything.

**Fits.** The loadout is the class: one frame, two weapons, three modules, one consumable, under a power budget (*Proposed*, [combat and the arena](02-combat-and-arena.md), section 6). That is seven things to show, and the power budget is the number that matters most on the window. Condition belongs there too. The design changes a loadout only at a fabricator, so in the field the window shows and does not swap.

**Clashes: armor pieces.**

- **The frame already is the armor.** It sets shield, plating, speed and energy. Five armor slots would be a second system for the same thing.
- **More protection means longer fights.** Killing in 3–5 seconds is *Decided*. With a fifth more shield and plating, the most the flat gear curve allows, a heavy frame takes 6.2 seconds with energy only, 5.8 with kinetic only and 5.0 with both, by the same sums as section 4 there. Anything more than that leaves the band altogether.
- **Percentages hide the rule.** The screenshot has an armor percentage, a threshold and three kinds of negation. "Bolts break shields, slugs break plating" only works while a player can predict what a shot does.
- **More pieces, more goods.** Five pieces for two frames in three tiers is 30 goods, of fewer than about a hundred for the whole first release.

*Suggested:* make the pieces parts of the frame. The frame is the chassis and helmet, chest, arms and legs are its part slots, as the foundation already proposes for a rifle (section 5.4). A piece adds points of plating and pays for them in speed, energy or power budget, and all pieces together stay within the 20%. Protection becomes a choice and not a ladder. Whether pieces show on the body is an art cost to settle then, because other players have to see what they are shooting at.

**Clashes: insurance.** Loss is what keeps fabricators in work, and it is already priced at 20–30 minutes of income for a standard loadout (*Proposed*). Insurance softens the same blow a second time.

**Clashes: the faction slider.** One line between two sides cannot show the independents, or the two layers of standing (*Decided*, foundation, section 5.2). Two reputations and one contribution record need their own display.

**Repair everything** fits as a convenience, but repair lowers an item's maximum condition for good (*Proposed*). The button has to say so.

### Inventory

**Seen:** a scrolling grid of equal squares with tabs (all, weapons and devices, armor, and more), and a money count.

**Fits.** The patrolled band drops carried cargo and keeps equipped gear (*Proposed*, foundation, section 5.2). Two separate windows show exactly that line, and *suggested:* the inventory says what would be lost if the player died here. The same grid serves the vault and a fallen body. With so few goods, three or four tabs are enough.

**Not decided yet:** what limits a pack. The hauler rig "carries more", so there is a limit, but no document says whether it is slots or weight. *Suggested:* slots, because they are read at a glance and the vault has a fixed size too. An order's case is never in the pack; it is carried openly and slows its carrier.

The arena leaves out loot and the death rules, so before the Loop step this window would be empty.

### World map and minimap

**Seen:** a map of the whole island drawn as shaded relief in one color, with the place's name, coordinates, a button that finds the player and one for options. A round minimap in the corner shows north, the player, two markers and zoom buttons.

**Fits, and is the cheapest of the three.** The ground is a height file the game already loads, so the map can be drawn from it and never goes out of date. *Suggested:* show it as the wireframe hologram in the environment concept, which makes it ours. For the outing it needs the hub, the player and the active order's site.

**Clashes to avoid.**

- **No enemies on either map.** The server sends only the enemies the character can see (*Proposed*), and revealing the rest is what the scanner module is for.
- **Salvage sites are found, not listed.** They move so that the same walk is not the same twice (*Proposed*). A map that marks them all undoes that. Sites a player has visited could stay marked until they run dry.
- **Who holds a territory** can be shown, since its lights already tell everyone.
- **A minimap pulls the eye from the crosshair** in a game about aim and visible front lines. *Suggested:* build the map first, then try a compass strip at the top of the picture before a round minimap.

## Questions for when this is taken up

1. Are armor pieces a trade-off inside the frame, as suggested, or a real increase in protection? The second reopens the time to kill.
2. Is a pack limited by slots or by weight?
3. Round minimap or compass strip? *Answered* on 2026-12-22: a minimap, without enemies on it. See the [HUD design](05-hud.md).

## Source

The three screenshots, and the video the owner linked, ["Earthrise Gameplay - First Impressions" by Taldren](https://www.youtube.com/watch?v=TfGuVyzj9QM). **Only the video's title and maker could be read.** It has not been watched and its captions could not be fetched, so nothing above comes from it. One caption is legible in the map screenshot ("of cool except it doesn't really work if you're up in the corner"); what it refers to is not clear from the picture.
