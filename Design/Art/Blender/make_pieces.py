"""Models the pieces of the art brief in code: a .blend and a .cmo for each, checked by the exporter.

    blender -b --factory-startup --python make_pieces.py -- [--replace] [piece ...]

Without names it makes every piece that has no .blend yet. A file that is there is only made again with --replace, because
someone may have worked on it by hand. The sizes that matter come from pieces.py; what is written here is the look.
It also runs without Blender's own program, in a Python that has the bpy package.

Lengths are meters in Blender's axes: +Z is up and the front looks along -Y.
"""

import functools
import importlib.util
import math
import random
import re
import sys
from pathlib import Path

import bpy
from mathutils import Matrix, Vector

ART = Path(__file__).resolve().parent.parent
CHAMFER = 0.08
RECESS = 0.3
LINE = 0.1  # how high a line of Glow is
LOZENGE = (2, 2, 4, 4, 8, 8, 6, 6, 4, 2, 2)  # the emblem's rows from the top, in squares
BROKEN = ("..XX....", "..XX....", ".XXXX...", ".XXX..X.", "XXX..XXX", "XX..XXXX", "...XXXXX", "..XXXX..", "...XXX..", "....XX..", "....XX..")
# What a terminal is for, in squares of 8 cm: a list, a pair of scales, and a print head halfway along a layer.
SIGNS = {
    "SignOrders": ("XX.XXXXXX", ".........", "XX.XXXXXX", ".........", "XX.XXXXXX"),
    "SignMarket": ("....X....", ".XXXXXXX.", ".X..X..X.", "XXX.X.XXX", "....X....", "..XXXXX.."),
    "SignWorks": ("..XXXXX..", "...XXX...", "....X....", ".........", ".XXXX....", ".XXXXXXX."),
}
FRONT, RIGHT, BACK, LEFT = range(4)

FOLDERS = {name: "Hub" for name in ("PrintHall", "Workshop", "Pylon", "Terminal", "Plaza", "Lamp", "JumpGate", "JumpField", "Generator", "GeneratorCore",
                                "SignOrders", "SignMarket", "SignWorks")}
FOLDERS["MarksmanRifle"] = "Model"


def load(path):
    spec = importlib.util.spec_from_file_location(path.stem, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


addon = load(ART / "Blender" / "vectordawn.py")


# ---- shapes


def make(name, corners, faces, materials):
    """An object in the piece's collection. Each face names its material."""
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(corners, [], faces)
    used = list(dict.fromkeys(materials))
    for material in used:
        mesh.materials.append(bpy.data.materials[material])
    for face, material in zip(mesh.polygons, materials):
        face.material_index = used.index(material)
    thing = bpy.data.objects.new(name, mesh)
    bpy.data.collections[bpy.context.scene["vectordawn_piece"]].objects.link(thing)
    return thing


def loft(name, rings, bands, top="Slab", edge="SlabLight", chamfer=CHAMFER):
    """A closed solid of upright rings, each a rectangle with cut corners: half width, half depth, height, middle X, middle Y.

    A band is the material between two rings, or a pair of it and the material of its cut corners.
    """
    corners, faces, materials = [], [], []
    for half_x, half_y, z, *middle in rings:
        x, y = middle or (0.0, 0.0)
        c = min(chamfer, half_x * 0.5, half_y * 0.5)
        corners += [(x + a, y + b, z) for a, b in (
            (half_x, c - half_y), (half_x, half_y - c), (half_x - c, half_y), (c - half_x, half_y),
            (-half_x, half_y - c), (-half_x, c - half_y), (c - half_x, -half_y), (half_x - c, -half_y))]
    for level, band in enumerate(bands):
        side, corner = band if isinstance(band, tuple) else (band, edge)
        for n in range(8):
            a, b = level * 8 + n, level * 8 + (n + 1) % 8
            faces.append((a, b, b + 8, a + 8))
            materials.append(corner if n % 2 else side)
    last = len(corners) - 8
    faces += [tuple(range(last, last + 8)), tuple(range(7, -1, -1))]
    materials += [top, bands[0] if isinstance(bands[0], str) else bands[0][0]]
    return make(name, corners, faces, materials)


def capped(half_x, half_y, z, *middle, chamfer=CHAMFER):
    """The last two rings of a solid whose top edge is cut."""
    return [(half_x, half_y, z - chamfer, *middle), (half_x - chamfer, half_y - chamfer, z, *middle)]


def prism(name, outline, low, high, place=Matrix(), side="Slab", front="Slab", back="Slab", sides=None):
    """An outline, counter-clockwise, drawn out along its own Z from low to high."""
    count = len(outline)
    corners = [place @ Vector((u, v, w)) for w in (low, high) for u, v in outline]
    faces = [(n, (n + 1) % count, (n + 1) % count + count, n + count) for n in range(count)]
    faces += [tuple(range(count, count * 2)), tuple(range(count - 1, -1, -1))]
    return make(name, corners, faces, [*(sides or [side] * count), front, back])


def tube(name, start, end, radius, material, end_radius=None, sides=8, caps=None):
    """A prism of a few sides from one point to another."""
    start, end = Vector(start), Vector(end)
    turn = (end - start).to_track_quat("Z", "Y").to_matrix()
    corners = []
    for middle, size in ((start, radius), (end, radius if end_radius is None else end_radius)):
        corners += [middle + turn @ Vector((math.cos(a) * size, math.sin(a) * size, 0))
                    for a in ((n + 0.5) * math.tau / sides for n in range(sides))]
    faces = [(n, (n + 1) % sides, (n + 1) % sides + sides, n + sides) for n in range(sides)]
    faces += [tuple(range(sides, sides * 2)), tuple(range(sides - 1, -1, -1))]
    return make(name, corners, faces, [material] * sides + [caps or material] * 2)


def box(name, low, high, material, chamfer=0.0):
    x, y = (low[0] + high[0]) / 2, (low[1] + high[1]) / 2
    half_x, half_y = (high[0] - low[0]) / 2, (high[1] - low[1]) / 2
    if chamfer:
        return loft(name, [(half_x, half_y, low[2], x, y), *capped(half_x, half_y, high[2], x, y, chamfer=chamfer)],
                    [material, material], material, material, chamfer)
    return prism(name, rect(-half_x, half_x, -half_y, half_y), low[2], high[2], Matrix.Translation((x, y, 0)), material, material, material)


def rect(left, right, low, high):
    return [(left, low), (right, low), (right, high), (left, high)]


def lozenge(square, low=0.0):
    """The outline of the stepped emblem, standing on a height."""
    right = []
    for row, width in enumerate(reversed(LOZENGE)):
        for z in (row, row + 1):
            right.append((width * square / 2, low + z * square))
    points = right + [(-x, z) for x, z in reversed(right)]
    return [p for n, p in enumerate(points) if not (p[0] == points[n - 1][0] == points[(n + 1) % len(points)][0])]


# ---- cutting


def wall(side, half, height=0.0, lean=0.0, across=0.0):
    """The plane of a wall: X to the right as seen from outside, Y up along the wall, Z out of it."""
    up = Vector((0, lean, 1)).normalized()
    out = Vector((1, 0, 0)).cross(up)
    plane = Matrix(((1, up.x, out.x, across), (0, up.y, out.y, -half), (0, up.z, out.z, height), (0, 0, 0, 1)))
    return Matrix.Rotation(side * math.pi / 2, 4, "Z") @ plane


def cut(thing, place, outline, depth, back="SlabDeep", side="SlabDeep", flare=0.0, out=0.4):
    """Take an outline out of a solid. The bottom of the hole gets one material and its sides another."""
    middle = [sum(p[axis] for p in outline) / len(outline) for axis in (0, 1)]
    count, corners = len(outline), []
    for w in (-depth, out):
        grow = flare * (w + depth)
        corners += [place @ Vector((u + math.copysign(grow, u - middle[0]), v + math.copysign(grow, v - middle[1]), w)) for u, v in outline]
    faces = [(n, (n + 1) % count, (n + 1) % count + count, n + count) for n in range(count)]
    faces += [tuple(range(count, count * 2)), tuple(range(count - 1, -1, -1))]
    subtract(thing, make("Cutter", corners, faces, [side] * count + [side, back]))


def subtract(thing, cutter):
    modifier = thing.modifiers.new("Cut", "BOOLEAN")
    modifier.operation, modifier.solver, modifier.object = "DIFFERENCE", "EXACT", cutter
    modifier.material_mode = "TRANSFER"
    bpy.context.view_layer.update()
    old, new = thing.data, bpy.data.meshes.new_from_object(thing.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    thing.modifiers.clear()
    thing.data = new
    bpy.data.meshes.remove(old)
    spent = cutter.data
    bpy.data.objects.remove(cutter)
    bpy.data.meshes.remove(spent)


def line(thing, place, left, right, height, thick=LINE, depth=RECESS):
    """A strip of Glow at the bottom of a splayed groove, so that it is also seen from below and from the side."""
    cut(thing, place, rect(left, right, height - thick / 2, height + thick / 2), depth, "Glow", flare=0.5)


def panes(thing, place, middle, low, count, size=0.6, gap=0.12, depth=RECESS, high=None, light="Lamp"):
    """A band of equal panes in one frame, amber unless told otherwise."""
    high = high or size
    width = count * size + (count - 1) * gap
    cut(thing, place, rect(middle - width / 2 - gap, middle + width / 2 + gap, low - gap, low + high + gap), depth - 0.06)
    for n in range(count):
        left = middle - width / 2 + n * (size + gap)
        cut(thing, place, rect(left, left + size, low, low + high), depth, light)


def door(thing, side, half, middle, width, height):
    """A frame down to below the ground, with a closed leaf in it and amber behind its panes."""
    place = wall(side, half)
    cut(thing, place, rect(middle - width / 2 - 0.2, middle + width / 2 + 0.2, -0.7, height), RECESS - 0.08)
    cut(thing, place, rect(middle - width / 2, middle + width / 2, -0.7, height - 0.2), RECESS - 0.03)
    lit(thing, place, middle - width / 2 + 0.12, middle + width / 2 - 0.12, 1.0, height - 0.32, 2, RECESS)


def lit(thing, place, left, right, low, high, columns, depth, bar=0.12):
    """An amber field with upright bars in it, because one bare rectangle of light has no scale."""
    width = (right - left - bar * (columns - 1)) / columns
    for n in range(columns):
        start = left + n * (width + bar)
        cut(thing, place, rect(start, start + width, low, high), depth, "Lamp")


def joints(thing, place, places, low, high, wide=0.1, depth=0.08):
    """Upright grooves between large slabs."""
    for x in places:
        cut(thing, place, rect(x - wide / 2, x + wide / 2, low, high), depth)


def vents(thing, place, middle, low, width, count, depth=0.18):
    """A shallow panel with level slots."""
    high = low + count * 0.24 + 0.1
    cut(thing, place, rect(middle - width / 2, middle + width / 2, low, high), depth - 0.1, "Slab")
    for n in range(count):
        z = low + 0.1 + n * 0.24
        cut(thing, place, rect(middle - width / 2 + 0.12, middle + width / 2 - 0.12, z, z + 0.12), depth)


def open_below(height):
    """Leave out the faces that look down into the ground."""
    for thing in addon.model_objects():
        mesh = thing.data
        gone = {f.index for f in mesh.polygons if f.normal.z < -0.99 and f.center.z < height + 0.01}
        if gone:
            kept = [f for f in mesh.polygons if f.index not in gone]
            corners = [tuple(v.co) for v in mesh.vertices]
            names = [mesh.materials[f.material_index].name for f in kept]
            name, faces = thing.name, [tuple(f.vertices) for f in kept]
            bpy.data.objects.remove(thing)
            make(name, corners, faces, names)


# ---- the sites


def low_wall():
    body = loft("Wall", [(3, 0.6, -0.5), (3, 0.6, 1.02), *capped(3, 0.6, 1.2)], ["Slab", "SlabLight", "SlabLight"], "SlabLight")
    for side in (FRONT, BACK):
        place = wall(side, 0.6)
        joints(body, place, (-1.025, 1.025), -0.7, 1.02, 0.15, 0.15)
        for x in (-2.02, 0.0, 2.02):
            cut(body, place, rect(x - 0.6, x + 0.6, 0.3, 0.72), 0.06, "Slab", "Slab")


def high_block():
    body = loft("Block", [(2, 2, -0.5), (2, 2, 2.25), *capped(2, 2, 2.6)], ["Slab", "SlabLight", "SlabLight"], "SlabLight")
    for side in range(4):
        place = wall(side, 2)
        cut(body, place, rect(-1.3, 1.3, 0.55, 1.85), 0.15)
        for x in (-0.8, 0.0, 0.8):
            cut(body, place, rect(x - 0.28, x + 0.28, 0.75, 1.65), 0.22)


def building(name, half_x, half_y, top_x, top_y, height, roof="SlabLight"):
    """A dark upright plinth of 2.5 m with a leaning body on it. Also gives how far a wall leans in for each meter up."""
    lean = (half_x - top_x) / (height - 2.5)
    rings = [(half_x, half_y, -0.5), (half_x, half_y, 2.5), *capped(top_x, top_y, height)]
    return loft(name, rings, ["SlabDeep", "Slab", "SlabLight"], roof), lean


def heavy_edge(half_x, half_y, low, high, side=FRONT, thick=0.12):
    """One heavy edge along the top of a leaning wall, standing out over it, with a line of light in it if it has a thickness."""
    along = Matrix.Rotation(side * math.pi / 2, 4, "Z") @ Matrix(((0, 0, 1, 0), (1, 0, 0, 0), (0, 1, 0, 0), (0, 0, 0, 1)))
    front = -half_y - 0.03
    edge = prism("Edge", [(front + 0.75, low), (front + 0.75, high), (front + 0.3, high), (front, high - 0.32), (front, low)], -half_x, half_x,
                 along, sides=["Slab", "SlabLight", "SlabLight", "Slab", "SlabDeep"])
    if thick:
        line(edge, wall(side, half_y + 0.03), 0.2 - half_x, half_x - 0.2, low + (high - 0.32 - low) / 2, thick, 0.2)


def guard_hut():
    body, lean = building("Hut", 3, 2, 2.7, 1.7, 4.0)
    door(body, FRONT, 2, 0, 1.8, 3.4)
    heavy_edge(2.78, 2, 3.42, 3.96)
    heavy_edge(2.78, 2, 3.42, 3.96, BACK)
    panes(body, wall(FRONT, 2), 1.95, 1.4, 2)
    vents(body, wall(FRONT, 2), -1.95, 0.7, 1.2, 5)
    panes(body, wall(BACK, 2), 0, 1.4, 2)
    joints(body, wall(BACK, 2), (-1.4, 1.4), -0.7, 2.4)
    for side in (LEFT, RIGHT):
        vents(body, wall(side, 3), 0, 0.5, 1.6, 3)
        panes(body, wall(side, 3), 0, 1.65, 2, 0.5, 0.15, high=0.4, light="Glow")
        joints(body, wall(side, 3, 2.5, lean), (-0.9, 0.9), 0.1, 1.3)


def light_tower():
    """A foot, a shaft that spreads towards it, and a wide head with two pairs of panes on every side."""
    rings = [(2, 2, -0.5), (2, 2, 2.42), (1.92, 1.92, 2.5), (1.85, 1.85, 2.5), (1.15, 1.15, 9.0), (0.95, 0.95, 16.0), (2.05, 2.05, 17.0),
             (2.3, 2.3, 17.5), (2.3, 2.3, 20.28), (2.18, 2.18, 20.4), (0.8, 0.8, 20.4), (0.6, 0.6, 21.3), (0.2, 0.2, 21.3), (0.13, 0.13, 26.0)]
    deep = "SlabDeep"
    body = loft("Tower", rings, [deep, deep, deep, "Slab", "Slab", deep, "Slab", "Slab", "Glow", deep, deep, deep, deep], deep, "Slab")
    for side in range(4):
        head = wall(side, 2.3)
        cut(body, head, rect(-2.0, 2.0, 17.95, 19.75), 0.15)
        for x in (-1.4, -0.5, 0.5, 1.4):
            cut(body, head, rect(x - 0.36, x + 0.36, 18.3, 19.4), RECESS, "Glow")
        foot = wall(side, 1.85, 2.5, 0.7 / 6.5)
        cut(body, foot, rect(-0.9, 0.9, 0.5, 3.0), 0.15)
        vents(body, foot, 0, 0.8, 1.2, 5, 0.3)
        shaft = wall(side, 1.15, 9.0, 0.2 / 7.0)
        joints(body, shaft, (0.0,), -2.2, 6.0, 0.6, 0.12)
        for z in (-1.6, 1.4, 4.4):
            cut(body, shaft, rect(-0.18, 0.18, z, z + 0.8), 0.26, "Glow")
    for z, reach in ((22.6, 0.55), (24.2, 0.35)):
        box("Mast bar", (-reach, -0.12, z), (reach, 0.12, z + 0.24), "Glow")
        box("Mast bar", (-0.12, -reach, z), (0.12, reach, z + 0.24), "Glow")


def relay_house():
    body, lean = building("House", 4, 4, 3.4, 3.4, 6.0)
    door(body, FRONT, 4, 0, 2.4, 3.4)
    for side in range(4):
        place = wall(side, 4, 2.5, lean)
        line(body, place, -3.3, 3.3, 1.15, 0.12)
        joints(body, place, (-2.1, 2.1), 1.6, 3.35)
        panes(body, place, 0, 2.0, 4, 0.7, 0.2, high=0.55, light="Glow")
        if side != FRONT:
            panes(body, place, 0, 0.12, 4, 0.6)
            cut(body, wall(side, 4), rect(-2.6, 2.6, 0.5, 1.9), 0.08)
            vents(body, wall(side, 4), 0, 0.65, 3.0, 4, 0.2)
    loft("Pedestal", [(0.9, 0.9, 5.95), (0.9, 0.9, 6.3), (0.75, 0.75, 6.3), (0.7, 0.7, 6.55), (0.62, 0.62, 6.55), (0.4, 0.4, 8.0)],
         ["SlabDeep", "SlabDeep", "Glow", "SlabDeep", "SlabDeep"], "SlabDeep", "SlabDeep")
    dish()


def dish():
    """Sixteen sides, lit inside, tilted 50 degrees up toward the front."""
    axis = Vector((0, -math.cos(math.radians(50)), math.sin(math.radians(50))))
    turn = axis.to_track_quat("Z", "X").to_matrix()
    foot = Vector((0, 0.25, 8.05))
    profile = [(0.7, 0.0), (2.5, 0.38), (4.0, 1.2), (4.0, 1.35), (2.4, 0.58), (0.7, 0.2)]
    corners = [foot + turn @ Vector((math.cos(a) * r, math.sin(a) * r, h)) for r, h in profile for a in (n * math.tau / 16 for n in range(16))]
    faces, materials = [], []
    for level, material in enumerate(("Slab", "Slab", "SlabLight", "SlabLight", "SlabLight")):
        for n in range(16):
            a, b = level * 16 + n, level * 16 + (n + 1) % 16
            faces.append((a, b, b + 16, a + 16))
            materials.append(material)
    faces += [tuple(range(80, 96)), tuple(range(15, -1, -1))]
    materials += ["SlabDeep", "Slab"]
    make("Dish", corners, faces, materials)
    receiver = foot + axis * 3.3
    for n in range(3):
        a = math.tau * (n / 3) + math.pi / 2
        tube(f"Dish strut {n + 1}", foot + turn @ Vector((math.cos(a) * 3.0, math.sin(a) * 3.0, 0.9)), receiver, 0.07, "SlabDeep", sides=4)
    tube("Dish receiver", receiver - axis * 0.35, receiver + axis * 0.3, 0.32, "SlabDeep", 0.2)


def depot_hall():
    body, lean = building("Hall", 7, 3, 6.6, 2.6, 4.5)
    place = wall(FRONT, 3)
    for x in (-4.6, 0.0, 4.6):
        cut(body, place, rect(x - 1.8, x + 1.8, -0.7, 3.4), 0.24, "Slab")
        for n in range(5):
            cut(body, place, rect(x - 1.6, x + 1.6, 0.3 + n * 0.45, 0.42 + n * 0.45), RECESS)
        for n in range(4):
            left = x - 1.6 + n * 0.82
            cut(body, place, rect(left, left + 0.74, 2.6, 3.2), RECESS + 0.02, "Lamp")
        vents(body, wall(BACK, 3), -x, 0.4, 2.4, 3)
        panes(body, wall(BACK, 3), -x, 1.6, 3, 0.6, 0.18, high=0.36, light="Glow")
    heavy_edge(6.72, 3, 3.45, 4.42)
    heavy_edge(6.72, 3, 3.45, 4.42, BACK, 0)
    joints(body, wall(BACK, 3), (-2.3, 2.3), -0.7, 2.5, 0.3)
    joints(body, wall(BACK, 3, 2.5, lean), (-2.3, 2.3), 0.0, 0.9, 0.3)
    for side in (LEFT, RIGHT):
        cut(body, wall(side, 7), rect(-1.8, 1.8, 0.5, 1.9), 0.08)
        panes(body, wall(side, 7), 0, 0.95, 3, 0.8, 0.2, high=0.5, light="Glow")
    for x in (-4.4, 0.0, 4.4):
        loft("Hatch", [(1.1, 0.9, 4.5, x, 0), *capped(1.1, 0.9, 4.6, x, 0, chamfer=0.05)], ["Slab", "SlabLight"], "Slab", chamfer=0.1)


def emblem():
    prism("Emblem", lozenge(0.1), 0.0, 0.05, Matrix.Rotation(math.pi / 2, 4, "X"), "Glow", "Glow", "Glow")


def broken_emblem():
    """The Apocrypha's: the Canon's lozenge cracked from side to side, with squares gone along the crack and the halves slipped."""
    plate = Matrix.Rotation(math.pi / 2, 4, "X")
    for row, squares in enumerate(reversed(BROKEN)):
        for run in re.finditer("X+", squares):
            left, right = run.start() / 10 - 0.4, run.end() / 10 - 0.4
            prism(f"Row {row + 1}", rect(left, right, row / 10, (row + 1) / 10), 0.0, 0.05, plate, "Glow", "Glow", "Glow")


def fabricator():
    """The left half is finished. The right half is layers that slipped, one wall that is there twice, and a bent mast."""
    dice = random.Random(4)
    left = loft("Finished half", [(2.5, 3, -0.5, -1.5, 0), (2.5, 3, 2.5, -1.5, 0), *capped(2.3, 2.6, 4.4, -1.3, 0)],
                ["SlabDeep", "Slab", "SlabLight"], "SlabLight")
    mouth = wall(FRONT, 3)
    opening = rect(-2.6, 2.2, -0.7, 2.8)
    cut(left, mouth, opening, 1.5)
    levels = [-0.5, 0.55, 1.05, 1.6, 2.1, 2.5, 2.95, 3.3, 3.75, 4.05, 4.4, 4.7, 5.0]
    for n, (low, high) in enumerate(zip(levels, levels[1:])):
        slip = 0.04 if high <= 2.5 else 0.17
        inward = max(0.0, (low + high) / 2 - 2.5) * 0.2
        x, y = dice.uniform(-slip, slip), dice.uniform(-slip, slip)
        x0, x1, front, back = 1.0, 4.0 - inward, -3.0 + inward, 2.7 - inward
        if low >= 4.4:
            x0 = 1.55
        if n == 8:  # a layer that stopped early
            x0, front = 2.3, -0.4
        half_x, half_y = (x1 - x0) / 2, (back - front) / 2
        middle = (x0 + half_x + x, front + half_y + y)
        shade = "SlabDeep" if high <= 2.5 else ("SlabLight" if n in (6, 11) else "Slab")
        layer = loft(f"Layer {n + 1}", [(half_x, half_y, low, *middle), (half_x, half_y, high, *middle)], [shade], shade, chamfer=0.06)
        if low < 2.8:
            cut(layer, mouth, opening, 1.5)
    # The back wall of the right half, printed a second time 20 cm behind the first.
    for n, (x0, x1, high) in enumerate(((1.0, 2.1, 3.3), (2.1, 3.1, 2.6), (3.1, 3.96, 1.9))):
        box(f"Second wall {n + 1}", (x0, 2.9, -0.5), (x1, 3.02, high), "Slab")
    bends = [(2.9, 0.8, 5.0), (3.0, 0.7, 6.1), (2.3, 0.2, 6.9), (1.2, -0.2, 7.3)]
    for n, (a, b) in enumerate(zip(bends, bends[1:])):
        tube(f"Mast {n + 1}", a, b, 0.24 - n * 0.05, "SlabDeep", 0.19 - n * 0.05, sides=6)
    face = wall(FRONT, 3, 2.5, 0.2)
    for x0, x1, z in ((-2.5, -1.3, 0.5), (-0.9, -0.55, 0.62), (0.1, 0.8, 0.47)):
        cut(left, face, rect(x0, x1, z, z + 0.1), 0.12, "Glow")
    cut(left, wall(FRONT, 3), rect(-2.95, -2.85, 0.7, 1.9), 0.12, "Glow")
    cut(left, wall(LEFT, 4, 2.5, 0.2), rect(0.9, 1.6, 1.1, 1.2), 0.12, "Glow")
    for low, high in (((2.5, -3.09, 1.2), (2.6, -2.9, 1.55)), ((2.9, -3.09, 1.75), (3.5, -2.9, 1.85)), ((4.0, -0.6, 1.3), (4.09, 0.5, 1.4))):
        box("Sliver", low, high, "Glow")
    vents(left, wall(LEFT, 4), 0, 0.7, 2.2, 5)
    vents(left, wall(BACK, 3), 1.8, 0.7, 2.4, 5)


def case():
    body = loft("Case", [(0.26, 0.085, 0.0), (0.3, 0.125, 0.04), (0.3, 0.125, 0.36), (0.26, 0.085, 0.4)], ["SlabDeep", "Slab", "SlabDeep"],
                "SlabDeep", "SlabDeep", 0.05)
    for side in (FRONT, BACK):
        place = wall(side, 0.125)
        cut(body, place, rect(-0.12, 0.12, 0.125, 0.275), 0.012, out=0.05)
        cut(body, place, rect(-0.075, 0.075, 0.155, 0.245), 0.02, "Lamp", out=0.05)
        joints(body, place, (-0.19, 0.19), 0.02, 0.38, 0.025, 0.012)
    for x in (-0.1, 0.1):
        box("Handle post", (x - 0.015, -0.018, 0.4), (x + 0.015, 0.018, 0.43), "SlabDeep")
    box("Handle", (-0.115, -0.018, 0.42), (0.115, 0.018, 0.45), "SlabDeep")


# ---- the hub


def print_hall():
    """A low wide mass, a bastion with the emblem and the gate in front of it, and a slim tower that rises out of both.

    The lines are wider than on other pieces: this one is seen from the whole hub, and may be lit twice as much.
    """
    light, wide = "SlabLight", 0.18
    base = loft("Base", [(13, 8, -0.5), (13, 8, 2.5), *capped(13, 8, 4.0)], ["SlabDeep", "Slab", light], light, chamfer=0.075)

    # The low mass, with lit corners and a lit rim.
    low_x, low_y = 2.0 / 9.0, 1.6 / 9.0
    mass = loft("Mass", [(10, 6.8, 4.0), (8.0, 5.2, 13.0), (7.82, 5.02, 13.18)], [("Slab", "Glow"), "Glow"], light, chamfer=wide)

    # The bastion: its front leans back and its back stands inside the tower.
    lean = 0.2
    bastion = loft("Bastion", [(4.9, 3.25, 4.0, 0, -4.25), (3.1, 1.95, 17.0, 0, -2.95), (2.92, 1.77, 17.18, 0, -2.95)],
                   [("Slab", "Glow"), "Glow"], light, chamfer=wide)
    face = wall(FRONT, 7.5, 4.0, lean)
    outer, inner = [(-2.8, 3.7), (2.8, 3.7), (2.2, 9.9), (-2.2, 9.9)], [(-2.55, 3.95), (2.55, 3.95), (2.0, 9.65), (-2.0, 9.65)]
    # The panel is a solid of its own: cutting the frame out in four pieces with shared sides left a triangle inside out.
    cut(bastion, face, outer, RECESS + 0.03, "Glow")
    panel = prism("Emblem panel", inner, -RECESS - 0.1, -RECESS, face, "Glow", "SlabDeep", "SlabDeep")
    cut(panel, face, lozenge(0.4, 4.6), RECESS + 0.05, "Glow", "Glow")
    joints(bastion, face, (-1.1, 1.1), 10.5, 12.6, 0.2, 0.15)

    # The tower and its crown.
    tower_x, tower_y = 1.6 / 11.0, 1.6 / 11.0
    tower = loft("Tower", [(5.2, 4.6, 12.0), (3.6, 3.0, 23.0), (3.45, 2.85, 23.15)], [("Slab", "Glow"), light], light, chamfer=0.12)
    crown = loft("Crown", [(3.1, 2.6, 23.0), *capped(2.8, 2.3, 25.2), (2.2, 1.9, 25.2), *capped(2.0, 1.7, 27.0)],
                 ["Slab", light, light, "Slab", light], light)
    for side, half, across in ((FRONT, 4.6, tower_y), (BACK, 4.6, tower_y), (LEFT, 5.2, tower_x), (RIGHT, 5.2, tower_x)):
        place = wall(side, half, 12.0, across)
        if side in (FRONT, BACK):
            for x in (-2.4, 2.4):
                panes(tower, place, x, 9.1, 2, 0.7, 0.15, high=0.6, light="Glow")
                cut(tower, place, rect(x - 0.75, x + 0.75, 5.6, 8.4), 0.2)
            for x in (-1.95, 1.95):
                panes(crown, wall(side, 2.6, 23.0, 0.3 / 2.2), x, 1.0, 1, 1.1, high=0.5, light="Glow")
        else:
            cut(tower, place, rect(-1.2, 1.2, 2.6, 8.7), 0.15)
            for x in (-0.5, 0.5):
                cut(tower, place, rect(x - 0.18, x + 0.18, 3.0, 8.3), RECESS, "Glow")
            panes(tower, place, 0, 9.4, 3, 0.7, 0.15, high=0.6, light="Glow")
    # A rib of light between two fins, up the front and the back and past the roofs.
    for turn in (FRONT, BACK):
        along = Matrix.Rotation(turn * math.pi / 2, 4, "Z") @ Matrix(((0, 0, 1, 0), (1, 0, 0, 0), (0, 1, 0, 0), (0, 0, 0, 1)))
        foot = 16.0 if turn == FRONT else 13.5
        front = -4.33 - (16.0 - foot) * 0.142
        for x in (-0.68, 0.68):
            prism("Fin", [(front, foot), (-1.3, foot), (-1.3, 28.2), (-2.6, 28.2)], x - 0.42, x + 0.42, along, "Slab",
                  sides=["Slab", "Slab", light, "Slab"])
        prism("Rib", [(front + 0.2, foot), (-1.3, foot), (-1.3, 27.9), (-2.4, 27.9)], -0.26, 0.26, along, "Glow", sides=["Glow"] * 4)

    # The base: panels with a band of panes, and a line of light under the edge.
    for side, half, places in ((BACK, 8, (-9, -3, 3, 9)), (LEFT, 13, (-4.5, 0, 4.5)), (RIGHT, 13, (-4.5, 0, 4.5)), (FRONT, 8, (-9.2, 9.2))):
        place = wall(side, half)
        for x in places:
            cut(base, place, rect(x - 1.7, x + 1.7, 0.5, 2.0), 0.1)
            panes(base, place, x, 0.95, 3, 0.8, 0.2, high=0.5, light="Glow")
            line(base, place, x - 1.7, x + 1.7, 3.3, 0.15)
        joints(base, place, [x + (3.0 if side == BACK else 2.25) for x in places[:-1]] if side != FRONT else (-5.9, 5.9), -0.7, 3.6, 0.2, 0.15)

    # The low mass has slits on the back, and a band of panes and slabs on its sides.
    back = wall(BACK, 6.8, 4.0, low_y)
    joints(mass, back, (-5.4, 5.4), 0.4, 8.2, 0.2, 0.15)
    for x in (-2.6, 2.6):
        cut(mass, back, rect(x - 0.9, x + 0.9, 1.0, 7.6), 0.15)
        for slit in (x - 0.35, x + 0.35):
            cut(mass, back, rect(slit - 0.15, slit + 0.15, 1.4, 7.2), RECESS, "Glow")
    for side in (LEFT, RIGHT):
        place = wall(side, 10, 4.0, low_x)
        panes(mass, place, 0, 6.2, 4, 0.8, 0.2, high=0.7, light="Glow")
        joints(mass, place, (-1.6, 1.6), 0.4, 5.4, 0.2, 0.15)

    portal = loft("Gate", [(5.0, 1.4, -0.5, 0, -6.65), (5.0, 1.4, 2.5, 0, -6.65), *capped(4.5, 1.4, 6.0, 0, -6.65)],
                  ["SlabDeep", "Slab", light], light)
    place = wall(FRONT, 8.05)
    for solid in (base, bastion, portal):  # the gate goes through the portal into what is behind it
        cut(solid, place, rect(-3.6, 3.6, -0.7, 5.0), 0.12, "Glow", "Glow")
        cut(solid, place, rect(-3.42, 3.42, -0.8, 4.82), 1.0)
        lit(solid, place, -2.9, 2.9, 0.4, 3.9, 4, 1.05, 0.2)
    box("Canopy", (-4.3, -8.5, 5.15), (4.3, -7.9, 5.55), light, 0.06)

    upright = Matrix.Rotation(math.pi / 2, 4, "X")  # an outline of X and Z, drawn out toward the front
    for sign in (-1, 1):
        # The pair of towers beside the emblem, each with two slits of light in one deep frame.
        flank = loft("Flank tower", [(1.7, 1.35, 4.0, sign * 6.8, -6.6), *capped(1.3, 1.0, 11.5, sign * 6.8, -5.75)], ["Slab", light], "SlabDeep")
        slits = wall(FRONT, 7.95, 4.0, 1.2 / 7.4, sign * 6.8)
        cut(flank, slits, rect(-0.85, 0.85, 0.9, 6.5), 0.15)
        for x in (-0.38, 0.38):
            cut(flank, slits, rect(x - 0.2, x + 0.2, 1.2, 6.2), RECESS, "Glow")
        for x in (-0.95, 0.95):
            for y in (-6.4, -5.1):
                box("Edge light", (sign * 6.8 + x - 0.25, y - 0.25, 11.4), (sign * 6.8 + x + 0.25, y + 0.25, 11.75), "Glow")
        for y in (-4.1, 4.1):
            top = 4.0 + 2.7 / (1 - low_x) * 0.985
            outline = [(9.8, 4.0), (12.7, 4.0), (12.7 - (top - 4.0), top)]
            kinds = ["Slab", light, "Slab"]
            if sign < 0:
                outline, kinds = [(-x, z) for x, z in reversed(outline)], [light, "Slab", "Slab"]
            prism("Buttress", outline, -y - 0.8, -y + 0.8, upright, "Slab", sides=kinds)
        # A stack on each back corner of the low mass.
        x, y = sign * 6.9, 4.1
        stack = loft("Stack", [(0.8, 0.8, 12.5, x, y), (0.8, 0.8, 13.9, x, y), (0.6, 0.6, 14.1, x, y), *capped(0.55, 0.55, 19.0, x, y)],
                     ["SlabDeep", light, "Slab", light], light)
        for side, half, across in ((FRONT, 0.6 - y, x), (BACK, y + 0.6, -x), (LEFT, 0.6 - x, -y), (RIGHT, x + 0.6, y)):
            joints(stack, wall(side, half, 14.1, 0.05 / 4.9, across), (0.0,), 0.5, 4.3, 0.36, 0.14)
        tube("Stack tip", (x, y, 18.95), (x, y, 19.7), 0.2, "Glow", 0.12, 6)
        loft("Mast", [(0.42, 0.42, 26.9, sign * 1.15, 0), (0.42, 0.42, 28.0, sign * 1.15, 0), (0.2, 0.2, 28.0, sign * 1.15, 0),
                      (0.13, 0.13, 34.0, sign * 1.15, 0)], ["SlabDeep"] * 3, "SlabDeep", "SlabDeep")
        for z in (28.0, 29.8, 31.6):
            box("Mast collar", (sign * 1.15 - 0.32, -0.32, z), (sign * 1.15 + 0.32, 0.32, z + 0.35), "Glow")
        # Lit blocks on the corners of the roofs.
        for x, y, z in ((7.2, -4.4, 13.1), (2.5, -4.2, 17.1), (3.1, 2.5, 23.1), (3.1, -2.5, 23.1)):
            box("Edge light", (sign * x - 0.35, y - 0.35, z), (sign * x + 0.35, y + 0.35, z + 0.6), "Glow")


def workshop():
    """A long low hall with four bays under one heavy edge, a second storey set back on it, and three chimneys."""
    body, lean = building("Workshop", 10, 4, 9.5, 3.5, 5.0)
    place = wall(FRONT, 4)
    side_on = Matrix(((0, 0, 1, 0), (1, 0, 0, 0), (0, 1, 0, 0), (0, 0, 0, 1)))  # an outline of Y and Z, drawn out along X
    for x in (-7.5, -2.5, 2.5, 7.5):
        cut(body, place, rect(x - 1.55, x + 1.55, -0.7, 3.85), 0.24)
        cut(body, place, rect(x - 1.0, x + 1.0, -0.8, 2.6), 0.32)
        lit(body, place, x - 0.9, x + 0.9, 0.2, 2.5, 2, 0.34)
        panes(body, place, x, 2.95, 4, 0.6, 0.12, 0.34, 0.6)
        for edge in (x - 1.95, x + 1.95):
            prism("Buttress", [(-3.9, -0.5), (-3.62, 4.15), (-4.03, 3.74), (-4.03, -0.5)], edge - 0.38, edge + 0.38, side_on,
                  sides=["Slab", "SlabLight", "Slab", "Slab"])
        for edge in (x - 1.28, x + 1.28):
            for n in range(5):
                cut(body, place, rect(edge - 0.18, edge + 0.18, 0.5 + n * 0.4, 0.65 + n * 0.4), 0.32)
        panes(body, wall(BACK, 4), -x, 1.2, 3, 0.8, 0.2, high=0.36, light="Glow")
        vents(body, wall(BACK, 4), -x, 0.3, 2.8, 2)
    edge = prism("Edge", [(-3.3, 3.95), (-3.3, 4.85), (-3.72, 4.85), (-4.03, 4.5), (-4.03, 3.95)], -9.55, 9.55, side_on,
                 sides=["Slab", "SlabLight", "SlabLight", "Slab", "SlabDeep"])
    line(edge, wall(FRONT, 4.03), -9.3, 9.3, 4.22, 0.14, 0.2)
    line(body, wall(BACK, 4, 2.5, lean), -9.2, 9.2, 2.05, 0.15)
    joints(body, wall(BACK, 4, 2.5, lean), (-5, 0, 5), 0.1, 1.7, 0.2)
    joints(body, wall(BACK, 4), (-5, 0, 5), -0.7, 2.4, 0.2)
    for side in (LEFT, RIGHT):
        panes(body, wall(side, 10), 0, 1.2, 4)
        line(body, wall(side, 10, 2.5, lean), -3.0, 3.0, 1.9, 0.15)
        joints(body, wall(side, 10, 2.5, lean), (-1.5, 1.5), 0.1, 1.6, 0.2)

    # The second storey, with a green band of panes on every side.
    slope = 0.4 / 2.6
    upper = loft("Upper storey", [(5.7, 2.3, 4.9, -3.5, 0.6), *capped(5.3, 1.9, 7.6, -3.5, 0.6)], ["Slab", "SlabLight"], "SlabLight")
    front = wall(FRONT, 1.7, 5.0, slope, -3.5)
    panes(upper, front, -1.6, 1.1, 5, 0.9, 0.2, high=0.7, light="Glow")
    cut(upper, front, rect(2.2, 4.4, 0.5, 1.9), 0.12)
    vents(upper, front, 3.3, 0.6, 1.8, 4, 0.24)
    panes(upper, wall(BACK, 2.9, 5.0, slope, 3.5), 0, 1.1, 5, 0.9, 0.2, high=0.7, light="Glow")
    panes(upper, wall(LEFT, 9.2, 5.0, slope, -0.6), 0, 1.1, 2, 0.9, 0.2, high=0.7, light="Glow")
    panes(upper, wall(RIGHT, 2.2, 5.0, slope, 0.6), 0, 1.1, 2, 0.9, 0.2, high=0.7, light="Glow")
    for x in (-8.5, 1.5):
        for y in (-0.95, 2.15):
            box("Edge light", (x - 0.22, y - 0.22, 7.55), (x + 0.22, y + 0.22, 7.9), "Glow")
    box("Roof block", (-6.0, 0.0, 7.55), (-4.0, 1.4, 8.2), "Slab", 0.08)

    for x, top in ((3.9, 9.4), (5.9, 11.2), (7.9, 11.2)):
        tube("Chimney foot", (x, 0.9, 4.95), (x, 0.9, 5.7), 0.8, "SlabDeep")
        tube("Chimney", (x, 0.9, 5.7), (x, 0.9, top - 0.45), 0.62, "SlabDeep")
        tube("Chimney ring", (x, 0.9, 7.3), (x, 0.9, 7.6), 0.72, "Slab")
        tube("Chimney rim", (x, 0.9, top - 0.45), (x, 0.9, top - 0.15), 0.62, "Lamp")
        tube("Chimney top", (x, 0.9, top - 0.15), (x, 0.9, top), 0.7, "SlabDeep")


def pylon():
    body = loft("Pylon", [(1.5, 1.5, -0.5), (1.5, 1.5, 2.42), (1.42, 1.42, 2.5), *capped(0.55, 0.55, 9.0)],
                ["SlabDeep", "SlabDeep", "Slab", "Slab"], "Slab", "Slab")
    for side in range(4):
        place = wall(side, 1.42, 2.5, 0.87 / 6.42)
        cut(body, place, rect(-0.4, 0.4, 5.65, 5.95), 0.12, "Glow", flare=0.4)
        joints(body, place, (0.0,), 0.6, 4.9, 0.3, 0.12)


def terminal():
    body = loft("Terminal", [(0.6, 0.4, 0.0), (0.6, 0.4, 0.14), (0.56, 0.36, 0.18), (0.56, 0.36, 0.96), (0.58, 0.37, 1.95, 0, 0.02),
                             (0.58, 0.37, 2.03, 0, 0.02), (0.6, 0.38, 2.04, 0, 0.02), (0.57, 0.35, 2.1, 0, 0.02)],
                ["Slab", "Slab", "Slab", "Slab", "Glow", "Slab", "Slab"], "Slab", "Slab", 0.04)
    for thing in (body,):
        for face in thing.data.polygons:  # the band runs round the cut corners as well
            if 1.95 < face.center.z < 2.03:
                face.material_index = thing.data.materials.find("Glow")
    tilt = wall(FRONT, 0.29, 1.5, math.tan(math.radians(10)))
    cut(body, tilt, rect(-0.475, 0.475, -0.3, 0.3), 0.0, "Screen", "Slab", 0.15, 0.3)
    box("Shelf", (-0.52, -0.46, 0.97), (0.52, -0.33, 1.03), "Slab", 0.02)
    cut(body, wall(FRONT, 0.36), rect(-0.27, 0.27, 0.62, 0.74), 0.12, "Screen", "Slab", out=0.1)
    for side in (LEFT, RIGHT):
        cut(body, wall(side, 0.56), rect(-0.2, 0.2, 0.35, 0.8), 0.03, "Slab", "Slab", out=0.1)


def clip(points, reach):
    """Keep what lies inside an octagon whose sides are as far from the middle as `reach`."""
    for n in range(8):
        nx, ny = math.cos(n * math.pi / 4), math.sin(n * math.pi / 4)
        kept = []
        for k, p in enumerate(points):
            q = points[(k + 1) % len(points)]
            a, b = reach - p[0] * nx - p[1] * ny, reach - q[0] * nx - q[1] * ny
            if a >= 0:
                kept.append(p)
            if (a < 0) != (b < 0) and abs(a - b) > 1e-9:
                kept.append((p[0] + (q[0] - p[0]) * a / (a - b), p[1] + (q[1] - p[1]) * a / (a - b)))
        points = kept
        if len(points) < 3:
            return []
    return points


def octagon(reach):
    size = reach / math.cos(math.pi / 8)
    return [(math.cos(a) * size, math.sin(a) * size) for a in ((n + 0.5) * math.pi / 4 for n in range(8))]


def sign(name):
    """The plate that stands on a terminal and says what it is for, the same from both sides."""
    for x in (-0.25, 0.25):
        box("Post", (x - 0.05, -0.05, 0.0), (x + 0.05, 0.05, 0.1), "SlabDeep")
    place = Matrix.Rotation(math.pi / 2, 4, "X")
    corner = 0.08
    outline = [(-0.44, 0.08), (0.44, 0.08), (0.44, 0.7 - corner), (0.44 - corner, 0.7), (corner - 0.44, 0.7), (-0.44, 0.7 - corner)]
    prism("Plate", outline, -0.07, 0.07, place, "Slab", "SlabDeep", "SlabDeep")
    rows, square = SIGNS[name], 0.08
    top = 0.39 + len(rows) * square / 2
    for side in (FRONT, BACK):
        for n, row in enumerate(rows):
            for run in re.finditer("X+", row):
                left, right = ((end - len(row) / 2) * square for end in run.span())
                prism("Mark", rect(left, right, top - (n + 1) * square, top - n * square), 0.0, 0.02, wall(side, 0.07), "Lamp", "Lamp", "Lamp")


def jump_gate():
    """Two horns with a lintel between them. It is the same from the front and the back, because people come out of both."""
    for side in (-1, 1):
        rings = [(1.4, 1.5, -0.5), (1.4, 1.5, 2.42), (1.32, 1.42, 2.5), (0.9, 0.77, 7.3), (0.6, 0.72, 8.0)]
        pier = loft("Pier", [(x, y, z, side * (2.2 + x), 0) for x, y, z in rings], ["SlabDeep", "SlabLight", "Slab", "SlabLight"], "SlabLight")
        slope = (1.42 - 0.77) / (7.3 - 2.5)
        for face in (FRONT, BACK):
            turned = side if face == FRONT else -side
            leaning = wall(face, 1.42, 2.5, slope, turned * 2.62)
            cut(pier, leaning, rect(-0.125, 0.125, 0.5, 4.1), 0.12, "Glow", flare=0.5)
            cut(pier, wall(face, 1.5, 0.0, 0.0, turned * 3.6), rect(-0.85, 0.85, 0.5, 1.9), 0.12, "SlabDeep", "Slab")
        cut(pier, wall(LEFT if side > 0 else RIGHT, -2.2), rect(-0.45, 0.45, 0.6, 3.9), 0.2)
        outer = wall(RIGHT if side > 0 else LEFT, 5.0)
        cut(pier, outer, rect(-0.8, 0.8, 0.5, 1.9), 0.12, "SlabDeep", "Slab")
    along = Matrix(((0, 0, 1, 0), (1, 0, 0, 0), (0, 1, 0, 0), (0, 0, 0, 1)))
    prism("Lintel", [(-0.82, 4.4), (0.82, 4.4), (0.9, 4.48), (0.75, 6.1), (0.65, 6.2), (-0.65, 6.2), (-0.75, 6.1), (-0.9, 4.48)], -2.2, 2.2, along,
          sides=["SlabDeep", "SlabLight", "Slab", "SlabLight", "SlabLight", "SlabLight", "Slab", "SlabLight"])
    box("Keystone", (-0.75, -1.0, 4.58), (0.75, 1.0, 6.75), "SlabDeep", 0.1)


def jump_field():
    """What stands in an open gate: hexagons one behind the other, narrower towards whoever walks up from either side."""
    for y, outside, wide, deep in ((0.0, 2.05, 0.2, 0.2), (-0.4, 1.45, 0.14, 0.12), (0.4, 1.45, 0.14, 0.12), (-0.7, 0.9, 0.1, 0.1), (0.7, 0.9, 0.1, 0.1)):
        corners = [(radius * math.cos(n * math.pi / 3), y + deep * end, radius * math.sin(n * math.pi / 3))
                   for end in (-0.5, 0.5) for radius in (outside, outside - wide) for n in range(6)]
        faces = []
        for n in range(6):
            m = (n + 1) % 6
            faces += [(n, m, m + 6, n + 6), (n + 12, n + 18, m + 18, m + 12), (n, n + 12, m + 12, m), (n + 6, m + 6, m + 18, n + 18)]
        make("Ring", corners, faces, ["Archive"] * len(faces))


def generator():
    """A closed foot with four claws on it, open to all sides, so that from anywhere it is seen whether there is a core between them."""
    foot = loft("Foot", [(1.6, 1.6, -0.5), (1.6, 1.6, 2.3), (1.4, 1.4, 2.5)], ["SlabDeep", "SlabLight"], "Slab", "Slab")
    for side in range(4):
        place = wall(side, 1.6)
        cut(foot, place, rect(-1.1, 1.1, 0.5, 1.9), 0.12, "SlabDeep", "Slab")
        cut(foot, place, rect(-0.7, 0.7, 1.15, 1.25), 0.2, "Glow", flare=0.4)
    for x, y in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
        rings = [(0.26, 0.26, 2.4, x * 1.05, y * 1.05), (0.24, 0.24, 4.3, x * 1.05, y * 1.05), (0.16, 0.16, 5.2, x * 0.72, y * 0.72),
                 (0.08, 0.08, 5.6, x * 0.45, y * 0.45)]
        loft("Claw", rings, ["Slab", "SlabLight", "SlabLight"], "SlabLight", "SlabLight", 0.05)
    loft("Socket", [(0.55, 0.55, 2.4), (0.55, 0.55, 2.7), (0.35, 0.35, 2.85)], ["SlabDeep", "SlabDeep"], "SlabDeep", "Slab")


def generator_core():
    """What hangs between the claws of a generator that runs: a long crystal of six sides around its own middle."""
    corners = [(0.0, 0.0, -1.1)] + [(0.7 * math.cos(n * math.pi / 3), 0.7 * math.sin(n * math.pi / 3), z) for z in (-0.35, 0.35) for n in range(6)]
    corners.append((0.0, 0.0, 1.1))
    faces = []
    for n in range(6):
        m = (n + 1) % 6
        faces += [(0, m + 1, n + 1), (n + 1, m + 1, m + 7, n + 7), (n + 7, m + 7, 13)]
    make("Core", corners, faces, ["Archive"] * len(faces))


def plaza():
    corners, faces, materials = [], [], []

    def flat(points, z, material):
        faces.append(tuple(range(len(corners), len(corners) + len(points))))
        corners.extend((x, y, z) for x, y in points)
        materials.append(material)

    flat(octagon(33.25), 0.01, "SlabLight")
    for column in range(-9, 9):
        for row in range(-9, 9):
            slab = clip(rect(column * 4 + 0.02, column * 4 + 3.98, row * 4 + 0.02, row * 4 + 3.98), 33.2)
            if slab:
                flat(slab, 0.03, "Pavement")
    for inner, outer, material in ((33.2, 33.7, "Glow"), (33.7, 34.0, "Pavement")):
        a, b = octagon(inner), octagon(outer)
        for n in range(8):
            flat([a[n], b[n], b[(n + 1) % 8], a[(n + 1) % 8]], 0.03, material)
    rim = octagon(34.0)
    for n in range(8):
        a, b = rim[n], rim[(n + 1) % 8]
        faces.append(tuple(range(len(corners), len(corners) + 4)))
        corners.extend([(*a, -0.1), (*b, -0.1), (*b, 0.03), (*a, 0.03)])
        materials.append("Pavement")
    make("Plaza", corners, faces, materials)


def lamp():
    body = loft("Lamp", [(0.35, 0.175, -0.5), (0.35, 0.175, 0.5)], ["SlabDeep"], "SlabDeep", "SlabDeep", 0.04)
    for side in (FRONT, BACK):
        for x in (-0.155, 0.155):
            cut(body, wall(side, 0.175), rect(x - 0.12, x + 0.12, 0.18, 0.4), 0.03, "Lamp", out=0.1)


# ---- the weapon and the far hills


def marksman_rifle():
    along = Matrix(((0, 0, 1, 0), (1, 0, 0, 0), (0, 1, 0, 0), (0, 0, 0, 1)))  # an outline of Y and Z, drawn out along X

    def plate(name, outline, half, material):
        area = sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(outline, outline[1:] + outline[:1]))
        return prism(name, outline if area > 0 else outline[::-1], -half, half, along, material, material, material)

    receiver = plate("Receiver", [(-0.2, 0.04), (0.1, 0.04), (0.13, 0.07), (0.13, 0.125), (0.1, 0.15), (-0.2, 0.15)], 0.03, "Gunmetal")
    for side, x0, x1 in ((RIGHT, -0.12, 0.02), (LEFT, -0.02, 0.12)):
        cut(receiver, wall(side, 0.03), rect(x0, x1, 0.085, 0.125), 0.006, "Polymer", "Polymer", out=0.05)
    guard = plate("Handguard", [(-0.47, 0.065), (-0.45, 0.045), (-0.2, 0.045), (-0.2, 0.145), (-0.45, 0.145), (-0.47, 0.13)], 0.027, "Polymer")
    for side, sign in ((RIGHT, 1), (LEFT, -1)):
        ends = sorted((sign * -0.45, sign * -0.22))
        cut(guard, wall(side, 0.027), rect(*ends, 0.103, 0.113), 0.004, "Glow", "Glow", out=0.05)
    plate("Fore grip", [(-0.295, 0.05), (-0.245, 0.05), (-0.25, -0.055), (-0.285, -0.06)], 0.016, "Polymer")
    plate("Grip", [(-0.025, 0.045), (0.035, 0.045), (0.06, -0.085), (0.01, -0.095)], 0.018, "Polymer")
    plate("Magazine", [(-0.165, 0.045), (-0.085, 0.045), (-0.095, -0.105), (-0.17, -0.09)], 0.017, "Gunmetal")
    plate("Magazine foot", [(-0.092, -0.1), (-0.09, -0.12), (-0.176, -0.105), (-0.173, -0.086)], 0.021, "Polymer")
    plate("Trigger guard", [(-0.085, 0.022), (-0.03, 0.022), (-0.02, 0.03), (-0.02, 0.04), (-0.035, 0.03), (-0.085, 0.03)], 0.007, "Gunmetal")
    plate("Trigger", [(-0.052, 0.045), (-0.04, 0.045), (-0.046, 0.028), (-0.054, 0.028)], 0.004, "Gunmetal")
    # The stock is two bars and a plate, open between them.
    plate("Stock top", [(0.12, 0.09), (0.32, 0.09), (0.32, 0.125), (0.12, 0.125)], 0.016, "Gunmetal")
    plate("Stock strut", [(0.1, 0.05), (0.13, 0.075), (0.32, -0.02), (0.32, -0.055)], 0.012, "Gunmetal")
    plate("Cheek rest", [(0.15, 0.125), (0.28, 0.125), (0.27, 0.15), (0.16, 0.15)], 0.02, "Polymer")
    plate("Butt", [(0.318, -0.065), (0.345, -0.07), (0.35, 0.13), (0.318, 0.135)], 0.02, "Polymer")
    tube("Barrel", (0, -0.45, 0.1), (0, -0.83, 0.1), 0.015, "Gunmetal")
    tube("Barrel collar", (0, -0.47, 0.1), (0, -0.51, 0.1), 0.023, "Gunmetal")
    tube("Muzzle", (0, -0.82, 0.1), (0, -0.9, 0.1), 0.026, "Gunmetal", 0.022, caps="Polymer")
    tube("Optic", (0, 0.05, 0.215), (0, -0.2, 0.215), 0.027, "Gunmetal")
    tube("Optic front", (0, -0.2, 0.215), (0, -0.25, 0.215), 0.027, "Gunmetal", 0.042)
    tube("Optic bell", (0, -0.25, 0.215), (0, -0.31, 0.215), 0.042, "Gunmetal", caps="Lens")
    tube("Optic eye", (0, 0.05, 0.215), (0, 0.11, 0.215), 0.034, "Polymer", caps="Lens")
    tube("Optic knob", (0, -0.07, 0.235), (0, -0.07, 0.262), 0.016, "Polymer")
    for y in (-0.14, 0.0):
        plate("Optic mount", [(y - 0.02, 0.149), (y + 0.02, 0.149), (y + 0.015, 0.195), (y - 0.015, 0.195)], 0.018, "Gunmetal")


def capital():
    """The Canon's capital as it is seen from two kilometers: a print hall of 360 m with a city at its foot.

    Its lines are 4 m thick, because at that distance one line of the screen covers 2 m. The emblem is on every side.
    """
    light = "SlabLight"
    lean = 0.176  # 10 degrees
    rings = [(120, 120, -10), *capped(120, 120, 28, chamfer=4), (92, 92, 28), (60, 60, 210)]
    bands = ["SlabDeep", light, light, "Slab"]
    for low, high, half in ((210, 244, 50), (244, 268, 37), (268, 288, 26)):
        rings += [(half, half, low), *capped(half - lean * (high - low), half - lean * (high - low), high, chamfer=2)]
        bands += [light, "Slab", light]
    body = loft("Hall", rings, bands, light, chamfer=2)
    for side in range(4):
        face = wall(side, 92, 28, lean)
        cut(body, face, [(-33, 46), (33, 46), (28, 124), (-28, 124)], 6)
        prism("Emblem", lozenge(5.0, 57.0), -7, -4.5, face, "Glow", "Glow", "Glow")
        cut(body, face, rect(-54, 54, 172, 176), 3, "Glow", flare=0.3)
        joints(body, face, (-45, 45), 8, 160, 5, 4)
    upright = Matrix.Rotation(math.pi / 2, 4, "X")
    for side in range(4):
        for y in (-58, 58):  # in pairs, leaning on the hall at 45 degrees
            prism("Buttress", [(76, 28), (118, 28), (74, 72)], y - 7, y + 7, Matrix.Rotation(side * math.pi / 2, 4, "Z") @ upright, "Slab",
                  sides=["Slab", light, "Slab"])
    for x, top in ((-9, 360), (9, 336)):
        tube("Mast", (x, 0, 287), (x, 0, top), 3.2, "SlabDeep", 1.8, 4)
    dice = random.Random(5)
    for _ in range(90):
        angle, away = dice.uniform(0, math.tau), dice.uniform(150, 300)
        x, y = math.cos(angle) * away, math.sin(angle) * away
        half_x, half_y = dice.uniform(9, 20), dice.uniform(9, 20)
        if max(abs(x) - half_x, abs(y) - half_y) < 128:
            continue
        top = dice.choice((14, 14, 20, 20, 28, 40, 58)) * (1.25 - away / 420)
        inward = min(lean * top, 0.4 * min(half_x, half_y)) if top > 22 else 0
        block = loft("Block", [(half_x, half_y, -10, x, y), (half_x, half_y, 3, x, y), (half_x - inward, half_y - inward, top, x, y)],
                     ["SlabDeep", "Slab"], light, chamfer=0.01)
        if top > 32:
            for side, half, across in ((FRONT, half_y, x), (BACK, half_y, -x), (RIGHT, half_x, y), (LEFT, half_x, -y)):
                width = (half_x if side in (FRONT, BACK) else half_y) - inward - 1
                off = {FRONT: -y, BACK: y, RIGHT: x, LEFT: -x}[side]
                prism("Line", rect(-width, width, top - 6, top - 3), -1, 0.5, wall(side, half + off, 3, inward / (top - 3), across), "Glow", "Glow", "Glow")


MAKERS = {
    "LowWall": low_wall, "HighBlock": high_block, "GuardHut": guard_hut, "LightTower": light_tower, "RelayHouse": relay_house,
    "DepotHall": depot_hall, "Emblem": emblem, "EmblemBroken": broken_emblem, "Fabricator": fabricator, "Case": case, "PrintHall": print_hall, "Workshop": workshop,
    "Pylon": pylon, "Terminal": terminal, "Plaza": plaza, "Lamp": lamp, "MarksmanRifle": marksman_rifle, "Capital": capital,
    "JumpGate": jump_gate, "JumpField": jump_field, "Generator": generator, "GeneratorCore": generator_core, **{name: functools.partial(sign, name) for name in SIGNS},
}


def make_piece(name, folder):
    """Model one piece in an empty file, save it and export it. Gives the number of triangles and what differs from the brief."""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    folder.mkdir(parents=True, exist_ok=True)
    path = folder / f"{name}.blend"
    bpy.ops.wm.save_as_mainfile(filepath=str(path), compress=True)
    addon.set_up_piece(name)
    MAKERS[name]()
    if name not in ("JumpField", "GeneratorCore"):  # they hang around their origin and are seen from below
        open_below(-0.5)
    if name in ("Case", "Terminal"):
        open_below(0.0)
    bpy.context.view_layer.update()
    _, triangles, remarks = addon.export_piece()
    bpy.ops.wm.save_mainfile(compress=True)
    path.with_suffix(".blend1").unlink(missing_ok=True)
    return triangles, remarks


def main():
    words = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    replace = "--replace" in words
    names = [word for word in words if word != "--replace"] or list(MAKERS)
    unknown = [name for name in names if name not in MAKERS]
    if unknown:
        raise SystemExit(f"no such piece: {', '.join(unknown)}")
    for name in names:
        folder = ART / FOLDERS.get(name, "Site")
        if (folder / f"{name}.blend").exists() and not replace:
            print(f"{name}: left as it is")
            continue
        triangles, remarks = make_piece(name, folder)
        print(f"{name}: {triangles} triangles, {'; '.join(remarks) or 'everything is as the brief asks'}")


if __name__ == "__main__":
    main()
