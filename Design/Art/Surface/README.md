# Tiling surfaces (.dds)

What printing leaves on paving, plate and rock, seen from close by. The game reads the files in `VectorDawn/Assets/Surfaces` at start ([ADR-104](../../ADR/ADR-104-what-printing-leaves-on-a-surface.md)). If one is missing, or they stop being one size and format, surfaces are drawn plain.

| Surface | A tile covers | What it shows |
|---|---|---|
| `paving` | 4 m | Slabs of 1 and 2 m with clean cuts between them, each printed in its own direction with a line every 5 cm |
| `plate` | 4 m | Panels, laid down in level layers of 6 cm. A few layers show |
| `rock` | 8 m | Flat chips, each leaning its own way: facets again, too small to be a model's |

## Format

- Two files a surface, 1024 by 1024, **BC5_UNORM** (`DXGI_FORMAT` 83), two channels, all eleven mips. 1.4 MB a file and 8.4 MB for all.
- `<name>_tone.dds`: first how light the surface is against the color of its face, from half to one and a half times, and then how rough it is, from half to twice.
- `<name>_relief.dds`: which way the surface leans, along the tile and up it, as the sideways part of a normal of length one, to a half each way.
- **A byte of 128 is the middle, and changes nothing.** A tile's mean is the middle, so a face far away has the color that its model gives it.
- **There is no color in a tile.** The face has it, and one rock serves the hub and the snow.
- The lean that a smaller mip averages away is added to that mip's roughness, so that a highlight does not tighten with distance.

## How they were made

In code, from a fixed seed, by `tools/build.py`: no photograph, no painted source and nothing under a license. It needs numpy, and Pillow for `--preview`, which writes `preview.png`. Neither is part of the game (AGENTS.md R14). It decodes its own output, and the worst texel is 13 of 255 from what was meant, at the edges of the cuts.

To add a surface: a function in `tools/build.py`, its two files in `Game::LoadSurfaceTiles`, a row in the table `TILE` of `FacePS.hlsl`, and the material's name in `SiteMesh.cpp`. Relief stays gentle (style guide, section 6).
