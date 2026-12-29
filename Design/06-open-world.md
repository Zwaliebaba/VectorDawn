# Vector:Dawn — The Open World

This document proposes how the world grows from today's 512 m of land to one island a player crosses on foot: out of the capital's plaza, through an industrial edge, over open country, past a military installation, across a mountain pass and into a crashed alien spacecraft, with each of those visible from the others. It is the short form of the architecture review of 2026-12-23, which was made against `main` at commit `fa2154d` and holds the comparisons, the worked examples and the sources: [VectorDawn open-world architecture review](https://claude.ai/artifact/V92kZbpv9JGpRzGdnf9L4g).

It uses the same statuses as the [design foundation](00-foundation.md): **Decided**, **Proposed** and **Open**. **Everything here is *Proposed* unless marked otherwise.** Nothing in it is authority for code until its decision in section 2 is marked *Decided*, and no ADR is superseded by this document; each change to one is made by a new ADR with the code that implements it.

Every number carries its kind. **Measured** was read from a run or from the code. **Calculated** follows by arithmetic from stated inputs. **Estimated** is a judgment. No benchmark was run for this document, and nothing in it was measured on the Snapdragon X that sets the floor.

## 1. Where it stands

The code today, checked in the tree:

| Fact | Where | Kind |
|---|---|---|
| The walkable land is one height grid, 2 m between samples, two triangles per cell, at most 4,097 samples a side | `GameCommon/Heightfield.h`, `GroundFile.cpp` | Measured |
| The landscape build already makes facets of about 11 m and then ray-casts them onto that grid | `Design/Art/Blender/build_landscape.py` (`FACET_METERS`, `delaunay_2d_cdt`, `ray_cast`) | Measured |
| The far land and the skyline capital are separate hand-made models, never walked on | `FarLand.cmo`, `Capital.cmo` | Measured |
| Nothing is culled, instanced or indexed, and no mesh has a distance version | `VectorDawn/WinMain.cpp`, `NeuronClient/Mesh.h`, `MeshVertex.h` | Measured |
| A static buffer upload waits for the GPU to go idle | `NeuronClient/GraphicsDevice.cpp` (`CreateStaticBuffer`) | Measured |
| Collision is axis-aligned boxes over the height grid, and every query scans every box | `GameCommon/Arena.cpp` | Measured |
| The server serves one client and sends every soldier's position as three floats. *Since 2026-12-23 it holds a session for each client ([ADR-055](ADR/ADR-055-a-session-for-each-client.md)); the positions are unchanged* | `GameLogic/GameServer.cpp`, `GameCommon/Protocol.h` | Measured |
| A player runs at 5.5 m/s, sprints at 7.5 and dashes at 22.5 for 8 ticks; the server steps 30 times a second | `GameCommon/Tuning.h` | Measured |
| The longest weapon reach is 120 m | `GameCommon/Weapon.h` | Measured |
| The far plane is 7,000 m with reversed depth | `NeuronClient/Camera.h` | Measured |

Two things follow. The world is drawn today with vertex colors only and its triangles are meters wide, which keeps away the two costs that make other open worlds need virtual texturing, virtualized geometry and heavy streaming. Textures are wanted later (*Decided*, Stefan, 2026-12-23: "I do want textures also in the future"), so the first of those two holds only as far as section 4's *Textures* keeps it. And the gaps that do stand between this build and the journey are elsewhere: collision, the server, and the tools to make the content.

## 2. Decisions

Fifteen decisions were put to Stefan on 2026-12-23. All fifteen are answered. Three answers went against the recommendation (2, 5 and 14), and the sections below follow the answers. What a decision did not ask stays *Proposed*: the numbers, the formats and the order of work.

| # | Decision | Recommended | Changes if taken | Status |
|---|---|---|---|---|
| 1 | World size and how it opens | A 6 × 6 km island, about 20 km² walkable, in a 16 km frame; territories open in stages | [Foundation](00-foundation.md) §3 and §7, changed with this answer | **Decided** on 2026-12-23: the 6 × 6 km island, opening in stages |
| 2 | What the terrain is | The authored facets, drawn and collided with; the 2 m grid becomes a derived cache | ADR-008 and ADR-033 stay; the ground file's limits change | **Decided** on 2026-12-23: the 2 m grid stays the truth. **Reversed** later that day, after the grid was seen drawn: the facets are the ground ([ADR-074](ADR/ADR-074-facets-are-the-ground.md)) |
| 3 | Overhangs, bridges, turned buildings, mesh collision | Allow them | ADR-030, ADR-033 | **Decided** on 2026-12-23: allowed |
| 4 | Collision and path code in-house or from a library | In-house; rule R14 stays | Nothing; confirms `AGENTS.md` R14 | **Decided** on 2026-12-23: in-house |
| 5 | The sun | Keep it fixed | ADR-047, ADR-048 and the style guide's color table | **Decided** on 2026-12-23, against the recommendation: plan for time of day |
| 6 | The hand-made far land and skyline capital | Retire them; all far geometry is generated from the real land and city | ADR-040; ArtBrief §12 | **Decided** on 2026-12-23: all far geometry is generated; `FarLand.cmo` and `Capital.cmo` go when the build makes their replacements |
| 7 | The color of a site's lights | From a table by holder, while the game runs | ADR-046, ADR-049 | **Decided** on 2026-12-23: from a table, while the game runs |
| 8 | Renderer groundwork | Indexed meshes with a record per face, pooled buffers with background uploads, instanced draws, recording on several threads | ADR-012 | **Decided** on 2026-12-23: all four approved |
| 9 | Hardware floor | Feature level 12.0 and shader model 6.7; no mesh shaders | Nothing; confirms ADR-044 | **Decided** on 2026-12-23: the floor stays, no mesh shaders |
| 10 | A server of its own for many players | Yes, sending each player only the bodies within 300 m | ADR-002 (its open item), ADR-009, ADR-015 | **Decided** on 2026-12-23: a server of its own, bodies sent within 300 m. *Decided later that day:* for now the server stays in the client's executable; the rest stands |
| 11 | Fairness across graphics settings | Fog, visibility of players and everything that can hide one are the same at every setting | New rule | **Decided** on 2026-12-23: a rule |
| 12 | Hand-built places and interiors | The capital, the spacecraft and about five named places; interiors only in the spacecraft and about six capital buildings | [Foundation](00-foundation.md) §2, §3 and §5.1, changed with this answer; [first outing](04-first-outing.md) §5 keeps its rule for the outing | **Decided** on 2026-12-23: a few hand-built places, few interiors |
| 13 | How the world is authored | Blender, plus an edit mode in the game, and one build that makes the packs | New | **Decided** on 2026-12-23: Blender plus an edit mode in the game |
| 14 | Which team the plan assumes | Keep the one-developer plan as it is and record the full-team plan beside it | [Foundation](00-foundation.md) §2 and §7, changed with this answer | **Decided** on 2026-12-23, against the recommendation to record both plans: plan for the full team, about 12 engineers and about 12 world content staff, as a planning assumption and not a hiring promise |
| 15 | What kind of textures come later | Shared tiling surface materials on the facets; far versions stay vertex-colored | [Style guide](Art/Style/README.md) §6, changed with this answer | **Decided** on 2026-12-23: shared tiling surface materials, with color, normal and roughness |

Decision 14 is the one the others rest on, and it is decided for the full team, so sections 6 and 7 are sized for one. The foundation's other cuts for one developer (weapons, armor, modules, skills, the arena) stand for now, *Decided on 2026-12-23*, and are looked at again when the team exists. Until that team exists, the work one person can start is phase 1 and the first experiment.

## 3. The world

### Size

Area follows from players. Half the players of a world are taken to be in the field, each noticing another within 240 m while moving at about 7 m/s, so a player meets someone every 1 / (density × 240 m × 7 m/s) seconds. *Calculated from an estimated model.*

| Walkable | 50 players | 100 players | 200 players |
|---|---|---|---|
| 4 km² | 1.6 min | 48 s | 24 s |
| 12 km² | 4.8 min | 2.4 min | 1.2 min |
| 20 km² | 7.9 min | 4.0 min | 2.0 min |
| 40 km² | 15.9 min | 7.9 min | 4.0 min |

Twenty square kilometers is the largest land that still gives an encounter every few minutes across the foundation's 50 to 200 players. Sprinting the 6 km across takes 13 minutes. *Calculated.* The foundation's "growth means more worlds, not bigger ones" is untouched: this is the size of one world.

### Frame and cells

- **The frame** is 16,384 m square. The island of 6,144 m sits in it, with sea to the west and mountains that are looked at and never walked to the north.
- **A cell** is 256 m. The frame is 64 × 64 cells and the island 24 × 24, which is 576 cells.
- **A quadtree** of seven levels lies over the cells. Each node holds a generated far version of everything below it.
- **Coordinates** stay single-precision meters from the frame's center, drawn relative to the camera. At 8 km a float resolves under a millimeter. *Calculated.*

### The journey

The route of about 5 km fixes the layout: the capital on the southern plain, its industrial edge to the north of it, open country with site sockets, a military installation below the range, one pass at about 520 m, and the spacecraft in the high valley behind it. The hull is about 1,200 m long, so its spine shows over the ridge from the plaza and the capital's towers show from the hull. The map is in section 5 of the review.

## 4. Architecture

The review compared four designs and scores them 4.35, 3.82, 3.35 and 3.05 on a weighted matrix (*Estimated*; its section 6). The recommended one is the **resident faceted world**: nearly everything the eye needs stays in memory, and only fine detail streams.

```mermaid
flowchart LR
    subgraph Authoring
        B[Blender regions] --> W[WorldBuild]
        E[In-game edit mode] --> W
    end
    W --> P[World packs with one hash]
    P --> S[Server: StaticWorld]
    P --> C[Client: StaticWorld]
    P --> R[Client: Residency]
    S --> G[EntityGrid 32 m]
    G --> I[InterestManager 300 m]
    I --> N[Snapshots, delta and quantized]
    N --> C
    R --> Q[Quadtree visibility and LOD]
    C --> Q
    Q --> D[Draw list: instanced, culled]
```

### Terrain

**The facets are the terrain.** *Decided on 2026-12-23* ([ADR-074](ADR/ADR-074-facets-are-the-ground.md)), reversing the decision of that morning that the 2 m grid stay the truth. The triangles the landscape build makes from the artist's lines are what is drawn, walked on and shot at. A grid of heights is still made from them, and is derived: path finding and the far shadows read it, and nothing is drawn from it.

- **Why it was reversed.** *Seen on 2026-12-23* on the x64 laptop, in the flight of ADR-056: the same land drawn from the 2 m grid read as smooth shading with stair-stepped creases and cliffs, where the far land's own facets beside it read as the game's art. Stefan: the facets are what he likes most, and the grid is "more smooth, but not in line with the game art". About 60% of grid cells cross a facet edge (*calculated*), so a grid cannot show the facets it was cast from.
- **What it saves.** The facets are about a fifth of the grid's triangles for the same land (*calculated*), and need no skirts.
- **What it costs.** `Heightfield` stops being what a body stands on: the floor under a point and a ray against the ground are asked of triangles, through the solids of ADR-058 and ADR-062, which already hold triangles by where they stand. All tiles no longer share an index buffer, because facets are not regular. The ground file is no longer the ground: the facets travel in the pack (ADR-072), and the derived grid with them.
- **How large a facet is.** *Decided on 2026-12-23:* 11 m at the hub and at sites, where people fight, 20 to 44 m on open land between them, and a cliff's brink and foot are edges of the facets. The far land that was liked has 20 to 82 m. *Seen in a mock-up on 2026-12-23:* facets of 11 m drawn as they are still read fairly smooth on a far hillside, and a cliff is ragged unless its brink and foot are edges of the facets, as the far land's build makes them.
- **Distance versions** are fewer and larger facets of the same land, made by the build. Whether a switch between them shows is not answered: the experiment of section 7 was on the grid.
- **Beyond the island,** where nobody walks, the land is facets from the same lines and the same build, as before.

- **Overhangs, bridges and holes are allowed.** *Decided on 2026-12-23.* The build's facets are one height over each point, so these are not made by it: a bridge, a cliff that leans out and a deck are triangle meshes of their own beside the facets, collided with in the same way, and an opening into the ground is facets left out with a mesh behind them.
- **Not chosen:** clipmaps and continuous distance morphing. Their vertices move with the camera, and on flat-shaded ground every move changes a triangle's brightness. That is an inference; no source on it was found.
- **Not planned:** terrain that changes while the game runs, and generated terrain.

### Distance

Each terrain tile and each kit piece has four distance versions made by the build, and each quadtree node a merged far version of its buildings. A version is used when its error on screen is at most one pixel: error in pixels = error in meters × K ÷ distance, with K = 988 at 1080p, 1,318 at 1440p and 1,977 at 4K for the camera's 1.0 rad field of view. *Calculated.*

| Band | Distance | What is drawn |
|---|---|---|
| Full | 0 to 256 m | Tiles and pieces at full detail, clutter, interiors, moving shadows |
| Reduced | 256 to 1,024 m | Lower versions, no clutter, four shadow cascades of 2048² ending here |
| Distant | 1 to 16 km | Node proxies, far shadows from horizon angles and a slow far shadow map, lights as instanced points |

A landmark is one asset of the world, not of a cell, with its own chain of versions. The hull seen at 4 km and walked through at 1 m is the same asset by hash.

### Textures

**The world gets textures later.** *Decided, 2026-12-23.* The kind is **shared tiling materials**, the first row below. *Decided on 2026-12-23.* The other two rows are kept to show what was not chosen and what it would have cost. *Sizes calculated for BC7 with mips: 1.4 MB at 1024², 5.6 MB at 2048².*

| Kind | What it asks of the architecture | Memory |
|---|---|---|
| **Shared tiling materials**: a palette of surfaces (plate, rock, paving) laid over the facets, tinted by vertex color | A material index in the face record, texture coordinates from position or in the vertex, one texture array. Stays resident. Streaming, far versions and the server are unchanged | 64 materials at 1024² are about 180 MB with color, normal and roughness, the roughness stored in the color map's alpha. Color only would be about 90 MB |
| **Unwrapped textures per model** | Texture coordinates in every vertex, mip streaming as a second residency tier, baked atlases for every proxy, a texture stage in the build | Hundreds of megabytes to gigabytes; the low tier's 1 GB of VRAM becomes the binding limit |
| **Unique texture over the terrain** | Virtual texturing or a clipmap of texture, and painting tools | Set by the cache, about 250 to 500 MB; the largest engineering cost of the three |

What holds for all three, and is therefore built in from phase 2 on whatever the answer:

- **Formats leave room.** The static vertex format reserves texture coordinates, the face record a material index, and the pack format a texture section with mips stored smallest first.
- **Far versions stay vertex-colored.** Beyond the reduced band a texture averages to one color per facet, which is what a proxy already stores. Proxies need no atlas unless models carry unique textures.
- **Residency can carry mips.** The state machine of *Streaming* below is the same for a mip level as for a cell's detail, with its own budget.
- **The fairness rule extends to them:** texture quality is a setting, and no texture decides whether a player is seen.

So the palette is resident, about 180 MB on top of the geometry, and the low tier may hold it at half size. Had unwrapped or unique textures been chosen, three statements elsewhere in this document would have stopped holding: that only detail streams, the resident memory figure, and that virtual texturing and DirectStorage are left out. *Open:* how many surfaces and at what size.

*Built on 2026-12-28* ([ADR-104](ADR/ADR-104-what-printing-leaves-on-a-surface.md)): paving, plate and rock at 1024², 8.4 MB together. They hold a tone, a roughness and a relief, and no color, because the faces have it. The time they take on a GPU is not measured.

**A surface carries color, normal and roughness.** *Decided on 2026-12-23,* from a mock-up of the plaza and a rock face, by day and with the sun 9 degrees up. It was drawn on the CPU with the game's daylight and is not a game frame. What it showed, and what follows:

- **The moving sun is the reason.** By day the plaza gains little from the two extra maps. At a low sun the relief follows the light, which relief painted into a color map cannot do.
- **Two textures a surface, not three.** Roughness goes in the alpha of the color map, which BC7 stores at no extra size.
- **The flat pipeline needs a sun highlight,** which it did not have then and has since 2026-12-28 ([ADR-103](ADR/ADR-103-what-surfaces-throw-back.md)). Most of the shine on the plaza at a low sun comes from it and not from the maps, so it is worth building first.
- **Relief stays gentle.** Strong relief on the rock drowned the facets, against the style guide's first principle.
- *Decided on 2026-12-23:* the highlight is on at every graphics setting, because its glare can hide a player and no setting may change what a player can see. Lower settings shrink the maps and never remove it, so slower machines pay for it too.
- *Proposed:* far versions stay vertex-colored but take the highlight too, with one roughness a face. Otherwise a low sun would show where the detail ends.
- *Not checked:* flicker in motion. The game had no antialiasing then and has four samples to a pixel since 2026-12-28 ([ADR-101](ADR/ADR-101-four-samples-to-a-pixel.md)), which smooths edges and not what a texture does within a face, and fine relief with a highlight is where it would show. *Proposed:* the build adds the slope that a smaller mip loses to that mip's roughness, as the mock-up did.

### Streaming

Terrain in its lower versions, proxies, kit pieces and far lights are **resident**: about 170 MB on the client, an estimate made for facet terrain, which is what the terrain is again since ADR-074. Full-detail tiles are kept only near the player. Only detail streams: clutter, interiors, the nearest versions of landmarks.

| Value | Start with |
|---|---|
| Detail loads within | 384 m |
| Detail unloads beyond | 512 m |
| Loads in flight | 4 |
| GPU upload per frame | 4, 8 or 16 MB by tier |
| Look-ahead along the player's motion | 4 s |

A cell's detail moves through Unloaded, Queued, Reading, Decoding, Uploading, Resident and Retiring, with Canceled and Failed beside them. Because the resident tier always holds a picture, a late load shows less detail and never a hole. A jump gate pins its destination before the jump. All of these are starting values to be replaced by measurement.

### Rendering

- **Groundwork.** *Decided on 2026-12-23.* One pool of geometry with uploads on a background queue; indexed meshes; one instance buffer; culling by frustum and quadtree on the CPU; one descriptor heap for the frame; command lists recorded as jobs.
- **Later, only if measured.** The draw list is shaped so that it can move to `ExecuteIndirect` and a depth-hierarchy occlusion pass without changing its producers.
- **Light.** Four cascades near. Fog gains a height term and ends at 16 km. Site lights carry a holder index and take their color from a table. The sun moves; see *Time of day*.
- **Fairness.** *Decided on 2026-12-23.* No setting changes fog, how far a player is shown, or whether anything with a collider is drawn. Clutter above 0.3 m has a collider or does not exist, which is the plants rule already decided for the landscape.
- **Left out on purpose:** mesh shaders, virtualized geometry and impostors. The style gives them nothing to do. Virtual texturing and DirectStorage are left out as well, since decision 15 chose shared materials.

### Time of day

**The sun moves, and the renderer is designed for it from phase 4.** *Decided on 2026-12-23.* The recommendation had been to keep ADR-047's fixed sun, because it lets far shadows be baked and keeps the sky cheap. What the decision changes:

- **Nothing about the sun is baked.** A face record holds a normal and no sun term, and the shader lights it.
- **Far shadows on the ground come from horizon angles.** Because the terrain is a height grid and the sun travels one arc, the build stores for each sample how high the horizon stands toward the sunrise and the sunset side. A point is lit when the sun is above that angle. Two bytes a sample, no shadow map, any distance. This works only on a height grid. Since ADR-074 that is the grid derived from the facets, so a shadow's edge can be off by what the grid misses of a crease; whether that shows is not known.
- **Far shadows of buildings and the hull** come from one far shadow map over the proxies. The sun moves slowly, so it is redrawn in parts over many frames.
- **Near cascades** are redrawn as now.
- **Sky, fog and the color table follow the sun.** The style guide's table was calculated for a sun at 33 degrees. It becomes a set of tables for a few sun heights, or a rule, and that is art direction to be done with the first moving sun.
- **There is dusk and never dark.** *Decided on 2026-12-23.* The sun runs from dawn to a deep dusk and back, and a player stays readable at every hour. Darkness that hid players would be defeated by a brighter screen, against the fairness rule. How low the light goes is art direction: the darkest hour is the one checked with the soldier at 40 m.
- **Cost.** More GPU time on the floor machine than a baked sun, by an amount nobody has measured. It joins the first measurements of phase 4.

**A day lasts about two hours.** *Decided on 2026-12-23.* A session sees the light change once, and shadows move too slowly to shift under a fight. *Decided on 2026-12-23:* the server sets the time for everyone, or two players see different shadows, and the hub follows the same sun as the rest of the world, so the hub has to look right at dusk too.

### Collision and places

Collision gains boxes at any angle and triangle meshes (*Decided on 2026-12-23*), indexed per cell together with the ground's facets, in one `StaticWorld` that client and server build from the same pack. It is written in-house and covers static queries only: a capsule and a ray against triangles and boxes. Path finding becomes a portal graph over cells with layered grids where floors stack.

*Decided on 2026-12-23:* the capital, the spacecraft and about five named places are built by hand, and interiors exist only in the spacecraft and about six capital buildings. The capital is built from one kit as prefabs on a street plan, about 600 buildings on 0.6 km², with citizens drawn by the client only. Sites stay system-placed in sockets. Interiors are shells that stream, confined to the spacecraft and a few capital buildings.

### Server

*Decided on 2026-12-23:* the server is a program of its own for many players, and a client is sent only the bodies within 300 m. *Decided later on 2026-12-23:* for now the server stays in the client's executable, on a thread of its own and reached over the network as it is today; sessions, the grid, the 300 m rule and the snapshots are built there, and the program of its own waits. One process holds one world: a session per connection, a grid of 32 m cells for bodies, and an interest manager that sends a client the bodies within 300 m, which is 2.5 times the longest reach in the code. *Since 2026-12-23 the sessions ([ADR-055](ADR/ADR-055-a-session-for-each-client.md)), the grid and the 300 m rule ([ADR-061](ADR/ADR-061-a-grid-of-bodies-and-who-is-told.md)) are in the code, and snapshots are deltas of quantized values ([ADR-059](ADR/ADR-059-snapshots-of-what-changed.md)).* Regions with no player near go dormant. A client whose pack hash differs is refused at the welcome. *Since 2026-12-23 a client says the hash of the files its land was read from and is told when the server holds others ([ADR-063](ADR/ADR-063-a-client-says-which-world-it-holds.md)); packs are still to come.* *Proposed*, until the game's design says how orders work for parties: every player has a board, an order and a garrison of their own ([ADR-055](ADR/ADR-055-a-session-for-each-client.md)). From a ridge a player sees the capital and its lights, and not the players in it.

*Decided on 2026-12-23:* when several players share a world, each has their own orders, board, money and garrison, as [ADR-055](ADR/ADR-055-a-session-for-each-client.md) built it. Players meet and can shoot each other; orders are neither shared nor contested.

*Decided on 2026-12-23:* the many-player work is paused. The game has no way for a second player to join, and none is built for now. Measured before the pause, on a cloud machine and with 200 players in one clump: a server step took 27 ms at the median against a target of 20 ms, most of it the search for a way that every player has of their own. The server stays as it is.

## 5. Budgets

Targets, not results. *Estimated,* to be replaced by phase 1's measurements.

*Decided on 2026-12-23:* the machine the targets are set for, and the one everyday measurements are made on, is Stefan's x64 laptop, which is what he mostly plays on. The Snapdragon X stays the lower limit: the game must still run well there, and the low tier below is that limit. The laptop's own figures are open until a flight over the ground in tiles ([ADR-056](ADR/ADR-056-the-ground-in-tiles.md), F7) has been measured on it; nothing below is a guess at them. CI builds neither Release nor ARM64 ([ADR-064](ADR/ADR-064-ci-builds-debug-x64-only-again.md)), so both are built by hand before a measurement.

*Changed on 2026-12-23, later the same day:* Stefan, "Dont worry about the Snapdragon, lets focus on the x64 for now". For now the x64 laptop alone counts: no step waits for a run on the Snapdragon X, and its column below is not a limit anybody checks. This is a pause, not the end of ARM64; the solution still holds that configuration, and the low tier comes back when he says so.

*Decided on 2026-12-23 (19:14Z):* the x64 laptop holds **120 frames a second at 1080p**, which is 8.3 ms a frame, the Medium column below. That figure is what a view may cost in trees, buildings and soldiers. How many of each fit in it is not known: the only measurements are of an empty hub (0.60 ms of GPU time for the picture) and say nothing of a view with many copies in it. Whether the laptop's panel shows 120 was not checked.

| | Low tier (Snapdragon X, 1080p scaled) | Medium | High |
|---|---|---|---|
| Frame | 16.7 ms | 8.3 ms | 6.9 ms |
| Draws in a dense district | 1,500 | — | — |
| Triangles in a dense district | 1.0 million | — | — |
| VRAM in use | 1 GB | 1.5 GB | 2.5 GB |

The server's targets are a step under 20 ms at the 99th percentile with 200 players and 600 awake AI, and under 35 KB/s down per client. The only measured inputs are the x64 laptop run of 2026-12-22 (empty hub, picture 0.70 ms of GPU time at 1080p) and the MVP's server step in [the MVP](03-mvp.md).

## 6. Order of work

Eleven phases, about 100 engineering person-months, with the game playable after each. *Estimated.* Content is not in these figures. The review's 95 months were adjusted for the decisions: keeping the grid took about two months out of phase 3, which the reversal of ADR-074 puts back and are not added to the total here, time of day adds about four to phase 4, and the material palette adds about three to phase 2.

| Phase | What | Needs | Months |
|---|---|---|---|
| 1 | Baseline and instrumentation on the floor machine; Release and ARM64 in CI | — | 1.5 |
| 2 | Renderer groundwork, with the material palette | 1 | 11 |
| 3 | World grid, packs, terrain in tiles, general collision | 2 | 10 |
| 4 | Distance versions, proxies, shadows for a moving sun, sky, far lights | 3 | 14 |
| 5 | Server for many players, interest management | 3 in part; runs beside 2 to 4 | 12 |
| 6 | Residency and detail streaming | 3, 4 | 5 |
| 7 | Authoring at scale | 3 | 14 |
| 8 | Dense city | 4, 6, 7 | 6 |
| 9 | The spacecraft | 4, 6, 7 | 8 |
| 10 | Navigation and AI across the world | 5, 7 | 8 |
| 11 | Optimization and validation | all | 10 |

The renderer comes before the grid because tiles, proxies and streaming all need pooled buffers, instancing and culling. Collision changes together with the grid because both live in `Arena`. The server starts early because it is the longest chain and touches no rendering.

**The team** (*Decided on 2026-12-23* as the planning assumption) is about 12 engineers for 10 to 12 months to the proof below, and 16 to 19 person-years of world content for the whole island. *Estimated, from the proposal and not from production rates.* The content figure does not yet hold the material palette or the color tables for a moving sun.

### What comes next

*Decided on 2026-12-23 (19:14Z),* by Stefan, on two cards:

1. **Many copies of one model, so that the trees stand.** The renderer learns to draw many copies of a model in one draw, and the trees and tufts of grass of `Design/Art/Nature` are placed in the hub. The walked land stays 512 m meanwhile. This is the instancing of phase 2, taken first because it is the smallest step that can be seen and because larger land without it would be bare rock.
2. **Then the walked land grows to a square of 2 km around the hub,** from the lines that are already drawn, with facets of 20 to 44 m between the places where people fight ([ADR-074](ADR/ADR-074-facets-are-the-ground.md)). It sets aside the rule of 2026-12-22 that 2 km come "when the outing is fun"; the card said so. The 2 km hold no new places until sites are put there, and the journey's first leg toward the pass was the choice not taken. *Built on 2026-12-23* ([ADR-082](ADR/ADR-082-the-walked-land-reaches-a-kilometer.md)): the bank that ended the land at 512 m stands at the new edge, and the sea is waded to the ankles and no deeper.
3. **Then the new land is filled.** *Decided on 2026-12-24,* by Stefan, on a map: eight more sites, four misprint nests, and grown trees on the walked hills only. The board offers orders by distance, the shadows of what stands still follow the player, and the light of lamps is kept only where there are lamps ([ADR-092](ADR/ADR-092-sites-nests-and-woods-on-the-wide-land.md)). Nobody has seen it yet.
4. **Islands that only a gate leads to.** *Decided on 2026-12-24,* by Stefan: two of them, each with a task of its own, and the printer's island first. It stands 258 m off the west coast, inside the walked square, and since the sea is waded only to the ankles nobody gets there but through the gate in the hub ([ADR-094](ADR/ADR-094-the-printer-island.md)). He played it that day: "It worked well." The second island, whose gate has to be won back, stands 322 m off the coast further south ([ADR-096](ADR/ADR-096-the-gate-island.md)). Nobody has seen that one yet.

### Asked for, and not yet in a phase

- **Water that moves.** Stefan on 2026-12-23: "a waterfall should be moving. A static waterwall does not look good." The falls first, then the river, then a slow swell on the sea. A fall is slabs that slide down at different speeds and break into shards, never a smooth texture (*Decided on 2026-12-23*). The falls move since 2026-12-23 ([ADR-084](ADR/ADR-084-the-water-of-the-falls-moves.md)): the game makes their water from the pack. Stefan found that look "not good at all" on 2026-12-28, so since that day they are sheets of shards that speed up as they fall, with thin mist at the foot ([ADR-100](ADR/ADR-100-the-falls-are-sheets-of-shards.md)). That was "better, but not breath taking" (Stefan, the same day), so the near fall got a taller, dark cliff with eight falls, and all falling water is triangles that fall ([ADR-105](ADR/ADR-105-the-falls-are-triangles-that-fall.md)), and the river has a flow that parts around its rocks ([ADR-106](ADR/ADR-106-the-river-runs-through-its-facets.md)), and the sea has waves with foam and reflections ([ADR-107](ADR/ADR-107-the-sea-has-waves.md)). Since 2026-12-29 the rock and the bed show through all of it ([ADR-110](ADR/ADR-110-water-lets-the-rock-through.md)). Before that the river flowed since the same day ([ADR-086](ADR/ADR-086-the-river-flows.md)): streaks drift down the still water of `River.cmo` ([ADR-053](ADR/ADR-053-the-river.md)), and nobody has judged that look either. The sea swelled since then too ([ADR-090](ADR/ADR-090-the-sea-swells.md)). The far fall is part of the far land, which is due to be replaced by generated geometry (decision 6), so what replaces it has to move too. It belongs with phase 4, which already holds what the sky and the light do over time; no estimate has been made, and the months above do not hold it.

## 7. Proof

### First experiment

**Do distance versions of flat-shaded ground switch without being seen, on the floor machine, and what does the grid cost there?** Take the landscape build's grid, extend it to 2 × 2 km, emit 64 tiles with four versions each, and draw them through one added path: indexed tiles with a record per face, the version chosen at one pixel of error. Record a walk and a sprint toward a ridge on the Snapdragon X. It measures the frame time of 2 m terrain at this size on the machine that sets the floor, and whether `SV_PrimitiveID` is usable on that driver. About two engineer-weeks, no gameplay code. *Estimated.* If the switches show, the answers are a dithered fade between versions, or longer distances at more triangles.

*Run on 2026-12-23* on the Snapdragon X (Release, Adreno X1-85, 2880 × 1920), *measured:* the tiles draw correctly, so a record per face read by `SV_PrimitiveID` is usable on that driver. The picture took 7.1 ms of GPU time with the 512 m ground as one mesh and the far land, and 9.0 to 9.8 ms with the 2 km ground in tiles, which drew 370,000 to 513,000 triangles of ground in about 21 of 64 tiles. The three settings were measured on different views and are not to be compared with one another. Whether the switches show is **not answered**: the player cannot leave the 512 m that are walked on, where nearly every tile is drawn whole. The flight of ADR-056 (F7) is what answers it, and is run on the x64 laptop first.

*Run on 2026-12-23* on the x64 laptop (Release, RTX 3070 Ti Laptop, 1920 × 1080), on the flight, *measured:* the picture took 0.60 to 0.62 ms of GPU time as one mesh with the far land and 0.50 to 0.54 ms in tiles within one pixel, which drew 308,000 to 338,000 triangles of ground in 19 of 64 tiles. Two pixels have 711 frames of one run and four pixels none. Whether the switches show was **not judged**: what was seen first was that the grid does not look like the game, and the terrain was decided anew (section 4, ADR-074). The experiment ends there. Its tiles, its flight and `WideGround.ground` go when the facets are drawn.

### Vertical slice

A strip of the real map 1.5 km wide and 5 km long, from the plaza to the hull, inside the full frame: one city district at shipping density, the pass, and 600 m of hull with two decks. It passes when, on the low and medium tiers:

- a scripted sprint along the route keeps the 99th percentile frame under 16.7 ms with no missing ground or building;
- reviewers cannot point to the switches in a recording, in a blind test;
- from the pass, the capital and the hull are identifiable and site lights show their holder's color;
- 30 against 30 with 60 AI keeps the server step under 20 ms and the client's traffic under 35 KB/s;
- 50 gate jumps each arrive within 2 s into complete detail;
- a throttled disk and a VRAM budget forced to 60% change detail and never frame time;
- four hours of bots leave memory flat;
- a client with a changed pack is refused;
- the lowest and highest settings show the same bodies and the same cover.

The full list of fourteen tests with their fail conditions is in section 18 of the review.

## 8. Risks

1. **Content outruns the team and the island ships thin.** Open territories in stages, and measure hours per finished cell on the slice before committing to the rest.
2. **The many-player server takes longer than planned.** Start it beside phase 2, with bot clients and real links from the first week.
3. **Mesh colliders on bridges and decks change how movement feels there.** The ground itself keeps today's collision; replay recorded input before and after for the rest.
4. **Distance versions pop on flat facets.** The first experiment.
5. **The floor GPU's driver handles a needed feature badly.** Phase 1 and the experiment run on that machine, and each feature has a fallback.
6. **Time of day costs more on the floor machine than its budget allows.** Measure horizon-angle shadows and the far shadow map there before the art depends on them.
7. **Twenty square kilometers is empty at 50 players.** World size is content and not code, so part of it can stay closed.

The review's section 19 lists fifteen.

## 9. Where documents and code differed

Found during the review. The first is corrected with this document; the others are recorded and left, because an ADR is a record of its day and is changed only by a later ADR.

- The [style guide](Art/Style/README.md) gave the bolt 120 m/s. The game has used 240 m/s since play showed 120 too slow (`GameCommon/Weapon.h`). *Corrected.*
- ADR-040 gives the fog a density of 0.0005; the game uses 0.0003 (`VectorDawn/WinMain.cpp`).
- There is no ADR-013, and two files carry the number ADR-042.
- CI built Debug for x64 only, while `AGENTS.md` names Release and ARM64 as platforms that must build. [ADR-054](ADR/ADR-054-ci-builds-release-and-arm64.md) built Release for both and was withdrawn the same day by [ADR-064](ADR/ADR-064-ci-builds-debug-x64-only-again.md), at Stefan's word: CI builds Debug for x64 only, and Release and ARM64 are built by whoever needs them.
