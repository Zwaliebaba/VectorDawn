"""Builds the land from the lines in Layout.blend: the ground that is walked on, and the far land that is only looked at.

    blender -b --factory-startup --python build_landscape.py

Move a line in Layout.blend, save, and run this again. It writes Landscape.blend and FarLand.blend, and the files the game
loads. What was sculpted in Landscape.blend since the last run is kept: the script remembers the heights it made, takes the
difference as the correction, and puts that on the new heights.

It also runs without Blender's own program, in a Python that has the bpy package. In here X is east, Z is north and Y is up,
as in the game.
"""

import math
import sys
import zlib
from dataclasses import dataclass
from importlib.util import module_from_spec, spec_from_file_location
from pathlib import Path

import bpy
import numpy as np
from mathutils.bvhtree import BVHTree
from mathutils.geometry import delaunay_2d_cdt

sys.dont_write_bytecode = True
ART = Path(__file__).resolve().parent.parent
LAYOUT, LANDSCAPE, FAR_LAND = ART / "Landscape" / "Layout.blend", ART / "Landscape" / "Landscape.blend", ART / "Site" / "FarLand.blend"


def load(path):
    spec = spec_from_file_location(path.stem, path)
    module = module_from_spec(spec)
    sys.modules[path.stem] = module
    spec.loader.exec_module(module)
    return module


addon = load(ART / "Blender" / "vectordawn.py")
land = load(ART / "Landscape" / "tools" / "landform.py")
smooth, line_distance, HALF = land.smooth, land.line_distance, land.HALF

BUILT = "built"  # the attribute of the ground that remembers the heights this script made
FACET_METERS = 11.0  # how large the facets of the walked ground are
FLANK_DEGREES = 57.0  # the sides of a ridge
PAVED_METERS = 5.0  # half the width of the level part of a path
FOOT_OF_BANK = 244.0  # a line of the grid, so that the whole bank rises between two lines and is steep everywhere
WEST_BANK, OTHER_BANK = 2.6, 5.4  # low in the west, because the sea lies below eye level
SEA_LEVEL = -24.0
SEA_REACH = 6000.0
FAR_REACH = 2700.0
RINGS = ((268, 480, 20.0), (480, 1100, 44.0), (1100, FAR_REACH, 82.0))  # from, to, and the size of a facet
CITY_LEVEL, CITY_RADIUS = 34.0, 330.0


@dataclass
class Peak:
    x: float
    z: float
    height: float
    radius: float
    flat_top: float  # how wide the level top is, and 0 for a pointed one
    turn: float  # makes the outline of one peak differ from the next


@dataclass
class Layout:
    ridges: dict  # name to points of x, z and the height of the crest
    paths: list
    coast: np.ndarray
    peaks: list
    pads: dict  # name to x, z, how far it is lifted, and its quarter turns
    fabricators: dict
    hub: tuple
    capital: tuple


def seed_of(name):
    """Every line has its own chance, so that moving one leaves the land around the others as it was."""
    return zlib.crc32(name.encode())


def read_layout(path):
    bpy.ops.wm.open_mainfile(filepath=str(path))

    def lines(collection):
        return {thing.name: np.array([tuple(thing.matrix_world @ point.co.to_3d()) for point in thing.data.splines[0].points])
                for thing in sorted(bpy.data.collections[collection].objects, key=lambda t: t.name)}

    places = {thing.name: thing.matrix_world.translation.copy() for thing in bpy.data.collections["Markers"].objects}
    turns = {name: turn for name, (_, _, turn, _) in addon.markers().items()}
    peaks = []
    for thing in sorted(bpy.data.collections["Peaks"].objects, key=lambda t: t.name):
        x, z, height = thing.matrix_world.translation
        peaks.append(Peak(x, z, height, thing.empty_display_size * thing.matrix_world.to_scale().x, float(thing.get("flat_top_meters", 0.0)),
                          seed_of(thing.name) % 628 / 100))
    kind = lambda word: {name: (*places[name], turns[name]) for name in sorted(places) if name.startswith(word)}
    return Layout(lines("Ridges"), [points[:, :2] for points in lines("Paths").values()], lines("Coast")["Coast"][:, :2], peaks, kind("Pad"),
                  kind("Fabricator"), kind("Hub")["Hub"], tuple(places["Capital"])[:2])


# ---- the shape of the land


def waves(x, z, length, seed, layers=3):
    """Hills without a plan, from about -1 to 1. Used only where nobody walks."""
    dice, total, strength = np.random.default_rng(seed), 0.0, 1.0
    for _ in range(layers):
        for _ in range(3):
            angle, stretch, start = dice.uniform(0, math.tau), dice.uniform(0.8, 1.25), dice.uniform(0, math.tau)
            total = total + strength * np.sin((x * math.cos(angle) + z * math.sin(angle)) * math.tau / length * stretch + start) / 3
        length, strength = length / 2, strength / 2
    return total


def open_ground(x, z):
    """The rolling ground between the ridges. It climbs to the north and sinks toward the sea in the west."""
    rolling = 2.0 * np.sin(x * 0.035) * np.cos(z * 0.028) + 0.9 * np.sin((x + z) * 0.061 + 1.3)
    return rolling + 5.0 * smooth(-150, 200, z) - 7.0 * smooth(-188, -240, x)


def on_land(x, z, coast):
    """Which points lie east of the coast."""
    corners = np.concatenate([coast, [(9000.0, coast[-1, 1] + 1), (9000.0, coast[0, 1] - 1)]])
    inside = np.zeros(np.shape(x), bool)
    for (ax, az), (bx, bz) in zip(corners, np.roll(corners, 1, axis=0)):
        if az != bz:
            inside ^= ((az > z) != (bz > z)) & (x < (bx - ax) * (z - az) / (bz - az) + ax)
    return inside


def far_height(x, z, layout):
    height = np.zeros(np.shape(x))
    for peak in layout.peaks:
        angle, away = np.arctan2(x - peak.x, z - peak.z), np.hypot(x - peak.x, z - peak.z)
        away = away * (1 + 0.16 * np.sin(3 * angle + peak.turn) + 0.09 * np.sin(5 * angle + 2 * peak.turn) + 0.05 * np.sin(9 * angle + peak.turn))
        # A flat top is a peak that would have been higher, cut off where it is as wide as asked.
        kept = np.clip(1 - peak.flat_top / peak.radius, 0.05, 1.0) ** 1.18
        height = np.maximum(height, np.minimum(peak.height, peak.height / kept * np.clip(1 - away / peak.radius, 0, None) ** 1.18))
    out = np.maximum(np.abs(x), np.abs(z))
    height = height + 14 * waves(x, z, 330, 3) * smooth(300, 700, out) - 6 + 16 * smooth(300, 1000, out)
    shore, _ = line_distance(x, z, layout.coast)
    dry = SEA_LEVEL - 3 + (np.maximum(height, SEA_LEVEL + 6) - SEA_LEVEL + 3) * smooth(0, 90, shore)
    return np.where(on_land(x, z, layout.coast), dry, SEA_LEVEL - 1 - 14 * np.clip(shore / 60, 0, 1))


def height_at(x, z, layout):
    """The land without ridges, pads and paths: open ground in the middle, which runs over into the far land."""
    weight = smooth(HALF + 6, 400, np.maximum(np.abs(x), np.abs(z)))
    return open_ground(x, z) * (1 - weight) + far_height(x, z, layout) * weight


def along(points, step):
    """Points on a line at even distances, with whatever columns the line has."""
    run = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(points[:, :2], axis=0).T))])
    at = np.linspace(0, run[-1], max(3, int(run[-1] / step)))
    return np.stack([np.interp(at, run, column) for column in points.T], axis=1)


def ridge_points(name, line):
    """The crest and the foot of a ridge, which become edges of its facets. Gives points of x, z and height."""
    dice, middle = np.random.default_rng(seed_of(name)), along(line, FACET_METERS)
    middle[1:-1, 2] *= dice.uniform(0.88, 1.12, len(middle) - 2)
    forward = np.gradient(middle[:, :2], axis=0)
    forward /= np.linalg.norm(forward, axis=1, keepdims=True)
    across, run = np.stack([-forward[:, 1], forward[:, 0]], axis=1), middle[:, 2:] / math.tan(math.radians(FLANK_DEGREES))
    found = []
    for side in (-1, 1):
        for reach, lift in ((dice.uniform(3, 5.5, (len(middle), 1)), 1.0), (5 + run * dice.uniform(0.9, 1.1, (len(middle), 1)), 0.0)):
            place = middle[:, :2] + side * across * reach
            found.append(np.column_stack([place, open_ground(*place.T) + lift * middle[:, 2]]))
    for end, way in ((0, -1), (-1, 1)):
        place = middle[end:, :2][:1] + way * forward[end] * (middle[end, 2] / math.tan(math.radians(50)) + 3)
        found.append(np.column_stack([place, open_ground(*place.T)]))
    return np.concatenate(found)


def scattered(step, low, high, seed):
    """Points at uneven distances in the square ring between two distances from the middle."""
    count = int(high / step) + 1
    x, z = np.meshgrid(np.arange(-count, count + 1) * step, np.arange(-count, count + 1) * step)
    shift = np.random.default_rng(seed).uniform(-0.38, 0.38, (2, *x.shape)) * step
    x, z = x + shift[0], z + shift[1]
    chosen = (np.maximum(np.abs(x), np.abs(z)) >= low) & (np.maximum(np.abs(x), np.abs(z)) < high)
    return np.stack([x[chosen], z[chosen]], axis=1)


def triangulate(points):
    """Triangles over points of x, z and height. Gives corners as x, z and height, and faces that look up."""
    corners, _, faces, *_ = delaunay_2d_cdt(points[:, :2].tolist(), [], [], 0, 1e-4, True)
    corners = np.array([tuple(corner) for corner in corners])
    if len(corners) != len(points):
        raise SystemExit(f"{len(points) - len(corners)} points of the land lie on top of each other")
    faces = np.array(faces)
    a, b, c = (corners[faces[:, n]] for n in range(3))
    down = (b[:, 0] - a[:, 0]) * (c[:, 1] - a[:, 1]) - (b[:, 1] - a[:, 1]) * (c[:, 0] - a[:, 0]) < 0
    faces[down] = faces[down][:, ::-1]
    return np.column_stack([corners, points[:, 2]]), faces


# ---- the ground that is walked on


def make_heights(layout):
    axis = np.linspace(-HALF, HALF, land.CELLS + 1)
    x, z = np.meshgrid(axis, axis)
    between = scattered(FACET_METERS, 0, HALF + 3 * FACET_METERS, 11)
    between = np.column_stack([between, np.random.default_rng(12).uniform(-0.35, 0.35, len(between))])
    points = [ridge_points(name, line) for name, line in layout.ridges.items()]
    for line in layout.ridges.values():
        foot = line[:, 2].max() / math.tan(math.radians(FLANK_DEGREES)) + 8
        between = between[line_distance(*between[:, :2].T, line[:, :2])[0] > foot]
    points.append(np.column_stack([between[:, :2], height_at(*between[:, :2].T, layout) + between[:, 2]]))
    corners, faces = triangulate(np.concatenate(points))
    tree = BVHTree.FromPolygons(corners.tolist(), faces.tolist())
    height = np.array([tree.ray_cast((px, pz, 1000.0), (0, 0, -1))[0].z for px, pz in zip(x.ravel(), z.ravel())]).reshape(x.shape)

    # Paths, the pads and the places of the fabricators are levelled last. A path climbs evenly between the places it joins.
    level = lambda place: float(open_ground(np.float64(place[0]), np.float64(place[1]))) + place[2]
    key = lambda place: (round(float(place[0])), round(float(place[1])))
    known = {key(place): level(place) for place in (*layout.pads.values(), layout.hub)}
    for number, points in enumerate(layout.paths, 1):
        joins = [n for n, point in enumerate(points) if key(point) in known]
        if not joins:
            raise SystemExit(f"path {number} touches neither the hub nor a pad")
        run = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(points, axis=0).T))])
        stops = np.interp(run, run[joins], [known[key(points[n])] for n in joins])
        away, part = line_distance(x, z, points)
        weight = 1 - smooth(PAVED_METERS, PAVED_METERS + 9, away)
        height = height * (1 - weight) + np.interp(part, np.arange(len(points)), stops) * weight
    for place, radius in ((layout.hub, land.HUB_RADIUS), *((pad, land.PAD_RADIUS) for pad in layout.pads.values())):
        weight = 1 - smooth(radius, radius + 16, np.hypot(x - place[0], z - place[1]))
        height = height * (1 - weight) + level(place) * weight
    for px, pz, *_ in layout.fabricators.values():
        weight = 1 - smooth(land.FABRICATOR_RADIUS, land.FABRICATOR_RADIUS + 8, np.hypot(x - px, z - pz))
        height = height * (1 - weight) + height[land.corner(px, pz)] * weight

    west = -x >= np.abs(z)
    bank = np.where(west, WEST_BANK, OTHER_BANK) * (1 + 0.08 * np.sin(x * 0.09 + z * 0.07))
    out = np.maximum(np.abs(x), np.abs(z)) - FOOT_OF_BANK
    return height + bank * np.clip(out / np.where(west, land.SPACING, 2 * land.SPACING), 0, 1)


def ground_mesh():
    """One vertex for each height, and the two triangles of a cell split the way the game splits them (ADR-008)."""
    count = land.CELLS + 1
    x, y = np.meshgrid(np.linspace(-HALF, HALF, count), np.linspace(-HALF, HALF, count))
    corner = (np.arange(land.CELLS)[:, None] * count + np.arange(land.CELLS)).ravel()
    a, b, c, d = corner, corner + 1, corner + count, corner + count + 1
    faces = np.concatenate([np.stack([a, b, d], 1), np.stack([a, d, c], 1)])
    mesh = bpy.data.meshes.new("Ground")
    mesh.vertices.add(count * count)
    mesh.vertices.foreach_set("co", np.stack([x, y, x * 0], axis=-1).astype(np.float32).ravel())
    mesh.loops.add(faces.size)
    mesh.loops.foreach_set("vertex_index", faces.astype(np.int32).ravel())
    mesh.polygons.add(len(faces))
    mesh.polygons.foreach_set("loop_start", np.arange(0, faces.size, 3, dtype=np.int32))
    mesh.update(calc_edges=True)
    mesh.shade_flat()
    return mesh


def new_landscape():
    """An empty Landscape.blend: a flat ground, ready to sculpt up and down only."""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    addon.make_materials({"Rock": addon.pieces_module().MATERIALS["Rock"]})
    ground = bpy.data.objects.new("Ground", ground_mesh())
    ground.data.materials.append(bpy.data.materials["Rock"])
    ground.lock_location = ground.lock_rotation = ground.lock_scale = (True, True, True)
    addon.collection("Land").objects.link(ground)
    bpy.context.view_layer.objects.active = ground
    ground.select_set(True)
    for name in ("Markers", "Guide", "Reference"):
        addon.collection(name)
    bpy.ops.object.mode_set(mode="SCULPT")
    sculpt = scene.tool_settings.sculpt
    sculpt.lock_x = sculpt.lock_y = True
    ground.data.use_mirror_x = False
    bpy.ops.object.mode_set(mode="OBJECT")


def place_markers(layout):
    markers, guide = addon.collection("Markers"), addon.collection("Guide")
    addon.clear(markers)
    addon.clear(guide)
    for name, (x, z, _, turns), radius in (("Hub", layout.hub, land.HUB_RADIUS), *((n, p, land.PAD_RADIUS) for n, p in layout.pads.items()),
                                           *((n, p, land.FABRICATOR_RADIUS) for n, p in layout.fabricators.items())):
        thing = bpy.data.objects.new(name, None)
        thing.empty_display_type, thing.empty_display_size = "ARROWS", 8.0
        # The front of a marker is its -Y. North is +Y, so a marker without quarter turns stands half a turn round.
        thing.location, thing.rotation_euler.z = (x, z, 0), math.pi - turns * math.pi / 2
        thing.show_name = thing.show_in_front = True
        markers.objects.link(thing)
        corners = [(x + radius * math.cos(n * math.tau / 64), z + radius * math.sin(n * math.tau / 64), 0) for n in range(64)]
        ring = addon.guide_mesh(f"Guide {name}", corners, [], guide)
        ring.data.edges.add(64)
        ring.data.edges.foreach_set("vertices", [n for m in range(64) for n in (m, (m + 1) % 64)])


def update_ground(built, layout):
    """Put the new heights in Landscape.blend with the corrections that were sculpted there. Gives the heights as they became."""
    if LANDSCAPE.exists():
        bpy.ops.wm.open_mainfile(filepath=str(LANDSCAPE))
        if bpy.context.mode != "OBJECT":
            bpy.ops.object.mode_set(mode="OBJECT")
    else:
        new_landscape()
    ground, count = bpy.data.objects["Ground"], land.CELLS + 1
    remembered = ground.data.attributes.get(BUILT)
    if remembered is None and LANDSCAPE.exists():
        raise SystemExit(f"{LANDSCAPE.name} was not made by this script, and may hold work. Move it away to start from the lines alone.")
    correction = np.zeros((count, count))
    if remembered is not None:
        before = np.empty(count * count, np.float32)
        remembered.data.foreach_get("value", before)
        correction = addon.read_ground(land) - before.reshape(count, count)
        correction[np.abs(correction) < 0.001] = 0
    else:
        remembered = ground.data.attributes.new(BUILT, "FLOAT", "POINT")
    heights = built + correction
    points = np.empty(count * count * 3, np.float32)
    ground.data.vertices.foreach_get("co", points)
    points[2::3] = heights.ravel()
    ground.data.vertices.foreach_set("co", points)
    # The attribute is fetched again, because adding one can move the others in memory.
    ground.data.attributes[BUILT].data.foreach_set("value", built.astype(np.float32).ravel())
    ground.data.update()
    place_markers(layout)
    bpy.context.view_layer.update()
    for ring in bpy.data.collections["Guide"].objects:
        x, z = ring.data.vertices[0].co.xy
        ring.location.z = float(land.surface(np.array([x]), np.array([z]), heights)[0][0]) + 0.1
    addon.show_buildings()
    save(LANDSCAPE)
    print(f"{LANDSCAPE.name}: {int((correction != 0).sum())} heights were corrected by hand and kept")
    return heights


def save(path):
    for screen in bpy.data.screens:
        for area in screen.areas:
            if area.type == "VIEW_3D":
                area.spaces[0].clip_end = 20000.0
    path.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.wm.save_as_mainfile(filepath=str(path), compress=True)
    path.with_suffix(".blend1").unlink(missing_ok=True)


# ---- the far land


def make_far_land(heights, layout):
    """The land around the ground, which it touches at every height along the edge. Gives corners and faces as triangulate does."""
    axis = np.linspace(-HALF, HALF, land.CELLS + 1)
    x, z = np.meshgrid(axis, axis)
    border = np.maximum(np.abs(x), np.abs(z)) == HALF
    shore = along(layout.coast, 45.0)
    shore = shore + np.random.default_rng(seed_of("Coast")).uniform(-14, 14, shore.shape)
    outside = np.maximum(np.abs(shore[:, 0]), np.abs(shore[:, 1]))
    parts = [shore[(outside > RINGS[0][0] + 6) & (outside < FAR_REACH)], np.array([(peak.x, peak.z) for peak in layout.peaks])]
    parts += [scattered(step, low, high, 20 + n) for n, (low, high, step) in enumerate(RINGS)]
    points = np.concatenate(parts)
    height = height_at(*points.T, layout)
    height[np.hypot(points[:, 0] - layout.capital[0], points[:, 1] - layout.capital[1]) < CITY_RADIUS] = CITY_LEVEL
    edge = np.column_stack([x[border], z[border], heights[border]])
    corners, faces = triangulate(np.concatenate([edge, np.column_stack([points, height])]))
    middle = corners[faces].mean(axis=1)
    return corners, faces[np.maximum(np.abs(middle[:, 0]), np.abs(middle[:, 1])) > HALF]


def export_far_land(corners, faces, layout):
    """FarLand: rock, sea and the capital in one model, which the game draws at the world's origin without a turn."""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    pieces = addon.pieces_module()
    addon.set_up_piece("FarLand")
    target = bpy.data.collections["FarLand"]

    def stand(name, points, triangles, material):
        # A piece looks along -Y and the world's north is +Y, so everything is turned by half a turn here and by the game again.
        mesh = bpy.data.meshes.new(name)
        mesh.from_pydata((points * (-1, -1, 1)).tolist(), [], triangles.tolist())
        mesh.materials.append(bpy.data.materials[material])
        mesh.shade_flat()
        target.objects.link(bpy.data.objects.new(name, mesh))

    stand("Rock", corners, faces, "Rock")
    s = SEA_REACH
    stand("Sea", np.array([(-s, -s, SEA_LEVEL), (s, -s, SEA_LEVEL), (s, s, SEA_LEVEL), (-s, s, SEA_LEVEL)]), np.array([(0, 1, 2), (0, 2, 3)]), "Sea")
    city = addon.shown_mesh("Capital", pieces.MATERIALS)
    if city is None:
        raise SystemExit("Capital.cmo is missing: run make_pieces.py -- Capital first")
    capital = bpy.data.objects.new("Capital", city)
    capital.location = (-layout.capital[0], -layout.capital[1], CITY_LEVEL)
    target.objects.link(capital)
    bpy.context.view_layer.update()
    save(FAR_LAND)
    _, triangles, remarks = addon.export_piece()
    return triangles, remarks


# ---- showing the result among the lines


def show_in_layout():
    """Layout.blend shows the land as it was built last, linked from the files it was built into."""
    bpy.ops.wm.open_mainfile(filepath=str(LAYOUT))
    if "Built" in bpy.data.collections:
        return
    shown = addon.collection("Built")
    for path, name, turn in ((LANDSCAPE, "Land", 0.0), (FAR_LAND, "FarLand", math.pi)):
        with bpy.data.libraries.load(str(path), link=True, relative=True) as (_, wanted):
            wanted.collections = [name]
        thing = bpy.data.objects.new(f"Built {name}", None)
        thing.instance_type, thing.instance_collection = "COLLECTION", wanted.collections[0]
        thing.rotation_euler.z = turn
        thing.hide_select = True
        shown.objects.link(thing)
    save(LAYOUT)


def main():
    layout = read_layout(LAYOUT)
    heights = update_ground(make_heights(layout), layout)
    _, _, found = addon.export_ground()
    print("Landscape.ground: " + ("; ".join(found) or "everything is as the brief asks"))
    triangles, found = export_far_land(*make_far_land(heights, layout), layout)
    print(f"FarLand.cmo: {triangles} triangles; " + ("; ".join(found) or "everything is as the brief asks"))
    show_in_layout()


if __name__ == "__main__":
    main()
