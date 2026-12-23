# ADR-072 — The world pack

Accepted on 2026-12-23, with the code that implements it. It is the first part of the packs of [the open world](../06-open-world.md), phase 3. Nothing in the game reads a pack yet.

## Context

The game reads its world from loose files: one `.ground` ([ADR-033](ADR-033-sculpted-ground.md)), one `.places`, and boxes that the code makes from the sites. The open world is to be read by squares, and section 4 has client and server build one `StaticWorld` from the same pack. Since [ADR-058](ADR-058-solids-by-where-they-stand.md) and [ADR-062](ADR-062-standing-on-decks-and-against-turned-walls.md) an arena can hold turned boxes and triangles, and no file can carry them.

## Decision

- **One file for one square: `Game::WorldPack`** (GameCommon), read by `ParsePack` and `LoadPack` and written by `WritePack`. It holds where the square lies, counted in squares from the world's origin, and up to four parts: the ground, boxes, turned boxes and triangles.
- **The file is a list of parts.** The letters VDPK, the version, the square's X and Z, the number of parts, then for each part its kind, where it starts and how long it is, then the parts one after another. Little-endian, as the ground file.
- **The ground in a pack is the bytes of a `.ground` file**, read by the reader that is there. What Blender exports today goes into a pack unchanged, and the ground has one format and one reader.
- **The ground's facets are a part of their own**, kind 6 (added on 2026-12-23 with [ADR-074](ADR-074-facets-are-the-ground.md)): nine floats a triangle, as the triangles of solids, and kept apart from them because the ground is drawn and colored as ground. The ground part beside it is then the grid of heights made from the facets. A reader from before this passes the part over.
- **Solids are floats as the game holds them**: six for a box, seven for a turned box, nine for a triangle. No packing: the 138 boxes of today's landscape are 3.3 KB.
- **A reader passes over a kind of part it does not know.** That is the room section 3 asks the pack to leave: kind 5 is kept for textures and nothing reads it. A later writer can add a part without old readers refusing the file. What changes the meaning of a known part needs a new version, and a version this reader does not know is refused.
- **Everything else is refused whole**, as with the ground file: parts that do not lie one after another from the end of the list to the end of the file, a kind twice, an empty part, more than 64 parts, a ground the ground reader refuses, solids that are not a whole number of them, a number that is none, a box whose least corner is past its greatest, a half size below zero.
- **How large a square is, is not in the file.** The ground part says where its samples lie. That a square is 256 m is the tiles' rule ([ADR-056](ADR-056-the-ground-in-tiles.md)) and can change without a new pack format.

## What is not done

- **Nothing writes packs for the game and nothing in the game reads one.** The build that makes them from Blender's export, and `Arena` or its successor made from packs, are the next steps.
- **The one hash over all packs.** `HashFile` ([ADR-063](ADR-063-a-client-says-which-world-it-holds.md)) takes any bytes, so it will take these; which packs are hashed and in what order is decided when the game reads them.
- **Places, meshes to draw, distance versions.** They get parts of their own when their formats are settled.
- **Offsets are 32 bits**, so a pack is under 4 GB. A square of ground at 2 m is 33 KB.

## Checked

Eight tests in `WorldPackTests.cpp`, run here with g++ 13: what is written is read back to the bit; a pack of solids only and an empty pack are read; and the refusals above, each by changing one thing in a good pack. No time was measured.
