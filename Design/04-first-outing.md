# Vector:Dawn — The First Outing

This document specifies the step after [the MVP](03-mvp.md): one player walks out of a hub, carries out an order on a real piece of landscape against enemies that do not all fight alike, and comes back to be paid. It is the first slice of the arena in [combat and the arena](02-combat-and-arena.md), cut so that one person can build it and play it alone.

It uses the same statuses as the [design foundation](00-foundation.md): **Decided**, **Proposed** and **Open**. Everything here is *Proposed* unless marked otherwise, and all numbers are starting hypotheses.

## 1. Where it stands

**The arena is already the PvE step.** *Decided, in the foundation.* It has generated orders, five enemy types and a landscape half a kilometer across. It is also for up to eight players, with four weapon families, seven modules, skills, and tests that need six people. That is too much to build before learning whether the core of it works.

So the arena is split in two. *Decided.* **The outing** comes first and is solo. **The rest of the arena** follows and keeps every decision and every test it has now. Nothing is dropped and the order of the foundation's steps does not change.

**The MVP is closed,** after four play tests ([how it ended](03-mvp.md#how-it-ended)). The strength of the orders takes its numbers from that test, and is marked **MVP** in section 4.

## 2. The question it answers

**Does a player choose to take another order, because the next one plays differently?**

Missions and landscapes are both needed for that, and neither is enough. The MVP has one enemy type and nothing to gain or lose. More ground and a list of objectives would spread the same fight over a larger map. Four things have to be there together, in this order of importance:

1. **Enemies that ask different things of the player** (section 3).
2. **Orders that change the shape of a fight,** and not only its place (section 4).
3. **A landscape that offers a choice of approach** (section 5).
4. **A reason to go back out** (section 6).

The first is the cheapest to test and is built first, on the ground the MVP already has.

## 3. Enemies

### Two kinds that pull against each other

Soldiers hold at range and shoot, so the answer to them is cover. The second kind has to punish cover, or it is the same enemy in another skin.

**The second kind is the misprint, and it comes next to the soldiers and not instead of them.** *Decided.* The soldiers stay human-shaped, because they are the rehearsal for fighting players. The first misprint is one melee rusher, the runner. It is tried as a plain box before anything is modeled. *Decided.*

| | Rifleman | Runner |
|---|---|---|
| Fights at | 25 m, from cover | Contact |
| Layers | Shield over plating, as the player | 60 points of plating, no shield |
| Best answer | Pulse rifle, then autorifle | Autorifle |
| Speed | 5.5 m/s, 7.5 sprinting | 8.5 m/s, faster than a sprint |
| Takes | The paths a player can take | Straight over ridges and cover |
| Comes | In twos and threes, holding a place | In packs of three to five |
| Teaches | Use cover, break the shield | Leave cover, turn, dash |

**What the numbers give.** At perfect accuracy the autorifle kills a runner in 0.7 seconds and the pulse rifle in 1.2. A pack of four that starts 40 meters out arrives in 4.7 seconds. Four runners take the autorifle about 3 seconds without a miss, so at half accuracy one or two reach the player. Running away does not work and a dash does.

**The strike.** 20 kinetic points at up to 2 meters, once a second, after a wind-up of 0.4 seconds that can be seen and dashed away from. Three runners on a player who does nothing kill in about four seconds, which is inside the decided band.

**Mixing them is where the fight is.** A marksman or a rifleman pins the player and a pack flushes them out. Misprints attack everyone (*Decided*), so a player can also lead a pack into a garrison. That costs nothing to build, because it follows from the rule, and it is the kind of situation the foundation wants the game to make for itself.

### Their own identity

**Misprints look like failed prints, and not like insects.** *Decided.* Giant bugs were considered. Armored soldiers against bugs is Starship Troopers and Helldivers 2, and the setting already has a better answer: a misprint is what a fabricator makes when the pattern is damaged and nobody stops it.

- **Faceted, machine-like bodies**, *Decided*, in the same plates and dark slabs as everything else on Tessel.
- **The runner is a soldier's pattern gone wrong.** *Proposed.* It runs low on all fours. One arm is too long, a shoulder plate is printed three times, and where the visor should be the helmet is closed. The player recognizes their own armor in it, and that says what it is without a line of text.
- **It is told apart by its outline.** A soldier stands and a runner is waist high. Nobody should have to read a color to know which of the two is coming.
- **Every error is a printing error:** repeated, stretched, mirrored, left out or fused with the wrong thing. No flesh, no wounds, no nest. They come out of an abandoned fabricator, and a pack's source is a place on the map.
- **Their light is a weak, flickering white.** Green, red, cyan and amber are already taken by the player, the enemy, shields and sparks. White belongs to no side, and neither do they.

### What a misprint costs

| Part | Today | What the runner needs |
|---|---|---|
| Rig | One skeleton of 20 bones | The same skeleton with other proportions, if running on all fours looks right on it. That is tried before a new one is made |
| Model | The soldier | The soldier's parts, bent, repeated and stretched. Less work than a new creature |
| Clips | 14 for the soldier. All of them are upright, so none carries over | Five: idle, run, strike, flinch, death |
| Animation | Layers an upper body over legs | Simpler: full-body clips, no layers and no aiming |
| Uneven ground | Feet follow the clip | The body tilts to the slope and the gait follows the distance covered. No foot placement. Hands and feet that slip a little suit a body that came out wrong |
| Hit volume | Two boxes that do not turn, and only the feet are remembered for rewind | One box 1.2 m square and 0.9 m high. A body about as wide as it is long needs no turning, so rewind works as it is. A long body would not |
| Damage | Everyone has the light frame's shield and plating | Strength per kind |
| Attack | The two rifles | An instant weapon with a reach of 2 meters, through the same hit test as every shot |
| Movement | Everyone moves by the player's rule | A rule of its own for slopes and cover, on the server only. A client never predicts a runner, so prediction is not touched |
| Mind | Fights from a ring at 25 m, shooting | A new and smaller one: close in, spread around the target, wind up, strike |
| Network | Every other body is drawn as a soldier | One more byte per body, for its kind |

The model is the expensive part and the box shows whether it is worth making. **If the box does not make the fight better, the model will not either.**

### After the runner

**The marksman** is second: a rifleman with the marksman rifle, longer ranges and a visible aim before the shot. It reuses the soldier entirely and costs one weapon. **The heavy** waits for the heavy frame and the barrier, and **the brute** for a second misprint model. Both come with the rest of the arena.

A soldier needs two behaviors it lacks. It has to **guard**: stay at its site until it sees or hears a fight, chase no further than about 60 meters, then go back. And it has to **use cover**, which it can only do if the landscape tells it where cover is (section 5).

## 4. Orders

Missions are the orders of combat and the arena, section 10: generated from templates, never written by hand. *Decided.* Of the four kinds the outing builds two.

| Kind | In the outing | Why |
|---|---|---|
| Clear | Yes | The player attacks and chooses the approach. It uses garrisons, which territory needs later |
| Recover | Yes | The opposite rhythm: reach an object, then get home with it. The way back is the fight |
| Hold | Later | The cheapest to build, because the MVP's waves are most of it. For that reason it is also the closest to the fight already tested, and proves the least |
| Hunt | Later | Needs a target that moves around the map, and a stronger variant |

**Clear.** Defeat the garrison of a site. It counts as done when the last of the garrison falls and the site's light turns green.

**Recover.** Take a case from a site and carry it to the hub. The carrier cannot sprint and can still shoot and dash. Lifting the case raises the alarm: a pack is released from an abandoned fabricator and crosses the player's way home. Putting the case down is allowed, and sometimes right. *Built on 2026-12-25 ([ADR-097](ADR/ADR-097-recover-orders.md)):* near the hub only, and only at sites with a fabricator ahead on the way home, because a pack that comes from behind was measured to reach nobody.

**Where an order is taken.** At a terminal in the hub, a machine like a cash dispenser that the player walks up to. *Decided.* *Proposed:*

- **One terminal does everything the hub has to do.** It shows the board, pays out, and sells the quartermaster's modules (section 6). There is no quartermaster to model, animate or give lines to, and a machine that issues orders suits the Canon.
- **It works within two meters and on one key.** A panel opens over the picture, the mouse moves a pointer instead of the camera, and the same key closes it. The game does not pause, because a server with more players could not. The hub is safe in the outing, so nothing is lost by standing still.
- **The server decides.** The client asks for an offer or a module, and the server checks that the player is at the terminal, that the offer still stands and that the money is there.
- **It is a box with a lit panel first** and a model later. Its light is lime and can be seen from anywhere in the hub, so that it needs no marker.
- **Pressing on happens in the field** and is a prompt there, not a second terminal (section 6).

What this gives up is hearing of an order anywhere else. That is right for one player; with eight at one terminal, a second one is a copy.

**How an order is made.** Three offers stand on the board at any time, never two for the same site. An offer is a kind, a site, a strength from 1 to 5 and a reward. The strength buys enemies from a budget: a runner costs 1, a rifleman 2, a marksman 3.

| Strength | Budget | For example |
|---|---|---|
| 1 | 4 | Two riflemen |
| 2 | 6 | Two riflemen and two runners |
| 3 | 9 | Two riflemen, a marksman and two runners |
| 4 | 12 | Three riflemen, a marksman and three runners |
| 5 | 16 | Four riflemen, a marksman and five runners |

**MVP:** the budgets assume that one player can fight about three riflemen at once. The largest wave that still felt fair in the MVP replaces that guess. A garrison stands in groups, so that a good approach meets them one group at a time.

**Every offer differs from the last.** The board never offers the kind, the site and the mix of enemies of the last two orders again. Without that rule random offers repeat often enough to be noticed.

**One near, one further, one far.** *Proposed.* Since 2026-12-24 there are twenty sites, and the board always has one order up to 360 meters from the hub, one up to 650 and one beyond. Near orders have strength 1 to 3, the middle ones 2 to 4 and the far ones 3 to 5, so the hardest fights are a walk away ([ADR-092](ADR/ADR-092-sites-nests-and-woods-on-the-wide-land.md)).

**Stop the printer.** *Decided on 2026-12-24,* by Stefan: islands that only a jump gate leads to, each with a task of its own that is found nowhere else, and the printer's island first. A second kind of order, `Shutdown`, is never on the board. Walking into the hub's gate takes it. On the island a printer makes runners without end, and slower with each of its three feed lines that is cut. A line is cut by standing at it for four seconds. When all three are cut the order is done, and it pays when the player walks back through the island's gate, which is always open. Leaving earlier, or dying, fails it. *Proposed:* bringing home an order from far out earns one trip, up to nine, and the first is a gift ([ADR-094](ADR/ADR-094-the-printer-island.md)).

**Start the generators.** *Decided on 2026-12-24,* by Stefan, as the second island's task. A third kind of order, `Restart`, is taken in the same way: the hub's gate leads to the two islands in turn. Here the gate goes dead behind the player, and opens again once three generators run at the same time. A generator is started by standing at it for three seconds, and shut off by any soldier who stands at it for three. A station in the middle stands up soldiers for as long as the gate is dead, and every other one of them goes for the generators and not for the player. Once the gate is open it stays open, and walking through it pays. *Proposed:* all the numbers ([ADR-096](ADR/ADR-096-the-gate-island.md)).

**A nest has misprints only.** *Proposed.* Four of the sites are abandoned fabricators that still print. Their orders bring 3, 4, 6, 8 or 10 runners in packs of at most four, each around its own side of the fabricator, and a pack comes when the player is 30 meters off. There is nobody to take cover from, so it is the fight that asks for the opposite of the soldiers'.

**Length.** An order takes five to eight minutes: 30 to 80 seconds of walking each way and three to five minutes at the site. The time limit is fifteen minutes and is there to end an abandoned order, not to press the player. The sites that came on 2026-12-24 lie further out: a run there takes 57 to 197 seconds, and nine of the twelve take longer than 80.

## 5. The landscape

### Drawn as lines, built by a script

**The land is drawn by hand as lines, a script builds the rock from them, and it is corrected by hand.** *Decided* on 2026-12-22. This replaces the earlier decision to sculpt all of it by hand. Someone still decides by eye where a pass, a ridge and a view are, and moving one no longer means repairing the sculpting around it.

This replaces the MVP's computed ground. [ADR-008](ADR/ADR-008-computed-terrain.md) foresaw it: ground that is authored needs a file format and a baker, and an ADR in its place. That is [ADR-033](ADR/ADR-033-sculpted-ground.md). The rest of this list is *Proposed*.

- **The editor is Blender.** Ridges, paths, the coast and the far mountains are lines and markers in [Layout.blend](Art/Landscape/Layout.blend), and [build_landscape.py](Art/Blender/build_landscape.py) builds the ground from them. The mesh that is corrected by sculpting is the game's own grid, one vertex for each height, so what is sculpted is what is walked on. The export refuses a vertex that was pushed sideways, because a heightfield cannot hold an overhang.
- **The file is a grid of heights,** 257 by 257, as 16-bit steps of 2 millimeters, which covers 131 meters from lowest to highest. That is 132 KB for a piece of land. It names its size and spacing, and nothing in it depends on Blender, so another editor can take over later.
- **Places are marked in the same scene.** The hub, the pads and three abandoned fabricators, where misprints come from, are named markers, exported to a small table next to the heights.
- **The server and the client each load the file,** and the server sends its checksum when a client joins. A client with other ground is refused. Computed ground could not differ between the two; loaded ground can.
- **One key reloads the ground** in a development build and starts the session again. Sculpting without walking it at once produces land that looks good from above and plays badly.
- **A script checks every export:** each pad can be reached on foot, and how many towers are seen from the hub. The map's script also says how long each run takes.

This does not conflict with the decision that sites are placed by the system and never built by hand. The geography is sculpted and fixed, as it is for a Dawn (*Decided*). What stands on it is placed.

**What it costs.** The foundation asks for content that is systemic and not authored, because one person has to make it. The first release's 4 km² is about fifteen pieces of this size. The lines are quick to move and the script does the rest, but someone still has to judge every piece at eye level and correct it by hand. So the hours that takes are written down for the first piece, and multiplied by fifteen before a second one is started.

**It looks larger than it is.** *Decided.* 512 meters can be walked on for now. Around it lies far land that is only looked at: sea to the west, mountains to the north and the Canon's capital on the skyline, in the [art brief](Art/ArtBrief.md), section 9. The 2 km of the first release follow when the outing is fun. *Since 2026-12-23* a kilometer each way is walked on ([ADR-082](ADR/ADR-082-the-walked-land-reaches-a-kilometer.md)), and since 2026-12-24 eight more pads and four nests stand on it (ADR-092).

### The first piece of land

![Map of the proposed proving ground](Art/Landscape/map.png)

![Six views at eye level](Art/Landscape/views.jpg)

The [map](Art/Landscape/tools/preview.py) is drawn from the ground the game has. Red ground is steeper than 40 degrees. The views are a mock-up and not the game. They were made outside the repository.

- **512 meters square,** as combat and the arena proposes: 256 by 256 cells at the present two meters.
- **One hub and eight pads.** *Proposed.* A session puts a site on five of them, picked by the server from a seed that it sends to the client when it joins. The map is learned; what stands on it changes.
- **Ridges make the choices.** Two passes lead north, and the ridge between them hides one from the other.
- **The front line is visible from home,** as the foundation asks. Each site has a tower 22 meters high whose light shows who holds it. From the hub seven of the eight pads would show theirs.
- **Every pad can be reached on foot.** The script checks this with the rule the soldiers walk by. Runs from the hub take between 30 and 76 seconds.

### What stands on a pad

A site is a **kit**: a table of boxes with places for a garrison, a case and cover. The system turns a kit by quarter turns and mirrors it, which gives eight versions of each and keeps every box on the axes, so the collision the MVP has is enough. Three kits make 24 sites: a relay, a depot and an outpost. A fourth, the nest, stands only on markers of its own. Their boxes get real models later, one shape at a time. **Every piece to be modeled, with its size, is in [the art brief](Art/ArtBrief.md).**

A kit marks its own cover: each low wall names the places behind it. The soldiers use those marks and nothing works cover out from the terrain. There are no interiors, because the camera, the collision and the soldiers would each need work for them.

### What the landscape needs from the engine

- **Slopes have to stop people.** Today a character runs up a slope of any steepness at full speed, so a ridge is scenery. A limit of about 40 degrees goes into the shared movement rule, which the client predicts with. Without it none of this section means anything. A runner ignores the limit, and that is what makes a ridge safe from soldiers and not from misprints.
- **Soldiers have to find a way.** They walk straight and sidestep, which fails at the first ridge. A search over the two-meter grid, with steep and covered cells closed, is enough.
- **No streaming and no levels of detail yet.** The ground is 131,072 triangles against the MVP's 31,250, and 11 MB of vertices as they are stored now. That is expected to be drawable whole. It is measured, and the machinery for scale stays in the Loop step.
- **Fog has to thin out.** At today's setting about 70% of the picture at 500 meters is fog, which hides the towers. They are lights, and may be fogged less than the ground.

## 6. Why go back out

**The order pays at the hub, and not at the site.** *Decided.* An order is complete when the player walks back in. Dying fails it, which combat and the arena already says of a party that is wiped. The player reappears at the hub with everything they carried, as decided for the arena, and has lost the order and its pay.

**Pressing on.** When an order's task is done, the player may accept one more from the field, at a higher strength. Both are paid at the hub, or neither. One extension, not a chain. *Decided.* The second pays one and a half times its usual reward. *Proposed.* It asks the question the whole game rests on, whether to go home now or risk it, with no loot rules built.

**Money buys ways to fight, not strength.** The quartermaster sells two modules in the outing, through the terminal. *Decided*, except that it is through the terminal, which is *Proposed*. Which two, the prices and the pay of 100 for each point of an order's strength are *Proposed*:

| Module | Price | What it changes |
|---|---|---|
| Overcharge | 400 | Stand and trade where the shield would have run out |
| Jump jet | 800 | Ridges and high cover become ways in |

Dash is owned from the start. A frame has three slots, so all three fit and nothing has to be chosen yet. Choices between modules arrive with the rest of the arena.

This is thin on purpose, and it runs out: after about six orders both are bought. Then only the orders themselves can bring a player back, which is exactly what section 2 asks.

**XP and skills wait** for the rest of the arena. *Decided.* Skills give modest bonuses, and they would hide whether the orders hold up without them.

**The save is one file on the server:** money and owned modules. It can be wiped, as decided for the arena.

## 7. What is in and what waits

| Area | The outing | The rest of the arena |
|---|---|---|
| Players | One, over localhost as in the MVP | Up to eight, a server executable, parties, contested orders |
| Ground | 512 m, one hub, eight pads, three kits | More kits, real models |
| Orders | Clear, Recover | Hold, Hunt |
| Enemies | Rifleman, runner, marksman | Heavy, brute |
| Frame and weapons | Light; pulse rifle, autorifle. Only the marksman carries its rifle | Heavy frame; marksman rifle and scatter caster for the player |
| Modules | Dash, overcharge, jump jet | Barrier, ward, scanner, drain |
| Progression | Money | XP and skills |
| Interface | Numbers and short texts, one terminal | Loadout screens |
| Network | Unchanged | The line-of-sight filter, anti-cheat |

**Text enters the game here.** The HUD has none ([ADR-022](ADR/ADR-022-hud-overlay.md)), and a price cannot be drawn as tally marks. Windows can draw a font into a texture at start-up, so it needs no new dependency, and it gets its ADR when it is built.

## 8. Build order

Each step can be played, and each can end the work early.

1. **The runner, as a box, on the MVP's ground.** Waves mix riflemen and runners. *Continue when a mixed wave is better to fight than riflemen alone.* If it is not, the behavior changes before anything else is built.
2. **The ground.** The height file, the export from Blender and the reload key, a first rough sculpt, the slope limit, path finding, one kit, a garrison that guards and uses cover. The player walks out and attacks. *Continue when the same garrison is attacked from two directions by choice.*
3. **Orders.** The terminal with its panel and pointer, the board, Clear and Recover, markers, text, the walk home, pressing on, the other two kits.
4. **The reason.** Money, the two modules, the marksman, the save.
5. **The model.** The runner's body, made from the soldier's, and its five clips. A first version is made ahead of step 1 ([preview](Art/Model/runner_preview.png)).

If the outing has to shrink, it loses the marksman first, then the jump jet, then the third kit. It keeps the runner, both kinds of order and the walk home.

## 9. When it passes

1. **Another order, by choice.** The developer plays at least five in a row, on three different days. After the sixth there is nothing left to buy, so at least one of those evenings has to be played with both modules owned.
2. **The enemies are told apart by what they make you do.** In a mixed fight the player changes weapon and place, and not only target.
3. **The ground is used.** The same site is approached in more than one way across a week.
4. **Pressing on is a real choice.** It is taken between a quarter and three quarters of the time. The run report counts it.
5. **The server keeps its pace.** Thirty steps a second with 24 enemies awake.

One person's judgment is weak evidence, and the developer is the worst judge of their own game. **The outing is therefore also the first build to hand to someone else:** three to five people, each on their own machine, no network needed. It asks them for one thing, whether they took another order without being asked.

## 10. Risks

| Risk | Why it matters | Mitigation |
|---|---|---|
| Two orders and five sites get old | Generated variety is often the same thing in another place | The board's rule against repeats; enemies and approach change the fight more than the place does. If it still gets old, that is the answer to section 2, and better learned here than with eight players |
| The runner is only annoying | Melee enemies that are faster than the player often are | A visible wind-up; a dash always escapes one strike; no slowing and no stunning, as for every module |
| Soldiers get lost or look foolish | Path finding, guarding and cover are the expensive kind of AI | Kits mark their cover; no interiors; step 2 has a single kit |
| A landscape built for a view and not for a fight | Ground is pleasant work and easy to overdo | It comes after the runner; the first sculpt is rough and is walked the same day; the boxes stay boxes until step 3 passes |
| Sculpted land does not scale to the island | Fifteen pieces by one pair of hands is a large share of the first release | The hours of the first piece are recorded before a second is started; the file format does not care whether a hand or a recipe made the heights |
| Solo tuning does not fit a group | An order fair for one is trivial for four | The budget scales with the party later; the outing does not claim to answer it |
| The outing postpones other players again | The riskiest test in the project moves further out | It shares the hit test and the network path. It has to stay small, and section 8 says what goes first |

## 11. Open questions

None for the owner. Claude models the runner, ahead of step 1 and not after it. *Decided.* If that test changes the runner, its model and clips change with it.

These are engineering decisions, recorded as ADRs when they are built: how a kind of enemy is described, the path search, text, and the terrain file, which replaces ADR-008.
