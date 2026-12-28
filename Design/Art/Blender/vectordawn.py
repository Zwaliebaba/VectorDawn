"""Vector:Dawn's Blender add-on: sets up a piece of the art brief, checks it, and exports it for the game.

Install it once with Preferences > Add-ons > Install from Disk. Its panel is in the 3D view's sidebar (N), under
Vector:Dawn. It finds the repository from where the .blend file is saved, so save a new file under Design/Art first.

It also runs without a window:

    blender -b LowWall.blend --python vectordawn.py -- export
    blender -b Landscape.blend --python vectordawn.py -- ground
"""

import importlib.util
import math
import struct
import sys
from pathlib import Path
from types import SimpleNamespace

import bpy
import numpy as np
from mathutils import Matrix

bl_info = {
    "name": "Vector:Dawn", "author": "Vector:Dawn", "version": (1, 3, 0), "blender": (4, 1, 0),
    "location": "3D View > Sidebar > Vector:Dawn", "description": "Set up, check and export the game's art", "category": "Import-Export",
}

PIECE_NAMES = ("LowWall", "HighBlock", "GuardHut", "LightTower", "RelayHouse", "DepotHall", "Fabricator", "Case", "Terminal", "PrintHall",
               "Workshop", "Pylon", "Plaza", "Lamp", "MarksmanRifle", "Emblem", "EmblemBroken", "FarLand", "River", "FallRock", "Capital", "JumpGate", "JumpField", "Generator", "GeneratorCore", "SignOrders", "SignMarket", "SignWorks",
               "TreeOrchard", "TreeTallA", "TreeTallB", "TreeTallC", "TreeWideA", "TreeWideB", "TreeWideC",
               "TreeMisprintA", "TreeMisprintB", "TreeMisprintC", "TreeFarTall", "TreeFarWide", "GrassA", "GrassB")
HELD = ("MarksmanRifle",)  # pieces the game loads from Assets/Models, and not from Assets/Sites
PARTS = ("Capital", "River")  # pieces that are built into another one or only shown, and that the game does not load
WAITING = ()  # pieces that are made before anything in the game draws them
SITES = ("Relay", "Depot", "Outpost")
SHOWN = "Reference buildings"  # the collection that shows the buildings in the landscape
LEFT_OUT = ("Guide", "Reference", SHOWN)  # collections that are never exported
SUNK_METERS = 0.5
FLOATS_TOLERANCE = 0.05
BUMP_METERS = 0.10
MOST_VERTICES = 65535
STEP_METERS = 0.002
BASE_METERS = -10.0


class ArtFault(Exception):
    """Something that keeps a file from being written."""


def art_folder():
    """Design/Art of the repository the open file is saved in, or else of the one this script lies in."""
    places = [Path(bpy.data.filepath)] if bpy.data.filepath else []
    places.append(Path(__file__).resolve() if "__file__" in globals() else Path())
    for place in places:
        for folder in place.parents:
            for art in (folder, folder / "Design" / "Art"):
                if (art / "Landscape" / "tools" / "pieces.py").exists():
                    return art
    raise ArtFault("Save this file somewhere under Design/Art first, so that the sizes and the exporter can be found.")


def assets_folder(kind):
    """The folder the game loads one kind of file from."""
    return art_folder().parents[1] / "VectorDawn" / "Assets" / kind


def put_in_assets(kind, files):
    """Give the game the files, by name. The remarks name the ones that its project does not list yet."""
    folder = assets_folder(kind)
    folder.mkdir(parents=True, exist_ok=True)
    for name, content in files.items():
        (folder / name).write_bytes(content)
    project = folder.parents[1] / "VectorDawn.vcxproj"
    listed = project.read_text(encoding="utf-8-sig") if project.exists() else ""
    return [f"new in the game: add Assets/{kind}/{name} to VectorDawn.vcxproj as deployed content" for name in files
            if f'"Assets\\{kind}\\{name}"' not in listed]


def repository_module(*parts):
    """Load a script of the repository afresh, so that a changed size counts at once."""
    path = art_folder().joinpath(*parts)
    spec = importlib.util.spec_from_file_location(f"vectordawn_{path.stem}", path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def pieces_module():
    return repository_module("Landscape", "tools", "pieces.py")


# ---- colors and materials


def linear(channel):
    return channel / 12.92 if channel <= 0.04045 else ((channel + 0.055) / 1.055) ** 2.4


def encoded(channel):
    channel = min(max(channel, 0.0), 1.0)
    return channel * 12.92 if channel <= 0.0031308 else 1.055 * channel ** (1 / 2.4) - 0.055


def hex_linear(text):
    return tuple(linear(int(text[n:n + 2], 16) / 255) for n in (1, 3, 5))


def shader_of(material):
    if material is None or material.node_tree is None:
        return None
    return next((node for node in material.node_tree.nodes if node.type == "BSDF_PRINCIPLED"), None)


def make_materials(table):
    """Make the materials that are missing. One that is there is left as it is."""
    for name, (base, emission, _, _) in table.items():
        if name in bpy.data.materials:
            continue
        material = bpy.data.materials.new(name)
        if material.node_tree is None:
            material.use_nodes = True
        material.use_fake_user = True
        color = (*hex_linear(base), 1.0)
        material.diffuse_color = color if emission is None else (*hex_linear(emission), 1.0)
        shader = shader_of(material)
        shader.inputs["Base Color"].default_value = color
        shader.inputs["Roughness"].default_value = 0.6
        if emission is not None:
            shader.inputs["Emission Color"].default_value = (*hex_linear(emission), 1.0)
            shader.inputs["Emission Strength"].default_value = 1.0


def file_material(material, table):
    """A material as cmo_io writes it: name, diffuse, emissive, specular and power, in sRGB."""
    shader = shader_of(material)
    if shader is None:
        base, glow = tuple(material.diffuse_color[:3]), (0.0, 0.0, 0.0)
    else:
        base = tuple(shader.inputs["Base Color"].default_value[:3])
        strength = shader.inputs["Emission Strength"].default_value
        glow = tuple(channel * strength for channel in shader.inputs["Emission Color"].default_value[:3])
    _, _, specular, power = table.get(material.name, (None, None, 0.1, 16.0))
    return material.name, tuple(map(encoded, base)), tuple(map(encoded, glow)), (specular,) * 3, power


# ---- setting up a piece


def collection(name):
    found = bpy.data.collections.get(name)
    if found is None:
        found = bpy.data.collections.new(name)
    if name not in bpy.context.scene.collection.children:
        bpy.context.scene.collection.children.link(found)
    return found


def clear(target):
    for thing in list(target.objects):
        bpy.data.objects.remove(thing, do_unlink=True)


def guide_mesh(name, corners, faces, target, solid=False):
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(corners, [], faces)
    thing = bpy.data.objects.new(name, mesh)
    target.objects.link(thing)
    thing.hide_select = True
    thing.hide_render = True
    if not solid:
        thing.display_type = "WIRE"
        thing.show_in_front = True
    return thing


def block_corners(low, high):
    return [(x, y, z) for z in (low[2], high[2]) for x, y in ((low[0], low[1]), (high[0], low[1]), (high[0], high[1]), (low[0], high[1]))]


BLOCK_FACES = [(3, 2, 1, 0), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]


def soldier_guide(target, x):
    """The soldier beside the piece, for scale, facing the same way."""
    path = art_folder() / "Model" / "soldier.cmo"
    if not path.exists():
        return
    model = repository_module("Model", "tools", "cmo_io.py").read_cmo(str(path))[0]
    points = model["vbs"][0]["p"]
    corners = np.stack([points[:, 0], -points[:, 2], points[:, 1]], axis=1)
    faces = model["ibs"][0].reshape(-1, 3)
    thing = guide_mesh("Guide soldier", corners.tolist(), faces.tolist(), target, solid=True)
    thing.location.x = x


def set_up_piece(name):
    """Materials, wire blocks for the solid size, an arrow for the front, and the soldier. The model is not touched."""
    pieces = pieces_module()
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 1.0
    make_materials(pieces.MATERIALS)
    collection(name)
    guide = collection("Guide")
    clear(guide)
    solids = pieces.solids(name)
    for number, (width, depth, bottom, top, x, y) in enumerate(solids):
        low = (x - width / 2, y - depth / 2, bottom)
        guide_mesh(f"Guide solid {number + 1}", block_corners(low, (x + width / 2, y + depth / 2, top)), BLOCK_FACES, guide)
    if solids:
        width, depth, _ = pieces.PIECES[name]
        front, side = -depth / 2, width / 2
        if name not in ("Terminal",):
            guide_mesh("Guide below ground", block_corners((-side, front, -SUNK_METERS), (side, -front, 0.0)), BLOCK_FACES, guide)
    else:
        low, high = pieces.SPACES[name]
        guide_mesh("Guide space", block_corners(low, high), BLOCK_FACES, guide)
        front, side = low[1], high[0]
    size = min(max(-front * 0.25, 0.1), 2.0)
    guide_mesh("Guide front", [(-size / 2, front - size * 0.5, 0), (size / 2, front - size * 0.5, 0), (0, front - size * 1.5, 0)], [(0, 1, 2)], guide)
    if name not in ("FarLand", "River", "FallRock", "MarksmanRifle", "Emblem", "EmblemBroken", "JumpField", "GeneratorCore", "SignOrders", "SignMarket", "SignWorks"):
        soldier_guide(guide, side + 1.0)
    scene["vectordawn_piece"] = name


# ---- exporting a piece


def model_objects():
    """Every visible mesh that is not in a collection that is left out."""
    hidden = {thing.name for name in LEFT_OUT if name in bpy.data.collections for thing in bpy.data.collections[name].all_objects}
    return [thing for thing in bpy.context.scene.objects
            if thing.type == "MESH" and thing.name not in hidden and not thing.hide_get() and not thing.hide_viewport]


def gather(things, table):
    """All meshes as one: triangles sorted by material, in the file's axes, with a corner shared where nothing differs."""
    graph = bpy.context.evaluated_depsgraph_get()
    positions, normals, owners, materials = [], [], [], []
    for thing in things:
        posed = thing.evaluated_get(graph)
        mesh = posed.to_mesh()
        try:
            mesh.calc_loop_triangles()
            count = len(mesh.loop_triangles)
            if count == 0:
                continue
            corners = np.empty(count * 3, np.int32)
            mesh.loop_triangles.foreach_get("loops", corners)
            slots = np.empty(count, np.int32)
            mesh.loop_triangles.foreach_get("material_index", slots)
            loops = np.empty(len(mesh.loops), np.int32)
            mesh.loops.foreach_get("vertex_index", loops)
            points = np.empty(len(mesh.vertices) * 3, np.float32)
            mesh.vertices.foreach_get("co", points)
            sides = np.empty(len(mesh.loops) * 3, np.float32)
            mesh.corner_normals.foreach_get("vector", sides)
            names = [slot.material for slot in thing.material_slots]
            place = np.array(thing.matrix_world, np.float64)
        finally:
            posed.to_mesh_clear()
        if any(slot >= len(names) or names[slot] is None for slot in set(slots.tolist())):
            raise ArtFault(f'"{thing.name}" has faces without a material.')
        turn = place[:3, :3]
        if abs(np.linalg.det(turn)) < 1e-12:
            raise ArtFault(f'"{thing.name}" is scaled to nothing.')
        point = points.reshape(-1, 3)[loops[corners]] @ turn.T + place[:3, 3]
        side = sides.reshape(-1, 3)[corners] @ np.linalg.inv(turn)
        if np.linalg.det(turn) < 0:  # a mirrored object has its triangles inside out
            order = np.arange(count * 3).reshape(-1, 3)[:, ::-1].ravel()
            point, side = point[order], side[order]
        for slot in names:
            if slot is not None and slot not in materials:
                materials.append(slot)
        positions.append(point)
        normals.append(side / np.maximum(np.linalg.norm(side, axis=1, keepdims=True), 1e-12))
        owners.append(np.array([materials.index(names[slot]) for slot in slots]))
    if not positions:
        raise ArtFault("There is no mesh to export. The model must be visible and not in the Guide or Reference collection.")
    position, normal, owner = np.concatenate(positions), np.concatenate(normals), np.concatenate(owners)
    triangles = position.reshape(-1, 3, 3)
    # A cut can leave triangles that are a line or a point. They show nothing and face nowhere, so they are left out.
    across = np.linalg.norm(np.cross(triangles[:, 1] - triangles[:, 0], triangles[:, 2] - triangles[:, 0]), axis=1)
    longest = np.linalg.norm(triangles - np.roll(triangles, 1, axis=1), axis=2).max(axis=1)
    kept = across > 1e-5 * longest  # thinner than a hundredth of a millimeter
    triangles, owner = triangles[kept], owner[kept]
    position, normal = triangles.reshape(-1, 3), normal.reshape(-1, 3, 3)[kept].reshape(-1, 3)

    order = np.argsort(owner, kind="stable")
    used = sorted(set(owner.tolist()))
    corner = (order[:, None] * 3 + np.arange(3)).ravel()
    # Blender's front, -Y, becomes the file's +Z, and up becomes +Y.
    turned = lambda v: np.stack([v[:, 0], v[:, 2], -v[:, 1]], axis=1)
    vertex = np.concatenate([turned(position[corner]), turned(normal[corner])], axis=1)
    key = np.concatenate([np.round(vertex[:, :3] * 1e4), np.round(vertex[:, 3:] * 1e3), np.repeat(owner[order], 3)[:, None]], axis=1)
    _, first, index = np.unique(key.astype(np.int64), axis=0, return_index=True, return_inverse=True)
    vertex, index = vertex[first], index.ravel()
    if len(vertex) > MOST_VERTICES:
        raise ArtFault(f"{len(vertex)} vertices, and a file holds {MOST_VERTICES}. A flat triangle has three of its own.")
    side = vertex[:, 3:]
    helper = np.where(np.abs(side[:, 1:2]) < 0.9, [[0.0, 1.0, 0.0]], [[1.0, 0.0, 0.0]])
    tangent = np.cross(helper, side)
    parts, start = [], 0
    for number, material in enumerate(used):
        size = int(np.count_nonzero(owner == material))
        parts.append((number, start * 3, size))
        start += size
    mesh = SimpleNamespace(materials=[file_material(materials[n], table) for n in used], subs=parts, idx=index, pos=vertex[:, :3], nor=side,
                           tan=tangent / np.linalg.norm(tangent, axis=1, keepdims=True), uv=np.zeros((len(vertex), 2)))
    return mesh, triangles


def section(triangles, height, left=-math.inf, right=math.inf):
    """How far the model reaches at one height, between two X: lowest X, lowest Y, highest X, highest Y. None where there is nothing."""
    points = []
    for a, b in ((0, 1), (1, 2), (2, 0)):
        p, q = triangles[:, a], triangles[:, b]
        across = (p[:, 2] - height) * (q[:, 2] - height) < 0
        p, q = p[across], q[across]
        along = ((height - p[:, 2]) / (q[:, 2] - p[:, 2]))[:, None]
        points.append((p + (q - p) * along)[:, :2])
    points = np.concatenate(points)
    points = points[(points[:, 0] > left) & (points[:, 0] < right)]
    return None if len(points) == 0 else (*points.min(0), *points.max(0))


def between(solids, height, x, width):
    """The X that belong to one solid: to halfway the gap where another one stands beside it at that height."""
    beside = [(other_x - other / 2, other_x + other / 2) for other, _, bottom, top, other_x, _ in solids if bottom < height < top]
    left = [high for _, high in beside if high <= x - width / 2 + 0.001]
    right = [low for low, _ in beside if low >= x + width / 2 - 0.001]
    return ((max(left) + x - width / 2) / 2 - 0.01 if left else -math.inf, (min(right) + x + width / 2) / 2 + 0.01 if right else math.inf)


def inside_out(mesh):
    """Triangles that wind against their normal. Blender makes one now and then when it splits a face with many corners."""
    corners = mesh.idx.reshape(-1, 3)
    points = mesh.pos[corners]
    across = np.cross(points[:, 1] - points[:, 0], points[:, 2] - points[:, 0])
    longest = np.linalg.norm(points - np.roll(points, 1, axis=1), axis=2).max(axis=1)
    thick = np.linalg.norm(across, axis=1) > 0.001 * longest  # a sliver of less than a millimeter is not seen
    wrong = points[thick & ((across * mesh.nor[corners].sum(axis=1)).sum(axis=1) < 0)]
    if len(wrong) == 0:
        return []
    x, y, z = wrong[0].mean(axis=0)
    return [f"{len(wrong)} triangles face inward, one near ({x:.2f}, {-z:.2f}, {y:.2f}). Split the large face there by hand"]


def remarks(name, triangles, mesh, pieces):
    """Where the model is not what the brief asks for. None of it keeps the file from being written."""
    found = []
    low, high = triangles.reshape(-1, 3).min(0), triangles.reshape(-1, 3).max(0)
    if len(triangles) > pieces.TRIANGLES[name]:
        found.append(f"{len(triangles)} triangles, and the brief allows {pieces.TRIANGLES[name]}")
    unknown = [entry[0] for entry in mesh.materials if entry[0] not in pieces.MATERIALS]
    if unknown:
        found.append(f"materials the brief does not know: {', '.join(unknown)}")
    if len(mesh.materials) > pieces.MOST_MATERIALS[name]:
        found.append(f"{len(mesh.materials)} materials, and the style guide allows {pieces.MOST_MATERIALS[name]}")
    found += inside_out(mesh)
    solids = pieces.solids(name)
    if not solids:
        least, most = pieces.SPACES[name]
        for axis, letter in enumerate("XYZ"):
            if low[axis] < least[axis] - 0.01 or high[axis] > most[axis] + 0.01:
                found.append(f"reaches from {low[axis]:.2f} to {high[axis]:.2f} m in {letter}, and may from {least[axis]:g} to {most[axis]:g}")
        return found
    for width, depth, bottom, top, x, y in solids:
        lean = bottom > 0
        short, out = {}, {}  # for each side, the worst place: how far off, and at what height
        for part in (0.15, 0.5, 0.85) if not lean else (0.5,):
            height = bottom + (top - bottom) * part + 0.0013
            reach = section(triangles, height, *between(solids, height, x, width))
            if reach is None:
                found.append(f"nothing at {height:.1f} m high, where the solid is {width:g} x {depth:g} m")
                continue
            wanted = (x - width / 2, y - depth / 2, x + width / 2, y + depth / 2)
            slack_in, slack_out = (0.3, 0.3) if lean else (FLOATS_TOLERANCE, BUMP_METERS)
            for side, is_, want, sign in zip(("left", "front", "right", "back"), reach, wanted, (-1, -1, 1, 1)):
                over = (is_ - want) * sign
                if name == "Fabricator" and bottom > 4.0 and side == "left":
                    continue
                if over < -slack_in - 0.001:
                    short[side] = max(short.get(side, (0.0, 0.0)), (-over, height))
                elif over > slack_out + 0.001:
                    out[side] = max(out.get(side, (0.0, 0.0)), (over, height))
        found += [f"{side} side stops {off:.2f} m short of the solid size, at {height:.1f} m high" for side, (off, height) in short.items()]
        found += [f"{side} side sticks out {off:.2f} m, at {height:.1f} m high" for side, (off, height) in out.items()]
    top = solids[-1][3]
    highest = pieces.HIGHEST.get(name, top)
    if high[2] > highest + 0.02:
        found.append(f"is {high[2]:.2f} m high, and may be {highest:g}")
    elif high[2] < top - 0.02:
        found.append(f"is {high[2]:.2f} m high, and the solid goes to {top:g}")
    if name != "Terminal" and low[2] > -SUNK_METERS + 0.02:
        found.append(f"starts at {low[2]:.2f} m, and has to go down to {-SUNK_METERS:g} so that it does not float on a slope")
    return found


def piece_name():
    name = bpy.context.scene.get("vectordawn_piece") or Path(bpy.data.filepath).stem
    if name not in PIECE_NAMES:
        raise ArtFault("This file is no piece yet. Choose one and press Set up piece.")
    return name


def export_piece(path=None):
    """Write the model beside its .blend and into the game's Assets, or only to the path if there is one.

    Gives the path, the number of triangles, and the remarks.
    """
    if bpy.context.mode != "OBJECT":
        bpy.ops.object.mode_set(mode="OBJECT")
    name, pieces = piece_name(), pieces_module()
    for_game = path is None
    if for_game:
        if not bpy.data.filepath:
            raise ArtFault("Save the file first. The model is written beside it.")
        path = Path(bpy.data.filepath).with_name(f"{name}.cmo")
    mesh, triangles = gather(model_objects(), pieces.MATERIALS)
    mesh.name = name
    repository_module("Model", "tools", "cmo_io.py").write_cmo(str(path), mesh)
    found = remarks(name, triangles, mesh, pieces)
    if for_game and name not in PARTS + WAITING:
        found += put_in_assets("Models" if name in HELD else "Sites", {path.name: path.read_bytes()})
    return Path(path), len(triangles), found


# ---- the ground


def read_ground(land):
    """The heights of the object Ground, as rows along +Y of samples along +X."""
    ground = bpy.data.objects.get("Ground")
    if ground is None or ground.type != "MESH":
        raise ArtFault('There is no mesh called "Ground".')
    count = land.CELLS + 1
    mesh = ground.data
    if len(mesh.vertices) != count * count:
        raise ArtFault(f"The ground has {len(mesh.vertices)} vertices and needs {count * count}. Remesh and dynamic topology add or remove some.")
    points = np.empty(len(mesh.vertices) * 3, np.float32)
    mesh.vertices.foreach_get("co", points)
    place = np.array(ground.matrix_world)
    points = points.reshape(-1, 3).astype(np.float64) @ place[:3, :3].T + place[:3, 3]
    column, row = (points[:, 0] + land.HALF) / land.SPACING, (points[:, 1] + land.HALF) / land.SPACING
    i, j = np.rint(column).astype(int), np.rint(row).astype(int)
    off = np.hypot(column - i, row - j) * land.SPACING
    if off.max() > 0.01:
        worst = points[int(off.argmax())]
        raise ArtFault(f"{int((off > 0.01).sum())} vertices moved sideways, the worst {off.max():.2f} m near ({worst[0]:.0f}, {worst[1]:.0f}). "
                       "Press Straighten ground.")
    if i.min() < 0 or j.min() < 0 or i.max() >= count or j.max() >= count or len(np.unique(j * count + i)) != count * count:
        raise ArtFault("The ground's vertices are not one for each point of the grid.")
    heights = np.empty((count, count))
    heights[j, i] = points[:, 2]
    return heights


def straighten_ground():
    """Put every vertex back over its own point of the grid, at the height it has. The mesh keeps the order it was made in."""
    land = repository_module("Landscape", "tools", "landform.py")
    ground, count = bpy.data.objects.get("Ground"), land.CELLS + 1
    if ground is None or len(ground.data.vertices) != count * count:
        raise ArtFault("Only a ground with all its vertices can be straightened.")
    points = np.empty(count * count * 3, np.float32)
    ground.data.vertices.foreach_get("co", points)
    points = points.reshape(count, count, 3)
    axis = np.linspace(-land.HALF, land.HALF, count)
    moved = int((np.hypot(points[..., 0] - axis[None, :], points[..., 1] - axis[:, None]) > 0.001).sum())
    points[..., 0], points[..., 1] = axis[None, :], axis[:, None]
    ground.data.vertices.foreach_set("co", points.ravel())
    ground.data.update()
    return moved


def markers():
    """Every marker by its name: X, Y, and the quarter turns of its front, from north to the right."""
    found = {}
    for thing in bpy.context.scene.objects:
        if thing.type != "EMPTY" or thing.name.split(".")[0] not in ("Hub", "Pad", "Nest", "Fabricator", "Printer", "Feed", "Station", "Generator", "Gate"):
            continue
        place = thing.matrix_world
        front = place.to_3x3() @ Matrix.Identity(3).col[1] * -1
        angle = math.degrees(math.atan2(front.x, front.y))
        found[thing.name] = (place.translation.x, place.translation.y, round(angle / 90) % 4, abs(angle / 90 - round(angle / 90)) * 90)
    return found


def ground_remarks(heights, places, land):
    found = []
    open_corners = land.walkable(heights)

    def level(x, y):
        return float(land.surface(np.array([x]), np.array([y]), heights)[0][0])

    wanted = ["Hub"] + [f"Pad.{n:03}" for n in range(1, land.PAD_COUNT + 1)] + [f"Fabricator.{n:03}" for n in range(1, land.FABRICATOR_COUNT + 1)]
    found += [f"the marker {name} is missing" for name in wanted if name not in places]
    # What stands on the land around the heights is levelled by build_landscape.py, and is not to be judged by these.
    places = {name: place for name, place in places.items() if land.on_heights(*place[:2])}
    axis = np.linspace(-land.HALF, land.HALF, land.CELLS + 1)
    x, y = np.meshgrid(axis, axis)
    for name, (px, py, _, crooked) in sorted(places.items()):
        kind = name.split(".")[0]
        radius, allowed = {"Hub": (34.0, 0.05), "Pad": (22.0, 0.10), "Fabricator": (6.0, 0.25)}[kind]
        near = heights[np.hypot(x - px, y - py) <= radius]
        if len(near) == 0:
            found.append(f"{name} is not on the land")
            continue
        uneven = float(np.abs(near - np.median(near)).max())
        if uneven > allowed:
            found.append(f"{name} is uneven by {uneven:.2f} m within {radius:g} m, and {allowed:g} is allowed")
        if crooked > 1:
            found.append(f"{name} is not turned by whole quarter turns")
    if "Hub" in places:
        hub = places["Hub"]
        far = land.walk_meters(open_corners, hub[:2])
        for name, (px, py, _, _) in sorted(places.items()):
            if name != "Hub" and not np.isfinite(far[land.corner(px, py)]):
                found.append(f"{name} cannot be reached on foot from the hub")
    pads = [(name, place) for name, place in sorted(places.items()) if name.startswith("Pad")]
    for n, (name, a) in enumerate(pads):
        for other, b in pads[:n]:
            if math.hypot(a[0] - b[0], a[1] - b[1]) < 110:
                found.append(f"{other} and {name} are closer than 110 m")
        for other, b in sorted(places.items()):
            if other.startswith("Fabricator") and math.hypot(a[0] - b[0], a[1] - b[1]) < 60:
                found.append(f"{other} is closer than 60 m to {name}")
    if "Hub" in places:
        eye = (hub[0], level(*hub[:2]) + 1.7, hub[1])
        seen = [name for name, (px, py, _, _) in pads if land.sees(eye, (px, level(px, py) + land.TOWER_METERS, py), heights)]
        found.append(f"for information: {len(seen)} of {len(pads)} towers would be seen from the hub")
    return found


def export_ground(folder=None):
    """Write Landscape.ground and Landscape.places into the game's Assets, or into the folder if there is one."""
    if bpy.context.mode != "OBJECT":
        bpy.ops.object.mode_set(mode="OBJECT")
    land = repository_module("Landscape", "tools", "landform.py")
    heights, places = read_ground(land), markers()
    steps = np.rint((heights - BASE_METERS) / STEP_METERS)
    if steps.min() < 0 or steps.max() > 65535:
        raise ArtFault(f"Heights go from {heights.min():.1f} to {heights.max():.1f} m, and have to stay between -10 and 120.")
    header = struct.pack("<4sIII5f", b"VDGR", 1, heights.shape[1], heights.shape[0], land.SPACING, -land.HALF, -land.HALF, BASE_METERS, STEP_METERS)
    lines = [f"{name} {x:.2f} {y:.2f} {turns}" for name, (x, y, turns, _) in sorted(places.items())]
    files = {"Landscape.ground": header + steps.astype("<u2").tobytes(), "Landscape.places": ("\n".join(lines) + "\n").encode("ascii")}
    found = ground_remarks(steps * STEP_METERS + BASE_METERS, places, land)
    if folder is None:
        folder = assets_folder("Landscape")
        found += put_in_assets("Landscape", files)
    else:
        for name, content in files.items():
            (Path(folder) / name).write_bytes(content)
    return Path(folder) / "Landscape.ground", heights.size, found


# ---- the buildings in the landscape


def shown_mesh(name, table):
    """A piece as the game has it, from its .cmo. Every building of one kind shares the mesh."""
    path = next((folder / f"{name}.cmo" for folder in (art_folder() / "Site", art_folder() / "Hub") if (folder / f"{name}.cmo").exists()), None)
    if path is None:
        return None
    model = repository_module("Model", "tools", "cmo_io.py").read_cmo(str(path))[0]
    make_materials({entry["name"]: table[entry["name"]] for entry in model["materials"] if entry["name"] in table})
    points = model["vbs"][0]["p"]
    corners = np.stack([points[:, 0], -points[:, 2], points[:, 1]], axis=1)
    mesh = bpy.data.meshes.new(f"Shown {name}")
    faces = model["ibs"][0].reshape(-1, 3)
    mesh.from_pydata(corners.tolist(), [], faces.tolist())
    slots = np.zeros(len(faces), np.int32)
    for entry in model["materials"]:
        mesh.materials.append(bpy.data.materials.get(entry["name"]) or bpy.data.materials.new(entry["name"]))
    for material, _, _, start, count in model["submeshes"]:
        slots[start // 3:start // 3 + count] = material
    mesh.polygons.foreach_set("material_index", slots)
    mesh.shade_flat()
    return mesh


def hide_buildings():
    found = bpy.data.collections.get(SHOWN)
    if found is not None:
        clear(found)
        bpy.data.collections.remove(found)
    for mesh in [mesh for mesh in bpy.data.meshes if mesh.name.startswith("Shown ") and mesh.users == 0]:
        bpy.data.meshes.remove(mesh)


def show_buildings(choice="Mixed"):
    """Stand the buildings on the markers, to sculpt around. They follow a marker that is moved, and are never exported.

    The markers are first put on the ground again, because sculpting leaves them where they were.
    """
    land, pieces = repository_module("Landscape", "tools", "landform.py"), pieces_module()
    heights = read_ground(land)
    hide_buildings()
    target = collection(SHOWN)
    meshes, missing = {}, set()

    def stand(name, marker, x=0.0, y=0.0, turns=0):
        if name not in meshes:
            meshes[name] = shown_mesh(name, pieces.MATERIALS)
        if meshes[name] is None:
            missing.add(name)
            return
        thing = bpy.data.objects.new(f"Shown {name}", meshes[name])
        thing.parent = marker
        # A marker without quarter turns stands half a turn round, so that its -Y looks north. A layout has north along +Y.
        thing.location = (-x, -y, 0.0)
        thing.rotation_euler.z = -turns * math.pi / 2
        thing.hide_select = True
        target.objects.link(thing)

    pads = 0
    for marker in sorted((thing for thing in bpy.context.scene.objects if thing.type == "EMPTY"), key=lambda thing: thing.name):
        kind = marker.name.split(".")[0]
        if not land.on_heights(*marker.location.xy):
            continue
        if kind not in ("Hub", "Pad", "Fabricator"):
            continue
        marker.location.z = float(land.surface(np.array([marker.location.x]), np.array([marker.location.y]), heights)[0][0])
        if kind == "Fabricator":
            stand("Fabricator", marker)
        elif kind == "Hub":
            stand("Plaza", marker)
            for placement in pieces.HUB:
                stand(placement[0], marker, *placement[1:])
            for lamp in pieces.HUB_LAMPS:
                stand("Lamp", marker, *lamp)
        else:
            placements, case = pieces.KITS[SITES[pads % len(SITES)] if choice == "Mixed" else choice]
            pads += 1
            for placement in placements:
                stand(placement[0], marker, *placement[1:])
            stand("Case", marker, *case)
    bpy.context.view_layer.update()
    return len(target.objects), sorted(missing)


# ---- the panel


def report(operator, action):
    try:
        path, count, found = action()
    except ArtFault as fault:
        operator.report({"ERROR"}, str(fault))
        return {"CANCELLED"}
    print(f"wrote {path}: {count}")
    for line in found:
        print(f"  {line}")
    bpy.context.window_manager["vectordawn_remarks"] = "\n".join([f"Wrote {path.name}", *(found or ["Everything is as the brief asks"])])
    operator.report({"INFO"}, f"Wrote {path.name}. {len(found)} remarks, in the panel.")
    return {"FINISHED"}


class SetUpPiece(bpy.types.Operator):
    bl_idname = "vectordawn.set_up_piece"
    bl_label = "Set up piece"
    bl_description = "Make the materials, the size guides and the soldier for scale. Your model is not touched"
    bl_options = {"REGISTER", "UNDO"}

    def execute(self, context):
        try:
            set_up_piece(context.scene.vectordawn_choice)
        except ArtFault as fault:
            self.report({"ERROR"}, str(fault))
            return {"CANCELLED"}
        return {"FINISHED"}


class ExportPiece(bpy.types.Operator):
    bl_idname = "vectordawn.export_piece"
    bl_label = "Check and export piece"
    bl_description = "Write the model as a .cmo beside this file and into the game's Assets, and say where it differs from the brief"

    def execute(self, _context):
        return report(self, export_piece)


class StraightenGround(bpy.types.Operator):
    bl_idname = "vectordawn.straighten_ground"
    bl_label = "Straighten ground"
    bl_description = "Put vertices that moved sideways back over their point of the grid"
    bl_options = {"REGISTER", "UNDO"}

    def execute(self, _context):
        try:
            moved = straighten_ground()
        except ArtFault as fault:
            self.report({"ERROR"}, str(fault))
            return {"CANCELLED"}
        self.report({"INFO"}, f"{moved} vertices put back")
        return {"FINISHED"}


class ExportGround(bpy.types.Operator):
    bl_idname = "vectordawn.export_ground"
    bl_label = "Check and export ground"
    bl_description = "Write the heights and the markers into the game's Assets, and check that every pad can be reached"

    def execute(self, _context):
        return report(self, export_ground)


class ShowBuildings(bpy.types.Operator):
    bl_idname = "vectordawn.show_buildings"
    bl_label = "Show buildings"
    bl_description = "Stand the hub, a site on every pad and the fabricators on the ground, to sculpt around. They are not exported"
    bl_options = {"REGISTER", "UNDO"}

    def execute(self, context):
        try:
            count, missing = show_buildings(context.scene.vectordawn_site)
        except ArtFault as fault:
            self.report({"ERROR"}, str(fault))
            return {"CANCELLED"}
        self.report({"INFO"}, f"{count} pieces shown" + (f", without {', '.join(missing)}: no .cmo" if missing else ""))
        return {"FINISHED"}


class HideBuildings(bpy.types.Operator):
    bl_idname = "vectordawn.hide_buildings"
    bl_label = "Hide buildings"
    bl_description = "Take the shown buildings away again"
    bl_options = {"REGISTER", "UNDO"}

    def execute(self, _context):
        hide_buildings()
        return {"FINISHED"}


class ArtPanel(bpy.types.Panel):
    bl_idname = "VIEW3D_PT_vectordawn"
    bl_label = "Vector:Dawn"
    bl_space_type = "VIEW_3D"
    bl_region_type = "UI"
    bl_category = "Vector:Dawn"

    def draw(self, context):
        layout = self.layout
        if "Ground" in bpy.data.objects:
            layout.operator(StraightenGround.bl_idname)
            layout.operator(ExportGround.bl_idname)
            layout.prop(context.scene, "vectordawn_site", text="Sites")
            layout.operator(ShowBuildings.bl_idname)
            layout.operator(HideBuildings.bl_idname)
        else:
            layout.prop(context.scene, "vectordawn_choice", text="")
            layout.operator(SetUpPiece.bl_idname)
            layout.operator(ExportPiece.bl_idname)
        for line in str(context.window_manager.get("vectordawn_remarks", "")).splitlines():
            for start in range(0, len(line), 44):
                layout.label(text=line[start:start + 44])


CLASSES = (SetUpPiece, ExportPiece, StraightenGround, ExportGround, ShowBuildings, HideBuildings, ArtPanel)


def register():
    for kind in CLASSES:
        bpy.utils.register_class(kind)
    bpy.types.Scene.vectordawn_choice = bpy.props.EnumProperty(name="Piece", items=[(name, name, "") for name in PIECE_NAMES])
    bpy.types.Scene.vectordawn_site = bpy.props.EnumProperty(name="Sites", items=[(name, name, "") for name in ("Mixed", *SITES)])


def unregister():
    del bpy.types.Scene.vectordawn_choice
    del bpy.types.Scene.vectordawn_site
    for kind in reversed(CLASSES):
        bpy.utils.unregister_class(kind)


def run(words):
    action = {"export": export_piece, "ground": export_ground}.get(words[0] if words else "")
    if action is None:
        raise SystemExit("say what to do: export or ground")
    try:
        path, count, found = action()
    except ArtFault as fault:
        raise SystemExit(f"not written: {fault}") from fault
    print(f"wrote {path}: {count} {'triangles' if words[0] == 'export' else 'heights'}")
    print("\n".join(f"  {line}" for line in found) or "  everything is as the brief asks")


if __name__ == "__main__":
    if "--" in sys.argv:
        run(sys.argv[sys.argv.index("--") + 1:])
    else:
        register()
