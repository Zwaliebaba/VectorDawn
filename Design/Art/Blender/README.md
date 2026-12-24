# Blender add-on

[vectordawn.py](vectordawn.py) sets up, checks and exports the pieces of the [art brief](../ArtBrief.md) and the landscape. It needs Blender 4.1 or newer and was tested with 5.3.1, without a window.

## Install

In Blender, choose Edit > Preferences > Add-ons, open the menu at the top right, choose Install from Disk and pick `vectordawn.py`. The panel is in the 3D view: press N and choose the tab Vector:Dawn. After an update of the file, install it again. The sizes are read from the repository each time and need no reinstall.

## A piece

1. Save a new file in its folder, such as `Design/Art/Site/LowWall.blend`. The add-on finds the repository from there.
2. Choose the piece and press **Set up piece**. You get the materials, a wire block for the solid size, an arrow that shows the front, and a soldier for scale. These sit in the collection `Guide`, which is never exported. Pressing it again renews the guides and leaves your model alone.
3. Model inside the wire. Use as many objects and modifiers as you like. Hide an object to leave it out.
4. Press **Check and export piece**. It writes `LowWall.cmo` beside the file, puts the same file in the game's `VectorDawn/Assets/Sites`, or `Assets/Models` for a weapon, and lists in the panel what differs from the brief. The list does not stop the export, so a rough shape can be tried early. A piece the game did not have before also has to be added to `VectorDawn.vcxproj`, and the list says so.

The checks are the solid size, the height, the half meter below ground, the number of triangles, triangles that face inward, and the names of the materials. The export stops for a face without a material, or more than 65,535 vertices.

**To change a size,** edit it in [pieces.py](../Landscape/tools/pieces.py) and press Set up piece again. The site plans and the size sheet use the same numbers: run `kits.py` in that folder to draw them again, which also checks that a site still fits its pad.

## The pieces made in code

[make_pieces.py](make_pieces.py) models every static piece of the brief and exports it through the add-on. It leaves alone a piece that already has a `.blend`, so work done by hand is safe. `--replace` makes it again from the code and **loses what was done by hand** in that file.

```
blender -b --factory-startup --python make_pieces.py -- LowWall
blender -b --factory-startup --python make_pieces.py -- --replace GuardHut LightTower
```

So choose for each piece: change the code, or open the `.blend` and never use `--replace` on it. It was run with the `bpy` package 5.3.1 and not in Blender's own window.

## The trees

[make_trees.py](make_trees.py) models the trees and the grass of the brief, section 9, in the same way and with the same `--replace`. It also checks that nothing but the trunk stands lower than 3 m. The models go to `Design/Art/Nature` and, like every piece the game loads, to its `Assets/Sites`: the game draws each in as many copies as the landscape build placed ([ADR-080](../../ADR/ADR-080-what-grows-is-placed-by-the-build.md)). The two far trees are deployed too, since the game draws the far woods ([ADR-088](../../ADR/ADR-088-woods-on-the-far-hills.md)).

```
blender -b --factory-startup --python make_trees.py -- --replace TreeWideB
```

## The landscape

[Layout.blend](../Landscape/Layout.blend) holds the land as lines, and [build_landscape.py](build_landscape.py) builds it:

```
blender -b --factory-startup --python build_landscape.py
```

1. Open Layout.blend. The collection `Built` shows the land as it was built last, and cannot be selected.
2. Move, add or delete lines. [The art brief](../ArtBrief.md), section 4, says what each kind means. A new line has to be a poly curve in the right collection.
3. Save, and run the script. It takes a few seconds, writes the ground and the far land for the game and the water beside the far land in `Design/Art/Site`, and says what differs from the brief. Open Layout.blend again to see the result.

The width of the river is the radius of its points: select one in Edit Mode and press Alt+S.

Moving a line changes the land near it and leaves the rest as it was.

The land is walked on out to a kilometer from the middle (`WALKED` in the script, [ADR-082](../../ADR/ADR-082-the-walked-land-reaches-a-kilometer.md)). The heights that can be sculpted are the 512 m around the hub; beyond them the land is made from the lines alone, and what lies past the kilometer is only looked at. The land ends in a bank 12 m before that edge, and in the sea without one. A `Pad` or `Nest` marker beyond the heights gets level ground from the script; how level and how wide is in the numbers at the top (`FOUGHT_ON`, `SLOPE_OF_PAD`). Such ground cannot be sculpted. The number after the dot is the number of the site in the game, so no two may share one. A `Printer` marker in the sea raises an island around it (`ISLAND_RADIUS` and the numbers beside it), with level ground at the printer, at its `Gate` and at each `Feed`. A `Station` does the same with its `Gate` and each `Generator`. Both count as sites as well ([ADR-094](../../ADR/ADR-094-the-printer-island.md), [ADR-096](../../ADR/ADR-096-the-gate-island.md)).

**To correct by hand,** sculpt in [Landscape.blend](../Landscape/Landscape.blend). It holds the built ground, the markers, rings for the flat areas, and the buildings. Sculpting is locked to up and down. The script remembers the heights it made, so your corrections stay when the land is built again. A correction stays where it is, also when the ridge under it was moved away. Move markers in Layout.blend, because the script puts them back.

After sculpting, run the script, or use the buttons:

- **Check and export ground** writes `Landscape.ground` and `Landscape.places` into the game's `VectorDawn/Assets/Landscape`. It says which pad is not flat, cannot be reached on foot, or stands too close to another. It takes about a second.
- **Straighten ground** puts vertices that moved sideways back. The export refuses a ground that needs it.
- **Show buildings** stands the hub, a site on every pad and the fabricators on the ground, as the game has them, from the `.cmo` files. Choose one kind of site, or Mixed. They follow a marker that you move. After sculpting under one, or after exporting a changed piece, press it again. They cannot be selected and are never exported, and **Hide buildings** takes them away. The game chooses the sites itself, so any pad has to suit any of them.
- After sculpting at the edge of the ground, run the script and not only the export. The far land touches the ground there and has to follow it.
- To drop every correction, delete Landscape.blend and run the script.

`Landscape.ground` is little-endian: the letters `VDGR`, the version (1), the number of samples along X and Z as 32-bit integers, then as floats the spacing, the first X, the first Z, the height of step 0 and the height of one step, all in meters. The heights follow as 16-bit steps, in rows along X from south to north. A line of `Landscape.places` is a name, X, Z, and the quarter turns of its front: 0 looks north and 1 east. The game reads both ([ADR-033](../../ADR/ADR-033-sculpted-ground.md)).

`Landscape.pack` is the same ground as the facets the game is to draw and stand on ([ADR-074](../../ADR/ADR-074-facets-are-the-ground.md)): a pack of [ADR-072](../../ADR/ADR-072-the-world-pack.md) with one part, the facets, each three corners of x, y and z as floats, clockwise seen from above. `build_landscape.py` writes it from the heights as they are after corrections by hand, so sculpting still works as before. The game does not read it yet.

The pack also holds what grows ([ADR-080](../../ADR/ADR-080-what-grows-is-placed-by-the-build.md)): the build places grown trees at the river, misprinted ones around the abandoned fabricators and tufts of grass around both, and the Canon's orchard as a part of its own. The numbers at the top of that part of the script say how thick a wood is and what it keeps clear of; `ORCHARD = None` takes the orchard out. On the hills around the heights it places grown trees, and misprinted ones around the nests ([ADR-092](../../ADR/ADR-092-sites-nests-and-woods-on-the-wide-land.md)).

## Without a window

```
blender -b LowWall.blend --python vectordawn.py -- export
blender -b Landscape.blend --python vectordawn.py -- ground
```
