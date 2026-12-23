# ADR-033 — The ground is read from a file, and its markers say what stands on it

Accepted on 2026-12-22, with the code that implements it. Stefan decided that the land is sculpted in Blender ([Design/04-first-outing.md](../04-first-outing.md), section 5) and said yes the same day to the game loading it from `VectorDawn/Assets/Landscape`.

This replaces [ADR-008](ADR-008-computed-terrain.md) wherever the two files are deployed. ADR-008 foresaw it: "a chunk that is authored, not computed, needs a file format and a baker, and this ADR is replaced". The baker is the export of [`Design/Art/Blender/vectordawn.py`](../Art/Blender/README.md). The computed arena stays as what the game falls back to.

## Context

The MVP's ground was computed so that the server and the client could not hold different ground. A landscape that someone sculpts cannot be computed. The export writes two files: `Landscape.ground`, a grid of heights, and `Landscape.places`, a table of the markers in the scene: the hub, eight pads and three fabricators.

Buildings are placed as [ADR-030](ADR-030-buildings.md) has them.

## Decision

- **`Landscape.ground` is the grid of `Game::Heightfield`, nothing more.** Little-endian: the letters `VDGR`, the version (1), the samples along X and along Z as 32-bit integers, then five floats: the spacing, the first X, the first Z, the height of step 0 and the height of one step. A 16-bit step for every sample follows, row by row along +X, rows from south to north. The file is already in the world's axes. Heights between samples follow the split of ADR-008, so the surface drawn, walked on and shot at is still one surface.
- **`Game::ParseGround` trusts nothing in it**, as the model and texture readers trust nothing: the header is held against the bytes that follow, a size is refused outside 2 to 4,097 samples a side, and a number that is not a number is refused. A refused file gives no ground at all.
- **`Landscape.places` is text**: a line is a name, X, Z and the quarter turns of the front, and the kind of a marker is its name up to the first dot. A line that is not that is skipped.
- **`Game::MakeLandscapeArena` stands things on the markers.** `Hub` gets the hub of `pieces.py` (paving, print hall, workshop, two pylons, the terminal). Each `Pad` gets a kit, turned as the marker is: relay, depot and outpost take turns in the order of the file, which is what the export shows in Blender as "Mixed". Each `Fabricator` gets a fabricator. A piece stands at the height the ground has at its marker; the export has checked that the ground is level there.
- **The player starts in the middle of the hub.** `Game::Arena::Start` says where, and the server spawns the player there. An arena that says nothing starts in the middle of its field, as before.
- **The executable looks for `Assets/Landscape` beside itself** and loads it when the ground is there, and makes the MVP's arena when it is not or is refused. The server and the client are each handed a copy of the one arena that was loaded.
- **F9 reads the ground again and starts the session over**, for sculpting: export from Blender, press, walk. F8 did the same onto the MVP's computed arena until the owner no longer needed it; no key leads there now, and it is what the game falls back to. A session is everything from the window to the run report, so the key ends one and begins the next: the window closes and opens, the server starts anew, and the report of the session that ended is written first.
- **The fog is thinner on the sculpted land**: about 45% at 500 meters, where the MVP's setting gives 71%, so that the towers show from the hub as the outing asks. It is thinner again, and closes at the end of sight, since [ADR-040](ADR-040-the-far-land.md).
- **The hub's pieces join `Game::SitePieceKind`**, with the blocks of `pieces.py`, and their models are deployed in `Assets/Sites`.

## What it forecloses

- Overhangs, caves and bridges. The file is one height for each place.
- A world of more than one file. There is one piece of land and no streaming.

## What it leaves open

- **The checksum on joining.** The outing's design has the server send the ground's checksum and refuse a client with other ground. While both are in one process and are handed the same arena, they cannot differ. It comes with the first server that is its own executable, and the protocol is not changed for it now.
- **Ways between sites.** Slopes stop people and soldiers find a way to the player since [ADR-034](ADR-034-steep-ground-and-ways.md). The way between two sites is still unknown to them.
- **Which sites stand.** The design picks five of the eight pads from a seed. Every pad has a site here, and nothing guards any of them: the fight is still the MVP's waves, arriving around the player wherever that is.
- **Lamps and the backdrop.** `pieces.py` has no places for lamps. `FarLand.cmo`, which took the place of `Backdrop.cmo` on the same day, is drawn since [ADR-040](ADR-040-the-far-land.md).
- **Level of detail.** The ground is 131,072 triangles in one draw and the sites and the hub about 35,000 more. The design expects that to be drawable whole, and it has not been timed.

## What was and was not checked

Checked without a GPU, under g++ 13 with the address and undefined-behavior sanitizers: the reader against a file built in the test and against every way of spoiling it; the places reader against both kinds of line end and against lines that are not places; and the deployed landscape, which loads as 512 meters square and has level ground, to within the half meter a piece reaches into it, under every corner of every building. A picture from the hub was drawn by a throwaway rasterizer from the game's own triangles.

Not checked: anything on a GPU, and how long a frame of this land takes.
