# Vector:Dawn — Combat and the Arena

This document specifies how a fight works on Tessel: the body, movement, weapons, modules and how shots are resolved. It also specifies the arena, which is the first thing built after the MVP: a small PvE proving ground where players complete orders against NPCs.

It builds on the [design foundation](00-foundation.md) and uses the same statuses: **Decided**, **Proposed** and **Open**. All numbers are starting hypotheses for tuning unless marked Decided, and every name for a weapon, module, enemy or place is a working name.

## 1. Decisions

Everything in this table is **Decided**.

| Area | Decision |
|---|---|
| Perspective and aim | Third person, as in the original brief. True aim, validated by the server |
| Movement | Grounded and weighty. Dashes and jump-jet bursts come from equipped modules and cost energy |
| Time to kill | 3–5 seconds of sustained accurate fire between equally geared players |
| Health model | A regenerating shield over plating that needs consumables to repair |
| Damage types | Two. Energy strips shields faster; kinetic breaks plating faster. Two weapon families of each |
| Shots | Mixed by weapon family: some hit instantly, others fire visible bolts with travel time |
| Friendly fire | Always on. Every shot can hurt anyone, and the law of the territory decides whether it is a crime |
| Input | Mouse and keyboard only for the first release |
| The first build | PvE first: players complete orders against NPCs for XP and money |
| Orders | Generated from templates, in four kinds: Clear, Hold, Recover and Hunt |
| Enemies | NPC soldiers, and misprints: failed, corrupted prints that belong to neither side |
| PvP in the first build | Emergent. Friendly fire is on, and no PvP mode is built |
| Support in the first build | The first build includes a support module, so that group fights are tested with one |
| Group fights | The arena has a go or no-go test of its own for a focused group fight (section 11) |
| Saves in the first build | Wipeable saves in simple files on the server. No accounts and no database yet |
| The arena's fate | It lives on as a proving ground in secured land, where fights cost nothing |

## 2. What combat has to achieve

Every rule below is meant to pass five tests. *Proposed.*

1. **Fair under full loot.** A player who dies can tell what killed them and what they could have done about it.
2. **Skill over gear.** Aim, movement and teamwork decide more than the tier of the kit.
3. **Readable in a crowd.** At 30 against 30 with friendly fire on, a player can tell friend from foe and a bolt from the background at a glance.
4. **Tolerant of real networks.** It plays fairly at the latencies a single region produces.
5. **Buildable by one person.** Few systems, each used twice. In particular, NPC soldiers and players use the same bodies, weapons and damage rules; only the brain differs.

## 3. The body

### Frames

The first release has two armor frames, light and heavy. *Decided, as a ceiling.* A frame sets the shield, the plating, the speed, the energy pool and the power budget for fitting. *Proposed:*

| | Light | Heavy |
|---|---|---|
| Shield | 90 | 120 |
| Plating | 110 | 160 |
| Run / sprint | 5.5 / 7.5 m/s | 4.8 / 6.5 m/s |
| Energy pool | 120 | 80 |
| Power budget | Smaller | Larger |

The light frame is fragile and has many tricks. The heavy frame is durable, carries more, and has few.

### Shield, plating and energy

**The shield regenerates; the plating does not.** *Decided.* The shield starts to refill six seconds after the last hit and is full four seconds later. Plating is restored only by a repair consumable, which takes about four seconds to apply. *Proposed.* Damage to plating therefore sticks, which is what lets a long fight end.

**Energy is the resource spent in a fight.** It pays for dashes, jump jets and active modules, and refills at about ten points a second. It is separate from the power budget, which limits what a frame can equip. *Proposed.*

**Hit volumes are boxes that match the blocky model:** head, torso, two arms and two legs. Hits to the head multiply damage to plating by 1.5. Shields absorb evenly, wherever they are hit. *Proposed.* The shield phase is forgiving and the finishing phase rewards precision.

### Movement

**Grounded and weighty.** *Decided.* A character reaches full speed in about a quarter of a second and cannot change direction in mid-air. It can sprint, crouch, jump and climb over low obstacles. There is no prone position and no cover that a character sticks to. *Proposed.*

**Burst mobility comes from modules.** *Decided.* A dash covers about six meters in a quarter of a second for 40 energy. A jump jet lifts about five meters for 50 energy. So a light frame can dash three times from a full pool and a heavy frame twice. *Proposed.*

## 4. Weapons

### One rule for both damage types

**Bolts break shields. Slugs break plating.** *Proposed.* Energy weapons fire visible bolts with travel time, and kinetic weapons hit instantly. That ties the two decided properties, damage type and shot behavior, into a single rule a player learns once.

It also gives a fight two phases. While shields are up, the incoming fire that matters is bolts, which can be dodged, so the opening is about movement. Once a shield is down, the finishing fire is instant, so the end is about aim and is decisive.

A weapon deals 125% damage to the layer it is good against and 75% to the other. *Proposed.*

### The four families

*Proposed.* Each damage type has a medium-range workhorse and one specialist. The energy specialist works close, where travel time does not matter. The kinetic specialist works at range, where an instant hit matters most.

| Family | Type | Shot | Best at | Handling |
|---|---|---|---|---|
| Pulse rifle | Energy | A stream of bolts at about 240 m/s (120 was too slow to land on a runner in the MVP's first play tests; a tunable) | Medium range, to about 40 m | Builds heat |
| Scatter caster | Energy | A burst of eight short-lived bolts | Close range, under 15 m | Builds heat quickly |
| Autorifle | Kinetic | Instant hits, automatic | Medium range; damage falls off past 40 m | Recoil and magazines |
| Marksman rifle | Kinetic | Instant hits, single shots | Long range, to about 120 m | Slow and precise |

The two families that come after the first release are an energy weapon with area effect and a kinetic weapon for close range.

**Heat and ammunition.** Energy weapons carry no ammunition. Firing builds heat, and an overheated weapon locks for a moment. Kinetic weapons use magazines, and ammunition is a fabricated good that has to be carried and bought. *Proposed.*

**True aim means little randomness.** The first shot goes exactly where the crosshair points. Sustained fire adds recoil the player can learn to control, rather than random spread. Damage is never rolled. *Proposed.*

**Long range is limited on purpose.** A slug does little to a shield, bolts are easy to dodge at distance, and shields regenerate. So nobody is killed from far away by a single player, and fights resolve at medium and close range. That suits a compact island, and it lowers the value of an aimbot.

### What the numbers give

Against a reference weapon that deals 60 damage a second at perfect accuracy, the proposed values give these times to kill:

| Target | Energy only | Kinetic only | Energy, then kinetic |
|---|---|---|---|
| Light frame | 3.6 s | 3.5 s | 3.2 s |
| Heavy frame | 5.2 s | 4.8 s | 4.2 s |

The last column includes half a second to switch weapons. All but one case fall inside the decided band, and using the right weapon on each layer is rewarded. These are times at perfect accuracy; a real duel will take about twice as long. Five players focusing one heavy frame kill it in about 0.75 seconds on paper. No slow repair matters in that time, so support in a group fight has to work in the moment (section 5), and the arena tests that case directly (section 11).

## 5. Modules

A frame has three module slots. Modules are where a build gets its role. The first release has about ten. *Decided, as a ceiling.* Nine are proposed, and the last one is left open until these have been played.

| Module | Kind | What it does |
|---|---|---|
| Dash | Mobility | A short horizontal burst |
| Jump jet | Mobility | A vertical burst |
| Overcharge | Defense | Restores part of the shield at once, on a long cooldown |
| Barrier | Defense | Prints a piece of cover on the spot that lasts a short time |
| Ward | Support | Throws a second shield around one ally for a few seconds. It absorbs a fixed amount of damage and then breaks |
| Mender | Support | Slowly restores an ally's plating while the user holds the beam on them |
| Scanner | Intel | Briefly reveals everyone within a radius, through walls |
| Drain | Disruption | Saps a target's energy, so they cannot dash, jump or overcharge |
| Hauler rig | Utility | Carries more, and carries an order's object without slowing down |

Three rules apply to every module. *Proposed.*

- **No hard crowd control.** Nothing stuns, roots or silences. Drain is the answer to an enemy who keeps escaping: it takes away their tricks without taking away their control.
- **Every use is visible.** A module flares when it fires, so an opponent can read it and respond.
- **Friendly fire applies.** A barrier blocks allied shots, a drain can hit an ally, and a ward can land on the wrong target.

**Support works in the moment.** *Proposed.* A focused target dies faster than any slow repair can matter (section 4), so the module that decides a group fight is the ward. It gives about 150 points of extra shield for up to three seconds, costs 60 energy, and has a cooldown of about fifteen seconds. It has to be aimed at the ally, and it flares like every other module. Because it is a shield, bolts strip it faster than slugs. On paper it takes a focused heavy frame from 0.75 seconds to about 1.15; in a real fight that is the second in which a player reaches cover. It prevents damage and undoes none, so damage to plating still sticks.

## 6. The loadout is the class

A frame carries two weapons, three modules and one consumable, which is six inputs in a fight. Each item costs part of the frame's power budget, and heavier items cost more. A loadout is changed at a fabricator, not in the field. *Proposed.*

Roles emerge from combinations rather than from a class list. A light frame with a pulse rifle, a scatter caster, a dash, a jump jet and a drain is a skirmisher. A heavy frame with an autorifle, a marksman rifle, a barrier, an overcharge and a scanner is an anchor. Swap the scanner for a ward and it is the group's support.

No specialization changes how a character fights. A combat role is always a loadout and never a permanent choice. *Decided, in the foundation.*

## 7. The third-person camera

Third person raises one fairness problem: the camera can see around a corner that the character is hidden behind. Two rules deal with it. *Proposed.*

**Shots leave from the weapon, not from the camera.** A shot travels from the muzzle to the point under the crosshair. A character that is fully behind cover cannot shoot over it, and the crosshair shows when the line from the muzzle is blocked.

**Line of sight belongs to the character, not to the camera.** The server sends a client only the enemies that the character's own head could see. An enemy around the corner is not drawn, even if the camera would have a view of it. This uses the same server-side visibility filtering that the foundation already requires against wallhacks, so one mechanism serves fairness and anti-cheat. Its cost is a server-side sight test between nearby characters, and a short fade so that enemies do not pop into view.

The camera sits over the right shoulder and can be switched to the left.

## 8. What the network has to deliver

These are requirements on the engineering, not the engineering itself. How each is met is recorded as an ADR when it is built.

- **The server decides.** Movement is validated and every shot is resolved on the server. *Decided, in the foundation.*
- **Thirty simulation steps a second, in the arena and in the world alike,** so that what is learned in the arena carries over. Apex Legends runs at 20 and Fortnite at 30, both aimed shooters with long times to kill at scale. *Proposed, and to be measured in the arena.*
- **A player's own movement is predicted on the client** and corrected by the server. Everyone else is shown slightly in the past and smoothed.
- **A shot is tested against the world as its shooter saw it,** up to a cap of about 150 milliseconds. Beyond the cap the shooter has to lead the target. The cap protects a victim from a shooter with a poor connection, and it is one more reason a world serves one region.
- **Bolts are simulated on the server.** Clients are told that a weapon fired, not where every bolt is.
- **NPCs and players are hit the same way.** A shot at a soldier runs through the same test as a shot at a player, so the PvE build exercises the path that PvP depends on.

ADR-001 left open whether shared movement code must agree bit for bit between client and server. Prediction with correction tolerates small differences, so the first build does not need a deterministic core.

## 9. Enemies

### Soldiers

NPC soldiers are built from the same frames, weapons and damage rules as players. *Proposed.* (The MVP departs from this: its soldiers have less shield and plating than the player, see ADR-014.) Their emissive color shows their side. They aim the way a player does, with a reaction delay and an aim error, rather than by rolling dice: their bolts can be dodged and their accuracy drops against a moving target.

A soldier needs a small set of behaviors: guard a position, patrol a route, take cover, advance, and fall back when its shield breaks. Soldiers of the Canon and of the Apocrypha are the same types in different colors and kit.

### Misprints

Misprints are prints that came out wrong. *Decided.* They look like failed prints, with faceted, machine-like bodies, and stand next to the soldiers rather than in place of them; the first is the runner ([the first outing](04-first-outing.md), section 3). *Decided.* They roam Tessel, belong to neither side and attack everyone, including NPC soldiers. *Proposed.* They have no weapons and no shield, only plating, and they close to melee range. That makes them cheap to build and a natural first lesson in damage types: slugs for misprints, bolts for a soldier's shield.

### The first types

The first release has six NPC types. *Decided, as a ceiling.* Five are proposed, and one is left open.

| Type | Kind | Role |
|---|---|---|
| Rifleman | Soldier, light frame | The standard opponent, with a pulse rifle or an autorifle |
| Marksman | Soldier, light frame | Holds at range and punishes players who stand still |
| Heavy | Soldier, heavy frame | Anchors a position behind a barrier |
| Runner | Misprint | Fast and weak, in packs |
| Brute | Misprint | Slow, with heavy plating |

The target of a Hunt order is a stronger variant of one of these, not a type of its own.

## 10. Orders

An order is a task issued by an authority and paid in XP and money. Orders are generated from templates, not written by hand. *Decided.*

| Kind | The task | What it rehearses |
|---|---|---|
| Clear | Assault a position held by NPCs | Taking a territory from its garrison when a Dawn opens |
| Hold | Defend a point against waves for a set time | Defending a capture objective |
| Recover | Fetch an object from hostile ground and carry it back | Hauling under risk |
| Hunt | Find and kill a marked target that moves around the map | Bounties |

*Proposed:*

- **An order has a kind, a place, a strength, a reward and a time limit.** Variety comes from combining these, not from authored content.
- **Orders are posted on a board that everyone can see,** and one order can be taken by a single character or by a party. Because friendly fire is on, a rival party can contest it: the object of a Recover order can be taken from its carrier, and a Hunt target can be killed by someone else.
- **In the first build the Canon issues every order.** A new character is a registered print of the Canon. The Apocrypha becomes an issuer with the standing document, and guilds become issuers when player contracts arrive.
- **The reward grows with the order's strength and is shared by the party.** Orders pay XP and money, never gear, so that gear keeps coming from fabrication.
- **A failed order costs time and consumables.** An order fails when its time runs out or the party is wiped.

## 11. The arena

The arena is the first build. *Decided.* It is a district of Tessel rather than a separate game: a hub, and hostile ground around it. *Proposed.*

**The hub** holds a fabricator, which is where characters appear and reappear, an order board, and a quartermaster who sells issue gear, modules, consumables and ammunition for money.

**The ground** is about half a kilometer across and has five or six sites where orders take place. Soldiers of the Apocrypha hold some of them, and misprints roam between them.

**The rules** are those of the finished game, with one difference: fights here cost nothing. A character that dies reappears at the hub with everything it carried. *Decided.*

**Up to eight players** share one server. *Decided.* They can play alone, in parties, or against each other.

### What the first build contains

*Proposed.* It is a subset of the first-release cut. That a support module is in it is *Decided*; that the module is the ward is *Proposed*.

| Area | In the first build |
|---|---|
| Frames | Both |
| Weapons | All four families, at the issue tier only |
| Modules | Seven of the nine: dash, jump jet, overcharge, barrier, ward, scanner and drain |
| Enemies | All five proposed types |
| Orders | All four kinds |
| Progression | XP spent on a first handful of skills; money spent at the quartermaster |
| Saves | Wipeable files on the server |

It deliberately leaves out loot and the death rules, fabrication, the market, territory and accounts.

### What it has to answer

The arena is the go or no-go test for the project. *Proposed.* It passes when these hold:

1. **The gunfight is fun.** Testers come back to it without being asked.
2. **Fights finish.** Times to kill land in the decided band, and a losing player cannot escape every time.
3. **Shots land where they are aimed.** Disputes about hits are rare at the latencies of one region.
4. **The server keeps its pace.** Thirty steps a second with eight players and about sixty NPCs, with enough headroom on one processor core to project to 200 players.
5. **The order loop holds an evening.** A tester plays several orders in a row by choice.
6. **Player against player is fair.** Because there is no PvP mode, each milestone includes a scheduled session in which two parties contest the same orders.
7. **A focused group fight leaves time to act.** That this is tested is *Decided*. Each milestone includes a scheduled fight of three against three players, and one of five against five in which AI soldiers take the seats no player fills. It passes when a player focused by the whole enemy party usually lives long enough for a ward or a barrier to be used, and when bringing a support player is a real choice: parties win with one and without one. The starting measure is that a ward thrown in reaction lands before the target dies in more than half of the cases. On paper the margin is thin: at half accuracy an unsupported light frame lasts about 1.1 seconds under the fire of five, and a heavy frame about 1.5. The fight of three takes six players, so it runs in the public playtests. The fight of five can be run by one player at any time, because AI soldiers use the same weapons and damage rules; it only counts if they focus one target as a party of players would. If the test fails, the decided time to kill is reopened with the measurements in hand, and not before.

### What it becomes

In the finished game the arena is the proving ground in secured land. *Decided.* New characters appear there, learn the fight on training orders, and duel without stakes. Nothing built for the first build is thrown away.

## 12. Risks

| Risk | Why it matters | Mitigation |
|---|---|---|
| Fairness between players is proven late | A PvE-first build postpones the riskiest test in the project | NPCs and players share one hit test; friendly fire is on from day one; a contested-order session at every milestone |
| Fights that never finish | A long time to kill plus burst mobility lets a losing player escape | Plating does not regenerate, kinetic finishing fire is instant, and Drain removes the escape |
| Focus fire outruns support | Five attackers kill a heavy frame in under a second on paper, before a supporter can act | The ward works in the moment; a fight of three against three and one of five against five with AI soldiers at every milestone; the time to kill is reopened on measurements, not on paper |
| NPC behavior costs more than expected | Soldiers that shoot back and use cover are the expensive kind of AI | Soldiers reuse player parts and need five behaviors; misprints are cheap |
| A long time to kill feels spongy | Shooting without visible effect is dull | Strong feedback at every stage: a flash when a shield breaks, sparks on plating |
| Third-person peeking | The camera sees what the character cannot | Line of sight belongs to the character |
| Friendly fire is used for griefing | Always-on damage lets a player harass others, most of all at the hub | Open; see section 13 |
| Mouse and keyboard only | A smaller audience | Accepted for the first release |

## 13. Open questions

1. **Protecting the hub.** Friendly fire is always on, and the foundation proposes that secured land allows consensual duels only. Both cannot hold as written. The recommendation is that weapons are locked inside a fabricator hall and nowhere else: everywhere outside it shots land, and the law responds. The security bands in the foundation are revisited in the death and law documents with this in mind.
2. **A downed state.** Whether a character whose plating reaches zero dies at once or can be revived. It belongs to the death document, and it decides how much the Mender matters. It also decides whether the Mender stays as it is: a module that restores plating works against the rule that damage to plating sticks.
3. **What NPC soldiers drop.** They carry the same kit as players. The recommendation is salvage, not usable gear, so that fabrication stays the source of equipment. It belongs to the economy document.
4. **The last module and the sixth NPC type.** Left open until the first set has been played.

These are tuning values rather than owner decisions, and are set from playtests: every number in sections 3 and 4, the size of a party, and the number of NPCs the arena runs.

## 14. References

- Server tick rates: [Respawn, "Servers and netcode developer deep dive"](https://www.ea.com/games/apex-legends/news/servers-netcode-developer-deep-dive) for Apex Legends at 20 Hz; [PC Gamer, "Apex Legends' netcode has some problems"](https://www.pcgamer.com/apex-legends-tick-rate/) for Fortnite at 30 Hz.
