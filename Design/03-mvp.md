# Vector:Dawn — The MVP

This document specifies the MVP: the first thing that is built, before the arena. It is one player in a gunfight against AI soldiers on a small piece of Tessel. It exists to answer one question, and everything that does not serve that question waits for a later step.

It builds on the [design foundation](00-foundation.md) and on [combat and the arena](02-combat-and-arena.md), and uses the same statuses: **Decided**, **Proposed** and **Open**. All numbers are starting hypotheses for tuning unless marked Decided.

## 1. Decisions

Everything in this table is **Decided**.

| Area | Decision |
|---|---|
| Place in the build order | The MVP is step 0. It comes before the arena, which was too large to be a first build |
| Who builds and plays it | One developer, alone. It must be playable and testable by one person on one machine |
| Players | One human player. Every other combatant is an AI soldier, and all of them are hostile. No squadmates |
| Transport | MsQuic, with the client connecting to the server over localhost inside the one executable ([ADR-005](ADR/ADR-005-msquic.md)) |
| Landscape | One small chunk of real terrain. Rendering the island at scale comes later |
| Characters | The existing soldier and rifle under [`Art/Model`](Art/Model/README.md) |
| Scope | The cut in section 3 |

## 2. The question it answers

**Does a truly aimed gunfight in power armor feel good over the real network path?** *Proposed as the governing question.*

The two largest unknowns of the project are in that sentence: the feel of the fight, and a server-authoritative shooter on a custom engine. The MVP puts both in front of the developer as early as possible.

It does not answer whether the order loop holds an evening, whether a group fight leaves time to act, or whether player against player is fair. Those remain the arena's tests ([combat and the arena](02-combat-and-arena.md), section 11). So the MVP is a go or no-go on the gunfight, and not on the project.

## 3. Scope

The cut is *Decided*. The numbers in it are *Proposed*.

| Area | In the MVP | Waits for the arena or later |
|---|---|---|
| World | One terrain chunk about 250 m across, with boxes placed on it as cover | The island, buildings, the hub, sites |
| Frame | Light only, with a regenerating shield over plating | The heavy frame, the repair consumable |
| Weapons | Pulse rifle and autorifle | The scatter caster and the marksman rifle; heat and ammunition as an economy |
| Modules | Dash | Every other module, including the ward |
| Enemies | AI soldiers on the light frame, arriving in waves | Misprints, the other soldier types, cover behavior |
| Players | One | Other human players, parties, allied AI |
| Network | The server behind the transport seam at thirty steps a second; MsQuic over localhost; a self-signed certificate; simulated latency; client prediction; rewind for instant hits; bolts simulated on the server | A server executable, a second machine, the line-of-sight filter, anti-cheat |
| Characters | The skinned soldier with the clips section 6 lists, holding the rifle | New clips beyond those section 6 lists; other models |
| Client | Third-person camera with shots from the muzzle; a minimal HUD; gunfire and hit sounds | Menus, the shoulder swap, final art |
| Session | The player reappears in place, and the waves do not end | Orders, XP, money, the quartermaster, saves |

Loot and the death rules, fabrication, the market, territory and accounts are out, as they already are for the arena.

Two weapons are kept, and not one, because the rule that bolts break shields and slugs break plating is the core of the fight and cannot be judged with one damage type.

## 4. The network in one executable

The client and the server run in one process and talk over MsQuic on localhost. *Decided.* The client reaches the server by that path and by no other, as [ADR-002](ADR/ADR-002-project-layout.md) requires. Three things follow. *Proposed.*

- **A certificate.** QUIC has no unencrypted mode, so the server needs a TLS certificate even on localhost. The MVP generates a self-signed one at start-up, and the client skips validation in this development configuration only. That exception is recorded as an ADR when it is built, because it must not reach a public build.
- **A latency dial.** Localhost has no delay, so prediction and rewind would never be stressed. A layer at the seam adds delay, jitter and loss on request, and the fight is tuned with it switched on.
- **The first wire-protocol choice.** Movement and state travel as QUIC datagrams, and whatever must arrive travels on a stream. ADR-005 leaves the wire protocol to an ADR of its own, and the MVP is where it is written.

The requirements in [combat and the arena](02-combat-and-arena.md), section 8, apply unchanged, except that server-side visibility filtering waits for the arena: with one human player there is nobody to hide an enemy from.

## 5. The landscape

**The terrain is a heightfield.** *Proposed.* A grid of heights at a spacing of about two meters, drawn as one mesh with flat, faceted shading and no textures, which is the look of the first environment concept. The server collides and tests shots against the same heightfield that the client draws.

The MVP builds one chunk and nothing that exists for scale: no chunking, no level of detail and no streaming. Those arrive with the first piece of Tessel in the Loop step.

Terrain is in the MVP for two reasons. A flat floor flatters a gunfight, because slopes and sightlines change grounded movement and the dodging of bolts. And the representation reaches into server collision and AI movement, so choosing it late means building those twice. A heightfield is enough for the whole game, because underground routes are already ruled out (foundation, section 5.1).

## 6. The soldier and the rifle

The player and AI share the [soldier and rifle](Art/Model/README.md). The soldier has 20 bones and 14 clips. Green shell plates, a reflective gold visor and a stepped helmet distinguish the frame. The lime lights mark faction ownership in the preview. The rifle attaches to the right hand. The optional animated rifle moves the magazine in sync with the left hand.

| Purpose | Clips | Playback |
|---|---|---|
| Standing and sighting | Idle, Aim | Loop |
| Travel | Walk, Run, Sprint, StrafeLeft, StrafeRight | In place at 1.6, 5.5, 7.5, 5.5 and 5.5 m/s respectively |
| Weapon and damage | Shoot, HitReaction, Reload | Independent upper-body actions lasting 0.10, 0.10 and 2.0 seconds |
| Falling | Death, DeathLeft, DeathRight, DeathForward | Full body, hold the last pose. Death falls backward |

**Client playback.** *Proposed.* [SoldierPose.h](Art/Model/SoldierPose.h) implements a CPU reference. Mirror X at load as specified by [ADR-007](ADR/ADR-007-world-conventions.md). Drive locomotion from distance travelled. Use the speed in [Tuning.h](../GameCommon/Tuning.h) and keep combat timers independent of the gait. At a sideways sprint, advance a strafe at 7.5 / 5.5 times its authored rate.

- Aim and pitch the upper body while keeping the moving pelvis and legs. Each Fired event starts recoil. A Hit event adds a flinch without restarting the stride or cancelling recoil. At 30 Hz the autorifle fires every three ticks and the pulse rifle every five. The shorter interval accommodates the entire recoil.
- On Killed, project the shot direction onto the victim's right and forward axes. Choose the dominant direction and play the corresponding fall once. Death overrides the upper-body actions.
- The dash still relies on movement and a flare. A dedicated backward gait and diagonal blends remain open. Reload is available as an animation. The current simulation has no magazine timer.

The asset tests exercise poses and weapon attachment on the CPU. The game's own reader, skinned pipeline and animation are in [ADR-019](ADR/ADR-019-skinned-meshes.md) and [ADR-020](ADR/ADR-020-soldier-animation.md): changes of gait are blended, and backing up is the Run clip played backward until there is a clip for it. Drawing the soldiers in the executable remains.

## 7. The AI soldier

An AI soldier uses the player's body, weapons and damage rules, and its shots go through the same server test as the player's. *Decided, in [combat and the arena](02-combat-and-arena.md).* It needs three behaviors in the MVP. *Proposed.*

1. Move to a position.
2. Shoot the way a player does, with a reaction delay and an aim error, so that its bolts can be dodged.
3. Fall back when its shield breaks.

One player under the fire of several soldiers dies quickly at a time to kill of three to five seconds. Waves therefore start at one or two soldiers and grow, and the size at which the fight stops being fair is one of the things the MVP measures. After the first play test the soldier was made easier in how it behaves, not in what its weapons do: it reacts later, strays wider, fires in bursts, the waves grow every second wave up to five soldiers, and a player still standing is made whole between waves ([ADR-014](ADR/ADR-014-ai-soldiers-and-waves.md)).

## 8. When it passes

*Proposed.*

1. **Fights finish in the decided band.** A duel against one soldier lands at three to five seconds at perfect accuracy. (Since the second play test the MVP's soldiers are weaker than the player, so that the band holds at a person's accuracy of about four shots in ten, and their difficulty is a setting: ADR-014.)
2. **Shots land where they are aimed** with 100 milliseconds of simulated latency switched on.
3. **The server keeps its pace.** Thirty steps a second with the player and a full wave, with the step time recorded.
4. **It is worth playing again.** The developer chooses to play it the next day.

The fourth test is one person's judgment and nothing more. It is enough to decide whether to build the arena, and not enough to decide anything about other players.

### How it ended

**The developer closed the MVP on 2026-12-22** ("ok, this phase is done. Let's close it and move on"), after four play tests in one day. *Decided.* What the four tests of this section showed, from his run reports and his words:

1. **Fights finish in the decided band: not demonstrated in play.** The unit tests hold a duel at perfect accuracy between two light frames inside the band. Nobody timed a duel in play, and the soldiers he ended on are no longer light frames: they have 0.6 of the player's shield and plating (ADR-014).
2. **Shots land where they are aimed: demonstrated for slugs, not for bolts.** With the latency on he landed 39% of his shots in the run he fought with the autorifle, and 64% of his slugs in the last one, from behind a wall. His bolts landed 18% until the server tested them against what he saw and they flew twice as fast (ADR-015); after that change he fired 28 bolts in all, which shows nothing.
3. **The server keeps its pace: demonstrated.** In his last run, 7306 steps to wave 13 with five soldiers standing at most: mean step 0.94 milliseconds, longest 16.7, none longer than a tick, and steps started 0.6 milliseconds late on average.
4. **It is worth playing again: not demonstrated.** He said the looks were good and moved on to the next step the same day; he did not say he would play it the next day, and nobody asked.

Also not shown: whether the starting difficulty is fair. His last run, without a death and 45 soldiers felled, was fought from behind a low wall that the soldiers of that build could not see over. They can now (ADR-014), and that soldier has not been played.

## 9. Risks

| Risk | Why it matters | Mitigation |
|---|---|---|
| The engine swallows the MVP | Renderer, skinning, collision, audio and transport are all new, and all of them come before the first shot | The cut in section 3; one chunk, one frame, one enemy type; no tools that the MVP does not need |
| Localhost hides network problems | A fight tuned without delay feels wrong on a real connection | The latency dial, switched on while tuning |
| Soldiers are dull or unfair to fight alone | One player against several aimed shooters has little room | Small waves that grow; reaction delay and aim error as tuning values |
| The development certificate survives | A client that skips validation is open to anyone on the path | An ADR when it is built; the skip exists in the development configuration only |
| The MVP is mistaken for the go or no-go | It proves the gunfight to one person | Section 2 says what it does not answer; the arena keeps its seven tests |

## 10. Open questions

Both questions that stood here are settled.

1. **The team.** *Decided.* The project is built by one person, and the foundation says so. What that does to the first-release cut and to the arena's group fight is decided in section 7 of the [foundation](00-foundation.md).
2. **A time box.** *Decided.* There is none. The MVP ends when the pass criteria of section 8 are met, and not on a date.

These are engineering decisions, recorded as ADRs when they are built and not before: the shape of the renderer, the wire protocol, the development certificate, and the terrain's file format.
