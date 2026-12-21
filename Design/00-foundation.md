# Vector:Dawn — Design Foundation

This is the root design document. It fixes the constraints, derives what they force, and proposes a first coherent shape for each pillar. Detailed system documents will follow as numbered files in this directory.

This document says what is built. How the code is written — naming, build settings and the standing engineering rules — is in [`AGENTS.md`](../AGENTS.md), and engineering decisions are recorded under `Design/ADR/`.

Every statement carries one of three statuses:

- **Decided** — settled by the project owner. Changing it reopens everything downstream.
- **Proposed** — a recommendation that has not been challenged yet. Treat it as a position to attack, not as agreed design.
- **Open** — needs a decision before dependent work can start.

All numbers are starting hypotheses for tuning unless marked Decided.

## 1. Premise

Vector:Dawn is a compact sandbox MMO shooter. On a single war-scarred island, a few hundred players fight, build and trade under a totalitarian regime, against it, or outside both. Combat is truly aimed third-person shooting in power armor. Nearly everything players use is made by players, wears out, and can be taken from them.

The systems are inspired by the genre that Earthrise belonged to: open-world full-loot PvP, territory control, and a crafted economy. The fiction, names, art and world are our own.

## 2. Fixed constraints

| Constraint | Decision | Status |
|---|---|---|
| Ambition | Small team, with the intent to ship a public release | Decided |
| Population | Must already be fun at 50–200 concurrent players per world | Decided |
| Technology | Custom C++ / DirectX 12 engine, Windows-native client | Decided |
| Combat model | True aim: shots go where the crosshair points, validated by the server | Decided |
| Art direction | Stylized low-poly with emissive accents, as in the first environment concept | Proposed |

## 3. What the constraints force

**One world is one server process.** At 200 concurrent players the whole island fits in a single authoritative simulation. That removes zone servers, server meshing and load-shedding instances from scope, which is the largest saving available to a small team. It only holds while the population target stays small. Growth means more worlds, not bigger ones.

**World size follows from density, not from lore.** A full-loot world is only tense if you actually meet people. Hosting guides for Rust, a full-loot game at the same population, recommend square maps of 3.5–4.5 km for roughly 100–250 players. Proposed: an island with 15–20 km² of playable land, crossable on foot in about ten minutes.

**True aim caps and shapes warfare.** Aimed combat needs a high server tick rate and lag compensation, so fights are designed for 5v5 up to about 30v30. Territory objectives must be sized so that 8–15 defenders can hold one. It also means one world per geographic region, because latency above roughly 120 ms makes aimed combat unfair.

**Content must be systemic, not authored.** A custom engine and a small team cannot produce quest lines, voiced story or hundreds of hand-built locations. The game has to generate its own situations from simulation and player action. The authored content budget in section 7 is deliberately small.

**Cheating is economically motivated.** True aim on PC combined with full loot means an aimbot or wallhack steals real player time. Server authority, server-side visibility filtering (never send what the client should not see) and an anti-cheat plan are design requirements from the first milestone, not a later operations task.

## 4. Pillar zero: the world is alive at 50 players

The original five pillars miss the dependency that decides whether they work at all. Full loot, a player-made economy and guild territory each need a dense population, and each of them drives population away when the world is thin. Predators farm the gatherers, the gatherers leave, the economy starves, the predators leave. Earthrise launched in February 2011 and closed in February 2012; its director said it was released too early and did not meet expectations. A sandbox with too few people in it has no content.

So the first pillar is this: **the world must feel inhabited, the market must clear, and a fight must be findable when only 50 people are online.** Five mechanisms are proposed.

1. **The war runs without you.** The regime and the resistance are simulated NPC forces that contest the same territories players do, with patrols, convoys and raids. Players tilt the war rather than constitute it. Off-peak the map still moves, and the same system serves both the PvE and the PvP audience. *Proposed.*
2. **An NPC floor and ceiling under the economy.** A quartermaster always buys raw materials at a floor price and always sells plain issue gear at a ceiling price. Player-made goods compete in between by being better or cheaper. A new player at 3 a.m. can always gear up and always sell. *Proposed.*
3. **Convergent geography.** Few markets, few chokepoints and rotating hot-spots (a convoy departing, a deposit surfacing, an outpost under attack) pull whoever is online toward the same places. *Proposed.*
4. **Asynchronous presence.** Market orders, production queues, contracts, bounties and territory structures keep acting while their owners are offline, so 50 concurrent players leave the footprint of 500 accounts. *Proposed.*
5. **Loss is priced in minutes.** A standard combat loadout costs about 20–30 minutes of average income, and the best gear a few hours. Nobody quits over a loss they can replace before the evening ends. *Proposed.*

## 5. The five pillars, revised

### 5.1 Setting

The brief describes cloned survivors of World War III on an island, under a totalitarian government, with a resistance and independent criminals. As written, that is Earthrise's premise with the names removed. The setting needs its own central idea.

**Proposed hook: everything is a print.** The war destroyed nearly everything except an automated reconstruction system: an Archive of stored patterns, called vectors, and the fabricators that rebuild matter from them. Everyone alive was instanced from a vector, and nobody remembers the war first-hand. Whoever controls the Archive controls who comes back.

This one idea explains most of the mechanics:

| Mechanic | In-world explanation |
|---|---|
| Respawn | You are re-instanced from your vector at a fabricator you are registered with |
| Full loot | Your body and kit stay where they fell; you come back in standard issue |
| Blueprints | Vectors of objects; originals and limited-run copies are licensed and pirated patterns |
| Gear degradation | Prints lose fidelity with use, and repair never restores the original |
| The regime | Owns the Archive and every licensed fabricator |
| The resistance | Runs unlicensed fabricators from stolen Archive shards |
| Criminals | Forge, steal and fence vectors |
| The art style | The faceted low-poly look is the resolution the fabricators print at |
| "Dawn" | The name of each campaign cycle (see 5.3) |

One caveat: a regime that controls resurrection still rhymes with Earthrise, where the government controlled cloning. The differences are that everything is fabricated rather than people being cloned, that the art style is part of the fiction, and the cycle structure. If more distance is wanted, the alternative is to drop World War III and Earth entirely.

The names of the island and the regime are **Open**, as is what "Vector" means to the project owner.

### 5.2 Open-world, high-stakes PvP

The brief's model of contested territory balanced by guarded high-security zones is sound. Two additions are proposed.

**Three security bands on one seamless island.** *Proposed.*

| Band | PvP | On death |
|---|---|---|
| Secured (capital and surroundings) | Consensual duels only | Keep everything; gear takes a condition hit |
| Patrolled (middle ring) | Allowed, but a crime under local law; guards respond with a delay | Drop carried cargo, keep equipped gear |
| Contested (outer territories) | Set by whoever holds the territory | Drop everything; a share is destroyed, the rest is lootable |

**Law belongs to territory, not to characters.** "Criminal" is not a faction chosen at character creation. It is a wanted status in a specific jurisdiction. The regime's law applies in regime territory, a guild's law in guild territory, and none in unheld land. This implements the brief's "guilds imposing their own local rules" directly, and it lets one character be a citizen in one valley and an outlaw in the next. *Proposed.*

**Faction is standing, not a creation choice.** Three hard factions split 150 players into groups too small to function, and players drift to the winning side. Standing with the regime and the resistance is earned by acts and can change. The NPC side that is losing gets reinforcements and pays better, which gives players a reason to join the underdog. *Proposed.*

### 5.3 Player-driven economy and territory control

**About ten contestable territories.** With guilds of 5–20 members there must be fewer territories worth holding than guilds that want them. Each territory has one capture objective, one resource specialty and one production bonus. *Proposed.*

**Guild alignment carries a real trade.** A guild holds territory under a regime charter, as a resistance cell, or independently. Chartered and cell guilds receive an NPC garrison and pay a tithe. Independents get nothing and owe nothing. *Proposed.*

**Three rule levers for the holder:** tax rate, access policy (open, allies only, closed) and PvP law. More levers can come later. *Proposed.*

**Defender-set vulnerability windows.** A territory can only be captured during a daily window its holder chooses within prime time. This prevents 4 a.m. raids against an empty guild, which small populations cannot absorb. *Proposed.*

**Upkeep that grows faster than holdings.** Each additional territory costs disproportionately more to maintain, which caps empire size without a hard limit. *Proposed.*

**Dawn cycles.** This is the largest structural proposal in the document. Territory control at low population tends to end with one guild owning the map and everyone else leaving. The proposal is a campaign of 8–12 weeks, called a Dawn, with a victory condition. At the end, territory ownership and structures reset. Characters, skills, blueprints and assets banked in secured storage persist. The alternative is a permanent world that relies on upkeep and decay alone. *Proposed; needs its own session because it reshapes the economy.*

**Three markets, few goods.** One market each in the capital, the resistance haven and a black market in contested land. Hauling between them is smuggling gameplay. The whole economy trades fewer than about 200 distinct goods at launch, because 150 players cannot keep thousands of listings liquid. *Proposed.*

### 5.4 Blueprint crafting and gear degradation

Degradation and full loot are two sinks on the same gear, and stacked naively they punish twice. The proposal is to make them one system.

**One condition track, two ways to spend it.** Every item has a condition value. Use wears it slowly. Repair restores it but lowers the maximum, so every item eventually dies. Death in secured or patrolled land takes a chunk of condition. Death in contested land destroys a share of what you dropped outright; the reference point is EVE Online, which destroys roughly half. Wear is the sink for players who do not die, and destruction is the sink for players who do. *Proposed.*

**Chassis plus parts.** A blueprint defines a chassis with part slots. A rifle might have barrel, receiver, magazine and optic. Parts are standardized, tradeable commodities, and customization happens at assembly within the chassis's fitting limits. This gives real variety while keeping the market to a few hundred goods. *Proposed.*

**Blueprint originals and limited copies.** Originals are rare, researchable and improvable. Copies have a fixed number of runs and are a crafter's product in their own right. *Proposed.*

**Three tiers on a flat curve.** Issue, Field and Prototype gear. The top tier gives at most about 20% raw advantage over issue gear, plus more fitting room. With true aim, skill should beat gear, and a flat curve keeps new players relevant. *Proposed.*

### 5.5 Classless progression and true-aim combat

"Over 100 skills" is a content promise rather than a design. Without hard constraints it collapses into three meta builds and a balancing bill a small team cannot pay.

**The loadout is the class.** A build is what you have equipped: an armor frame, modules and weapons, limited by the frame's power budget. Active abilities come from equipped modules, not from the skill list. Changing role means changing kit at a fabricator, not rerolling a character. *Proposed.*

**About 40 skills at launch.** Skills unlock equipment and give modest efficiency bonuses, capped near 15%. Progression buys breadth of options, not vertical power. One hundred skills is a destination for the live game. Skills are never lost on death. *Proposed.*

**Combat shape.** *Proposed.*

- Third-person over the shoulder, truly aimed, server-authoritative with lag compensation.
- Time to kill of 3–5 seconds between equally geared players. A regenerating shield sits over plating that needs consumables to repair. This gives room for skill, tolerates latency and avoids instant deaths that feel unfair when loot is at stake.
- Six inputs in a fight: two weapons, three modules, one consumable. No hotbars of thirty abilities.
- Hard crowd control such as stuns and roots is avoided, because losing control in an aimed shooter with full loot is not fun.

How skills are acquired (spending earned experience, training over time, or learning by use) is **Open**. The recommendation is spending experience earned from any activity.

## 6. What the concept art commits us to

![First environment concept](Art/EnvironmentConcept01.png)

The first environment concept shows a faceted low-poly base with green emissive trim, small blocky soldiers, a wireframe hologram in a light beam, aircraft overhead and red-lit towers on a nearby ridge. If that is the direction, it has consequences for gameplay. All are *Proposed*.

- **Emissive color means ownership.** Trim lights show who holds a structure or territory, readable from a distance. In the concept, the hostile towers are identifiable by color alone.
- **The front line is visible from home.** Seeing enemy-held ground from the safe plaza is a compact-world feature worth designing the island around.
- **Blocky characters make fair hitboxes.** Simple body shapes let the server's hit volumes match what the player sees, which matters for true aim.
- **Readable silhouettes.** Clean shapes against dark surfaces suit aimed combat at range.
- **Low-poly is the scope plan.** It is what makes a custom engine and a small art team viable.
- **Tone.** The concept is clean and almost cheerful, which contrasts with a totalitarian setting. That contrast can be the identity: a bright, orderly, printed world with something wrong underneath.

Whether players get vehicles or aircraft at launch is **Open**. The recommendation is no: aircraft stay world dressing and NPC transport.

## 7. Launch scope budget

*Proposed.* These are ceilings, not targets.

| Area | Budget |
|---|---|
| World | One island of 15–20 km²; one capital, one resistance haven, one black market; about ten contestable territories |
| Weapons | Six families in three tiers |
| Armor | Three frames (light, medium, heavy) in three tiers |
| Modules | About twenty |
| Skills | About forty |
| Raw materials | About eight, with the best grades only in contested land |
| NPC types | About twelve |
| Tradeable goods | Fewer than about two hundred |
| Player vehicles | None |

## 8. Risks

| Risk | Why it matters | Mitigation |
|---|---|---|
| Custom engine plus MMO plus small team | The largest single threat to shipping. Years can go into technology before anyone knows whether the game is fun. | Prove the combat loop first in a small arena build with a dedicated server, then add persistence, loot, fabrication, market and territory one playable step at a time. |
| Empty-world spiral | The failure mode of the whole genre | Pillar zero |
| Cheating | Aimbots and wallhacks are profitable under full loot | Server authority, visibility filtering, anti-cheat from the first milestone, a paid account |
| Snowballing dominance | One guild owns the map and the rest leave | Dawn cycles, growing upkeep, vulnerability windows |
| Faction imbalance | Players join the winner | Standing instead of hard factions; the losing NPC side is reinforced |
| Illiquid market | 150 players cannot fill thousands of listings | NPC floor and ceiling, few goods, three markets |
| Off-hours raiding | Small guilds cannot defend around the clock | Defender-set windows |
| Throwaway accounts, spies, real-money trading | Free accounts make all three free | Depends on the business model, which is Open |
| Skill bloat and meta convergence | Balancing cost | The loadout is the class; forty skills, not a hundred |
| Latency | True aim is unfair across continents | One world per region |

## 9. Open decisions

Listed in the order they block other work.

1. **Fiction.** Accept, change or replace the "everything is a print" hook. What does "Vector" mean? Names for the island and the regime.
2. **Dawn cycles or a permanent world.** This decides how wealth, territory and the economy behave over months.
3. **Faction model.** Standing-based as proposed, or a hard choice at character creation as in the brief.
4. **Business model.** Buy-to-play, subscription or free-to-play. The recommendation is buy-to-play, because an account that costs money deters cheaters and throwaway alts in a full-loot economy.
5. **Worlds.** One world per region with a population cap and a queue, or several parallel worlds. Which region first.
6. **Player vehicles at launch.** Recommendation: none.
7. **Skill acquisition model.** Recommendation: spend experience earned from any activity.
8. **Team shape.** How many programmers, artists and designers. This sets the real size of the budget in section 7.
9. **Art direction.** Confirm that the first concept is the committed style.
10. **Server platform and third-party exceptions.** `AGENTS.md` allows only the Windows SDK and the MSVC standard library (R14) and names x64 Windows as the only platform. An MMO adds a server, persistence and anti-cheat, and each of those either fits inside that rule or needs an exception recorded as an ADR. This blocks engineering rather than design, but it should be settled before the first server code.

## 10. References

- Earthrise timeline and closure: [Engadget, "Earthrise shutting down today"](https://www.engadget.com/2012-02-09-earthrise-shutting-down-today.html); [Wikipedia, Earthrise (video game)](https://www.wikipedia.org/wiki/Earthrise_(video_game)); [Delisted Games](https://delistedgames.com/?p=26476).
- Rust map size against population: [XGamingServer, map size guide](https://xgamingserver.com/blog/rust-map-size-and-best-seeds/); [BerryByte, map sizes explained](https://blog.berrybyte.net/rust-map-sizes-explained-which-one-is-right-for-your-server/).
