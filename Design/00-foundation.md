# Vector:Dawn — Design Foundation

This is the root design document. It records what has been decided, derives what those decisions force, and proposes a first coherent shape for each pillar. Detailed system documents follow as numbered files in this directory; so far [the Dawn cycle](01-dawn-cycle.md), [combat and the arena](02-combat-and-arena.md), [the MVP](03-mvp.md), [the first outing](04-first-outing.md) and [the HUD](05-hud.md). [The open world](06-open-world.md) is a proposal for how the world grows, with its decisions still open. Ideas kept for later, which settle nothing, are in [later ideas](later-ideas.md).

This document says what is built. How the code is written — naming, build settings and the standing engineering rules — is in [`AGENTS.md`](../AGENTS.md), and engineering decisions are recorded under [`Design/ADR/`](ADR/).

Every statement carries one of three statuses:

- **Decided** — settled by the project owner. Changing it reopens everything downstream.
- **Proposed** — a recommendation that has not been challenged yet. Treat it as a position to attack, not as agreed design.
- **Open** — needs a decision before dependent work can start.

All numbers are starting hypotheses for tuning unless marked Decided.

## 1. Premise

Vector:Dawn is a compact sandbox MMO shooter. On Tessel, a single war-scarred island, a few hundred players fight, build and trade under the Canon, a totalitarian regime, against it, or outside both. Combat is truly aimed third-person shooting in power armor. Nearly everything players use is made by players, wears out, and can be taken from them.

The systems are inspired by the genre that Earthrise belonged to: open-world full-loot PvP, territory control, and a crafted economy. The fiction, names, art and world are our own.

## 2. Decisions

Everything in this table is **Decided**.

| Area | Decision |
|---|---|
| Ambition | One developer, with the intent to ship a public release |
| Team | One person today. Since 2026-12-23 the open world is planned for a full team, about 12 engineers and about 12 world content staff, as a planning assumption and not a hiring promise ([the open world](06-open-world.md), decision 14) |
| First-release scope | The cut in section 7, as a ceiling |
| Population | Must already be fun at 50–200 concurrent players per world |
| Life outside the war | Tessel must be worth an evening to a player who has no interest in winning the current Dawn (section 4) |
| Technology | Custom C++ / DirectX 12 engine, Windows-native client |
| Server platform | Windows x64, on the client's toolchain and rules. Each exception to the no-third-party rule is its own engineering decision record ([ADR-001](ADR/ADR-001-server-platform.md)) |
| Combat model | True aim: shots go where the crosshair points, validated by the server. Grounded movement with burst mobility from modules, 3–5 seconds to kill, a shield over plating, two damage types, friendly fire always on, mouse and keyboard only ([combat and the arena](02-combat-and-arena.md)) |
| First build | A PvE proving ground: orders against NPC soldiers and misprints, paid in XP and money |
| Art direction | Stylized low-poly with emissive accents, as in the first environment concept (section 6) |
| Fiction | Everything is a print. A vector is the stored pattern a person or object is rebuilt from (section 5.1) |
| Names | The island is Tessel. The regime is the Canon. The resistance is the Apocrypha |
| World model | Dawn cycles: campaigns of eight weeks with a week of Dusk between them. Territory resets; characters, skills, blueprints, one vault and one capped purse cross ([the Dawn cycle](01-dawn-cycle.md)) |
| The land | The wilderness's sites are placed by the system, never built by hand. No authored bosses and no underground routes (section 5.1). Since 2026-12-23 the capital, the crashed spacecraft and about five named places are built by hand, with interiors only in the spacecraft and about six capital buildings ([the open world](06-open-world.md)) |
| Faction model | Earned standing, with no faction choice at character creation: a permanent reputation and a per-Dawn contribution record (section 5.2) |
| Skill acquisition | Experience is earned from any activity and spent on skills |
| Skill ceiling | A character cannot learn everything. Permanent specialization exists only in fabrication and salvage; a combat role is always a loadout (section 5.5) |
| Player vehicles | None at launch |
| Business model | Buy-to-play: one purchase, and nothing is sold that competes with earned prestige cosmetics |
| Characters | One character per account per world |
| Lasting marks | A fabricated item carries its maker's mark, and each territory keeps a permanent record of who held it (sections 5.3 and 5.4) |
| Worlds | One capped world per region, with a queue when it is full. The first world is hosted in Europe |

## 3. What the decisions force

**One world is one server process.** At 200 concurrent players the whole island fits in a single authoritative simulation. That removes zone servers, server meshing and load-shedding instances from scope, which is the largest saving available to one developer. It only holds while the population target stays small. Growth means more worlds, not bigger ones: one capped world per region, with a queue when it is full, starting in Europe.

**World size follows from density, not from lore.** A full-loot world is only tense if you actually meet people. Hosting guides for Rust, a full-loot game at the same population, recommend square maps of 3.5–4.5 km for roughly 100–250 players. Tessel is one island of 6 × 6 km with about 20 km² of playable land, crossable at a sprint in about thirteen minutes. *Decided on 2026-12-23;* see [the open world](06-open-world.md). Its territories open in stages (section 7).

**True aim caps and shapes warfare.** Aimed combat needs a high server tick rate and lag compensation, so fights are designed for 5v5 up to about 30v30. Territory objectives must be sized so that 8–15 defenders can hold one. It also means a world serves one geographic region, because latency above roughly 120 ms makes aimed combat unfair.

**Content must be systemic, not authored.** A custom engine and one developer cannot produce quest lines, voiced story or hundreds of hand-built locations. The game has to generate its own situations from simulation and player action. The authored content budget in section 7 is deliberately small. The exception, *Decided on 2026-12-23*, is a short list of places: the capital, the crashed spacecraft and about five named locations ([the open world](06-open-world.md), decision 12).

**Cheating is economically motivated.** True aim on PC combined with full loot means an aimbot or wallhack steals real player time. Server authority, server-side visibility filtering (never send what the client should not see) and an anti-cheat plan are design requirements from the first milestone, not a later operations task.

## 4. Pillar zero: the world is alive at 50 players

The original five pillars miss the dependency that decides whether they work at all. Full loot, a player-made economy and guild territory each need a dense population, and each of them drives population away when the world is thin. Predators farm the gatherers, the gatherers leave, the economy starves, the predators leave. Earthrise launched in February 2011 and closed in February 2012; its director said it was released too early and did not meet expectations. A sandbox with too few people in it has no content.

So the first pillar is this: **the world must feel inhabited, the market must clear, and a fight must be findable when only 50 people are online.** Six mechanisms are proposed.

1. **The war runs without you.** The Canon and the Apocrypha are simulated NPC forces that contest the same territories players do, with patrols, convoys and raids. Players tilt the war rather than constitute it. Off-peak the map still moves, and the same system serves both the PvE and the PvP audience. The first release ships a simpler form of this (section 7). *Proposed.*
2. **An NPC floor and ceiling under the economy.** A quartermaster always buys raw materials at a floor price and always sells plain issue gear at a ceiling price. Player-made goods compete in between by being better or cheaper. A new player at 3 a.m. can always gear up and always sell. *Proposed.*
3. **Convergent geography.** Few markets, few chokepoints and rotating hot-spots (a convoy departing, a deposit surfacing, an outpost under attack) pull whoever is online toward the same places. *Proposed.*
4. **Asynchronous presence.** Market orders, production queues, contracts, bounties and territory structures keep acting while their owners are offline, so 50 concurrent players leave the footprint of 500 accounts. *Proposed.*
5. **Loss is priced in minutes.** A standard combat loadout costs about 20–30 minutes of average income, and the best gear a few hours. Nobody quits over a loss they can replace before the evening ends. *Proposed.*
6. **The land pays between orders.** A player who takes no order can still walk out, find salvage, carry it home under risk, and sell it or have something made from it. The sites move, so the same walk is not the same twice (section 5.1). *Proposed.*

**The test for this pillar is the player who does not care who wins.** *Decided.* Tessel must be worth an evening to someone with no interest in the current Dawn. The measure is a tester who spends an evening in the world without accepting an order and comes back the next day by choice. *Proposed.* It has to be met by salvage carried under risk and by the people met on the way, not by more things to shoot. The original Earthrise had free-roam hunting, and a launch-week impression already found grinding enemies for points dull over the long run. The test is first applied at the second build step (section 7).

## 5. The five pillars, revised

### 5.1 Setting

The brief describes cloned survivors of World War III on an island, under a totalitarian government, with a resistance and independent criminals. As written, that is Earthrise's premise with the names removed, so the setting has its own central idea.

**Everything is a print.** *Decided.* The war destroyed nearly everything except an automated reconstruction system: an Archive of stored patterns, called vectors, and the fabricators that rebuild matter from them. Everyone alive was instanced from a vector, and nobody remembers the war first-hand. Whoever controls the Archive controls who comes back.

**A vector is a stored pattern.** *Decided.* That is the meaning of the word in the title: the pattern a person or an object is rebuilt from.

This one idea explains most of the mechanics:

| Mechanic | In-world explanation |
|---|---|
| Tessel | The island, named for the tessellated surface of a printed world |
| Respawn | You are re-instanced from your vector at a fabricator you are registered with |
| Full loot | Your body and kit stay where they fell; you come back in standard issue |
| Blueprints | Vectors of objects; originals and limited-run copies are licensed and pirated patterns |
| Gear degradation | Prints lose fidelity with use, and repair never restores the original |
| The Canon | The regime. It owns the Archive and every licensed fabricator, and only canonical patterns may be printed |
| The Apocrypha | The resistance: what was left out of the canon. It runs unlicensed fabricators from stolen Archive shards |
| Criminals | Forge, steal and fence vectors |
| Misprints | Prints that came out wrong. They roam Tessel and belong to neither side |
| The art style | The faceted low-poly look is the resolution the fabricators print at |
| "Dawn" | The name of each campaign cycle (see 5.3) |

One similarity remains and was accepted knowingly: a regime that controls resurrection still rhymes with Earthrise, where the government controlled cloning. The differences are that everything is fabricated rather than people being cloned, that the art style is part of the fiction, and the cycle structure.

**The wilderness is where the reconstruction failed.** *Proposed.* Between the settlements lie districts that the system began to rebuild and then abandoned, and fabricators that kept printing with nobody to stop them. Misprints come from there. So does salvage: printed matter that can be broken down and fed to a fabricator again.

**The land is placed, not authored.** *Decided.* The sites where salvage is found are put there by the system, and none is built by hand. The places that are built by hand since 2026-12-23 (the capital, the crashed spacecraft and about five named locations) are landmarks and not sites, and this rule is unchanged for sites. Authored bosses and underground routes were considered and not adopted. *Proposed:* a site runs dry and another appears somewhere else, during a Dawn and again when the next one opens, and a rare, stronger misprint is a variant the system places, as the target of a Hunt order already is. The wilderness gets its own document (section 9).

### 5.2 Open-world, high-stakes PvP

The brief's model of contested territory balanced by guarded high-security zones is sound. It is extended in three ways.

**Three security bands on one seamless island.** *Proposed.*

| Band | PvP | On death |
|---|---|---|
| Secured (capital and surroundings) | Consensual duels only | Keep everything; gear takes a condition hit |
| Patrolled (middle ring) | Allowed, but a crime under local law; guards respond with a delay | Drop carried cargo, keep equipped gear |
| Contested (outer territories) | Set by whoever holds the territory | Drop everything; a share is destroyed, the rest is lootable |

Friendly fire is always on (*Decided*, in [combat and the arena](02-combat-and-arena.md)), so "consensual duels only" cannot mean that shots do no damage in secured land. How the secured band protects players is Open, and is settled in the death and law documents.

**Faction is standing, not a creation choice.** *Decided.* Three hard factions split 150 players into groups too small to function, and players drift to the winning side. Standing with the Canon and the Apocrypha is earned by acts and can change. It has two layers: a slow, permanent reputation that opens licences and access, and a contribution record that starts empty every Dawn and decides which side's victory a character shares in.

**"Criminal" is a wanted status, not a faction.** *Decided.* It applies in a specific jurisdiction. How far local law goes is *Proposed*: the Canon's law applies in Canon territory, a guild's law in guild territory, and none in unheld land. This implements the brief's "guilds imposing their own local rules" directly, and it lets one character be a citizen in one valley and an outlaw in the next.

**The losing side is reinforced.** The NPC side that is losing gets reinforcements and pays better, which gives players a reason to join the underdog. *Proposed.*

### 5.3 Player-driven economy and territory control

**Dawn cycles.** *Decided.* Territory control at low population tends to end with one guild owning the map and everyone else leaving. So the world runs in campaigns of eight weeks, each called a Dawn, with a week of Dusk between them. A Dawn is won by a side — the Canon, the Apocrypha or the independents — on points for territory held, with later weeks counting more, and guilds are ranked inside that result. Winning gives prestige only. When the next Dawn opens, territory ownership and structures reset, and each territory's resource specialty, production bonus and NPC garrison are reshuffled. Characters, skills and blueprints persist; of everything else, one fixed-size vault and one capped purse cross. A Dawn is also the natural moment to add a territory, which lets one developer grow the island in steps. The full specification is [the Dawn cycle](01-dawn-cycle.md).

**The island remembers who held it.** *Decided.* Each territory keeps a permanent record of its holders, Dawn by Dawn. Ownership resets and the record does not. It gives nothing but the name on it.

**Few contestable territories.** With guilds of 5–20 members there must be fewer territories worth holding than guilds that want them. The first release has three, growing to six and later to about ten (section 7). Each has one capture objective, one resource specialty and one production bonus; the last two are reshuffled every Dawn. *Proposed.*

**Guild alignment carries a real trade.** A guild holds territory under a Canon charter, as an Apocrypha cell, or independently. Chartered and cell guilds receive an NPC garrison and pay a tithe. Independents get nothing and owe nothing. *Proposed.*

**Three rule levers for the holder:** tax rate, access policy (open, allies only, closed) and PvP law. More levers can come later. *Proposed.*

**Defender-set vulnerability windows.** A territory can only be captured during a daily window its holder chooses within prime time. This prevents 4 a.m. raids against an empty guild, which small populations cannot absorb. *Proposed.*

**Upkeep that grows faster than holdings.** Each additional territory costs disproportionately more to maintain, which caps empire size without a hard limit. *Proposed.*

**Few markets, few goods.** The target is three markets: the capital, the Apocrypha haven and a black market in contested land. The first release has two, with the haven and the black market as one unlicensed market. Hauling between markets is smuggling gameplay. The economy trades few distinct goods, because 150 players cannot keep thousands of listings liquid. *Proposed.*

### 5.4 Blueprint crafting and gear degradation

Degradation and full loot are two sinks on the same gear, and stacked naively they punish twice. The proposal is to make them one system.

**One condition track, two ways to spend it.** Every item has a condition value. Use wears it slowly. Repair restores it but lowers the maximum, so every item eventually dies. Death in secured or patrolled land takes a chunk of condition. Death in contested land destroys a share of what you dropped outright; the reference point is EVE Online, which destroys roughly half. Wear is the sink for players who do not die, and destruction is the sink for players who do. *Proposed.*

**Chassis plus parts.** A blueprint defines a chassis with part slots. A rifle might have barrel, receiver, magazine and optic. Parts are standardized, tradeable commodities, and customization happens at assembly within the chassis's fitting limits. This gives real variety while keeping the market small. *Proposed.*

**Maker's marks.** *Decided.* An assembled item carries the name of the character that fabricated it for as long as the item exists: through trade, theft and loot. A mark gives no bonus. It is how a fabricator becomes known, and with one character per account a name is worth keeping clean. *Proposed:* parts, ammunition and raw materials stay unmarked, so that they remain interchangeable and the market stays small.

**Blueprint originals and limited copies.** Originals are rare, researchable and improvable. Copies have a fixed number of runs and are a crafter's product in their own right. *Proposed, and deferred until after the first release.*

**Three tiers on a flat curve.** Issue, Field and Prototype gear. The top tier gives at most about 20% raw advantage over issue gear, plus more fitting room. With true aim, skill should beat gear, and a flat curve keeps new players relevant. *Proposed.*

### 5.5 Classless progression and true-aim combat

"Over 100 skills" is a content promise rather than a design. Without hard constraints it collapses into three meta builds and a balancing bill one developer cannot pay.

**Experience is earned from any activity and spent on skills.** *Decided.* Fighting, fabricating, hauling and trading all earn it.

**The loadout is the class.** A build is what you have equipped: an armor frame, modules and weapons, limited by the frame's power budget. Active abilities come from equipped modules, not from the skill list. Changing role means changing kit at a fabricator, not rerolling a character. *Proposed.*

**A character cannot learn everything.** *Decided.* Permanent specialization exists, and only in fabrication and salvage. How a character fights is never fixed by a permanent choice: a combat role is always a loadout. Specializations for combat were considered and not adopted.

**The cap falls on the trade side of the skill list.** *Proposed.* Skills for fighting, moving, hauling and trading are open to every character and can all be learned in time; a cap there would be a combat specialization under another name. Fabrication and salvage are divided into specializations. A character holds one, and its skills are closed to everyone else. Three are proposed for the first release, under working names: armorer, gunsmith and salvager. A specialization changes what a character can make or recover, not how well it fights. What each one opens is settled in the fabrication document.

**Specialists are needed, and never indispensable.** *Proposed.* With one character per account, a second character cannot cover a second specialization, so fabricators, salvagers and fighters have to trade with each other. At 50 players the specialist you need may be offline, so nothing a new player needs depends on one: the quartermaster sells issue gear, anyone can fabricate at the issue tier, and a specialist's goods stay on the market while their maker is away.

**A specialization is held for at least a whole Dawn.** *Proposed.* It can be changed only during Dusk, and the skills of the old one are given up.

**About twenty skills at the first release, growing to forty.** Skills unlock equipment and give modest efficiency bonuses, capped near 15%. Progression buys breadth of options, not vertical power. The specializations fit inside that count. One hundred skills is a destination for the live game. Skills are never lost on death. *Proposed.*

**Combat shape.** Specified in [combat and the arena](02-combat-and-arena.md). *Decided:* third person and truly aimed; 3–5 seconds to kill; a regenerating shield over plating that needs consumables to repair; two damage types; grounded movement with burst mobility from modules; friendly fire always on. *Proposed:* six inputs in a fight (two weapons, three modules, one consumable), and no hard crowd control such as stuns and roots.

## 6. What the concept art commits us to

![First environment concept](Art/EnvironmentConcept01.png)

The first environment concept is the committed art direction. *Decided.* It shows a faceted low-poly base with green emissive trim, small blocky soldiers, a wireframe hologram in a light beam, aircraft overhead and red-lit towers on a nearby ridge. That has consequences for gameplay, all of them *Proposed*.

- **Emissive color means ownership.** Trim lights show who holds a structure or territory, readable from a distance. In the concept, the hostile towers are identifiable by color alone.
- **The front line is visible from home.** Seeing enemy-held ground from the safe plaza is a compact-world feature worth designing the island around.
- **Blocky characters make fair hitboxes.** Simple body shapes let the server's hit volumes match what the player sees, which matters for true aim.
- **Readable silhouettes.** Clean shapes against dark surfaces suit aimed combat at range.
- **Low-poly is the scope plan.** It is what makes a custom engine and one artist viable.
- **Tone.** The concept is clean and almost cheerful, which contrasts with a totalitarian setting. That contrast can be the identity: a bright, orderly, printed world with something wrong underneath.

The rules that follow from it for shapes, color, light and assets are in the [art style guide](Art/Style/README.md). Two of them are *Decided*: each faction has its own color, the same for every viewer, with the Canon green and the Apocrypha red; and the Canon and the Apocrypha build from one kit of parts, orderly for the one and patched for the other.

Players have no vehicles at launch. *Decided.* The aircraft in the concept are world dressing and NPC transport.

**Jump gates connect what a side holds.** *Decided.* A player can step through a gate only to another gate that the player's own side holds, and not while carrying a Case or trade goods. So contested land is still crossed on foot, and hauling between markets (section 5.3) keeps its risk. Which places have a gate, and what a jump costs, are Open. *Since 2026-12-24* the hub has one, and it leads in turn to two islands off the coast that are reached no other way, for a trip that is earned; that price is *Proposed* ([ADR-094](ADR/ADR-094-the-printer-island.md), [ADR-096](ADR/ADR-096-the-gate-island.md)).

## 7. First-release scope and build order

The scope first drafted for this document was cut to roughly half for a team of two to three people, with several systems shipping in a simpler first form. The project is now built by one person, and the world was cut again to match; what changed is listed under the table. The second column is where later Dawns take it. The cut is *Decided*. Both columns are ceilings, not targets, and the mechanics they count stay as proposed in section 5.

| Area | First public release | Grown over later Dawns |
|---|---|---|
| World | Tessel as one island of about 20 km² (*Decided on 2026-12-23*), of which the capital, one unlicensed haven and three contestable territories are open; how much land that is, is *Open* | The rest of the island in stages, toward about ten territories; a separate Apocrypha haven and black market |
| Weapons | Four families in three tiers | Six families |
| Armor | Two frames (light, heavy) in three tiers | Three frames |
| Modules | About ten | About twenty |
| Skills | About twenty | About forty, then more |
| Raw materials | Five, with the best grades only in contested land | About eight |
| NPC types | Six | About twelve |
| Tradeable goods | Fewer than about a hundred | Fewer than about two hundred |
| The NPC war | Garrisons, patrols, and scheduled convoys and raids | A simulated front line |
| Blueprints | Fixed blueprints; chassis-and-parts assembly | Originals, copies and research |
| Player vehicles | None | None |

**The cut for one developer.** *Decided.* Since 2026-12-23 the world is planned for a full team and is no longer cut for one (the first row below). The other rows, and every other cut in this document that was sized for one person, stand for now (*Decided on 2026-12-23*) and are looked at again when the team exists. Sizing the cut for one person changed the rows that follow from who builds the world and who is there to test it. The table above carries the new world; the arena's numbers are in the build order below and in [combat and the arena](02-combat-and-arena.md).

| What | Sized for two to three | For one |
|---|---|---|
| World at first release | About 9 km² (3 km square) | About 4 km² (2 km square), growing to about 9 km². Replaced on 2026-12-23 by the island of about 20 km² that opens in stages |
| Contestable territories at first release | Five or six | Three, growing to six |
| Arena | Up to sixteen players | Up to eight players |
| The arena's focused group fight | Five against five, all players | Three against three players, and five against five with AI soldiers in the seats no player fills |

**The population target does not move.** *Decided.* A world must still be fun at 50–200 concurrent players. Pillar zero, the market sizes and the guild sizes hang on it, and a thinner target would thin the thing section 4 says a sandbox dies of. What shrinks is what one person has to build, not how many people it is built for. A world of 4 km² is denser at the same population, which suits a full-loot game; whether 200 players crowd three territories is watched from the first Dawn. The island decided on 2026-12-23 is five times that, so how much of it is open at once is what keeps this true: at 50 players all 20 km² give an encounter about every eight minutes, and 4 km² of it about every minute and a half ([the open world](06-open-world.md), section 3). Who builds 20 km² is that document's decision 14, still *Open*.

Three against three is a weaker test than five against five: three attackers take about 1.25 seconds to kill a heavy frame on paper, where five take 0.75. That is why the fight of five keeps its place with AI soldiers making up the numbers, and it only holds if AI soldiers focus fire as players do.

The content rows are not touched: weapons, frames, modules, skills, materials, NPC types and goods stay at the earlier cut. Whether they shrink as well is *Open*.

**Build order.** *Proposed.* Each step is playable on its own, and public playtests start at the first one, because population and feedback are the scarcest resources.

0. **MVP.** *Decided.* One player in a gunfight against AI soldiers on one small chunk of terrain, with the client and the server in one executable talking over MsQuic on localhost. It answers whether a truly aimed gunfight feels good over the real network path, and nothing else. The arena was too large to be a first build. The full specification is [the MVP](03-mvp.md).
1. **Arena.** *Decided.* A PvE proving ground: up to eight players on one small map complete orders against NPC soldiers and misprints for XP and money. Friendly fire is on, so players can fight each other, but no PvP mode is built. Saves are simple files that can be wiped. It proves true aim, the netcode, the feel of power armor and the order loop, and its developer can play it alone, which a PvP arena would not allow. Its tests include a focused fight of three against three players, and one of five against five with AI soldiers in the seats no player fills, to find out early whether support has time to act. If this is not fun, nothing after it matters. It is built in two parts (*Decided*): a solo slice first, which is specified in [the first outing](04-first-outing.md), and the rest after it.
2. **Loop.** *Decided.* A thin slice of the whole game rather than a thick slice of one system. It adds accounts and real persistence, the three security bands on a first piece of Tessel, the death and loot rules, salvage sites in the wilderness, and a single recipe that turns salvage into equipment. Trade is hand to hand. It passes when a tester can do all of this in one session without accepting an order:
   1. leave the protected settlement;
   2. hunt, and recover materials;
   3. meet another player without planning to;
   4. fight, cooperate or keep away;
   5. return with the salvage;
   6. have another player fabricate something from it;
   7. risk that equipment on the next trip out.
3. **Economy.** The rest of fabrication with chassis and parts, the specializations, the markets, and the floor and ceiling prices.
4. **Territory.** Capture objectives, holder rules, garrisons and patrols, and the first Dawn.

## 8. Risks

| Risk | Why it matters | Mitigation |
|---|---|---|
| Custom engine plus MMO plus one developer | The largest single threat to shipping. Years can go into technology before anyone knows whether the game is fun. | The build order in section 7: prove the combat loop in an arena first, and keep every step playable. The first-release cut. Each Dawn adds content instead of the launch carrying all of it. |
| Key-person dependency | With two or three people, one departure can end the project | Decisions are written down here and as ADRs; no subsystem is understood by one person only |
| Fairness between players is proven late | The first build is PvE, so the riskiest test in the project waits | NPCs and players share one hit test, friendly fire is on from day one, and every milestone includes a session in which two parties contest the same orders |
| Empty-world spiral | The failure mode of the whole genre | Pillar zero |
| Free roam becomes a grind | Hunting for its own sake is what wore out the original Earthrise's first players | The land pays through salvage carried under risk, its sites move, and the test in section 4 is played without orders |
| The second build step grows | It now carries persistence, the death rules and a first economy at once | One recipe, one kind of salvage site, trade by hand and no market; everything else waits for the third step |
| Cheating | Aimbots and wallhacks are profitable under full loot | Server authority, visibility filtering, anti-cheat from the first milestone; under buy-to-play a banned account costs a new purchase |
| Snowballing dominance | One guild owns the map and the rest leave | Dawn cycles in which nothing that wins fights crosses in bulk; growing upkeep; vulnerability windows |
| Faction imbalance | Players join the winner | Standing instead of hard factions; the losing NPC side is reinforced |
| Illiquid market | 150 players cannot fill thousands of listings | NPC floor and ceiling, few goods, few markets |
| Off-hours raiding | Small guilds cannot defend around the clock | Defender-set windows |
| Throwaway accounts, spies, real-money trading | Cheap accounts make all three cheap | Buy-to-play, and one character per account per world. That reduces spying and real-money trading; it does not remove them |
| Success outgrows the world | Buy-to-play sells accounts without limit, but a world seats 200 at once, which serves an active population of perhaps ten times that. Beyond it, paying players queue | *Proposed:* sell access in batches matched to what a world can seat, raise the cap as Tessel grows, and reopen the parallel-worlds decision if queues persist |
| Skill bloat and meta convergence | Balancing cost | The loadout is the class; twenty skills at first, not a hundred |
| A needed specialist is absent | At 50 players the one armorer may be offline, and fabrication stalls | The quartermaster sells issue gear, anyone fabricates at the issue tier, and a specialist's goods stay on the market while their maker is away |
| Latency | True aim is unfair across continents | A world serves one region |

## 9. Open decisions

No owner decision is open at this level. Open questions now live in the system documents; [combat and the arena](02-combat-and-arena.md) lists four in its section 13. The remaining system documents are *Proposed* in the order the build needs them (section 7):

1. **Death, loot and condition.** The three security bands in detail, how secured land protects players while friendly fire is on, whether there is a downed state, and the single condition track.
2. **The land.** The wilderness between the settlements: what it is, the sites the system places and moves, salvage, what misprints leave behind, and what a player does there without an order. That this document exists, and that it comes before fabrication, is *Decided*.
3. **Fabrication and the economy.** Chassis and parts, the specializations, the markets, the floor and ceiling prices, the purse, maker's marks, and what NPCs drop.
4. **Territory and law.** Capture, vulnerability windows, upkeep, the holder's rules and the record of holders.
5. **Standing and the NPC war.** Reputation, contribution, the Apocrypha as an issuer of orders, garrisons, patrols, convoys and raids.

## 10. References

- Earthrise timeline and closure: [Engadget, "Earthrise shutting down today"](https://www.engadget.com/2012-02-09-earthrise-shutting-down-today.html); [Wikipedia, Earthrise (video game)](https://www.wikipedia.org/wiki/Earthrise_(video_game)); [Delisted Games](https://delistedgames.com/?p=26476).
- Rust map size against population: [XGamingServer, map size guide](https://xgamingserver.com/blog/rust-map-size-and-best-seeds/); [BerryByte, map sizes explained](https://blog.berrybyte.net/rust-map-sizes-explained-which-one-is-right-for-your-server/).
- The original's free-roam hunting: [Gamereactor, "Earthrise first impressions"](https://www.gamereactor.eu/earthrise-first-impressions/).
