"""Builds the land from the lines in Layout.blend: the ground that is walked on, its water, and the far land that is only looked at.

    blender -b --factory-startup --python build_landscape.py

Move a line in Layout.blend, save, and run this again. It writes Landscape.blend, River.blend, FallRock.blend and FarLand.blend, and
the files the game loads. What was sculpted in Landscape.blend since the last run is kept: the script remembers the heights it made, takes the
difference as the correction, and puts that on the new heights.

It also runs without Blender's own program, in a Python that has the bpy package. In here X is east, Z is north and Y is up,
as in the game.
"""

import math
import struct
import sys
import zlib
from dataclasses import dataclass
from importlib.util import module_from_spec, spec_from_file_location
from pathlib import Path

import bpy
import numpy as np
from mathutils.bvhtree import BVHTree
from mathutils.geometry import delaunay_2d_cdt
from scipy.ndimage import distance_transform_edt, gaussian_filter, label, maximum_filter
from scipy.sparse import csr_matrix
from scipy.sparse.linalg import spsolve
from scipy.spatial import cKDTree

sys.dont_write_bytecode = True
ART = Path(__file__).resolve().parent.parent
LAYOUT, LANDSCAPE = ART / "Landscape" / "Layout.blend", ART / "Landscape" / "Landscape.blend"
FAR_LAND, RIVER, FALL_ROCK = (ART / "Site" / f"{name}.blend" for name in ("FarLand", "River", "FallRock"))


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
EDGE_STEP = 4.0  # how far apart the corners stand along an edge that the facets have to follow
POOL_ROW = (-22.0, 23.0)  # from where to where along the brink of the near fall corners keep its pool level
POOL_ROWS = (-3.2, -7.2, -11.2)  # and how far before the brink
NO_NEARER = 2.0  # corners nearer to each other than this become one, so that no facet is a sliver
FLANK_DEGREES = 57.0  # the sides of a ridge
PAVED_METERS = 5.0  # half the width of the level part of a path
WALKED = 1000.0  # how far from the middle the land is walked on (06-open-world.md, section 6): a square of 2 km
WALKED_STEP = 44.0  # how far apart the corners stand on the edge of it
BANK = 5.4  # how high the bank is that the land ends in (style guide, section 7), where it is not the sea it ends in
FOOT_OF_BANK, TOP_OF_BANK = WALKED - 12.0, WALKED - 8.0  # steep everywhere between the two
EDGE_OF_WOODS = 236.0  # nothing grows nearer to the edge of the heights than this
SEA_LEVEL = -24.0
SEA_REACH = 6000.0
FAR_REACH = 2700.0
RINGS = ((268, 480, 20.0), (480, 1100, 44.0), (1100, FAR_REACH, 82.0))  # from, to, and the size of a facet
CITY_LEVEL, CITY_RADIUS = 34.0, 330.0
FAR_BRINK = 7.0  # half the way from the foot of a far bluff to its brink
SLOPE_OF_PAD = 16.0  # how far the slope reaches from the rim of a place on the land around the heights to that land
FOUGHT_ON = 76.0  # how far around such a place the facets are as small as at the hub (ADR-074)
ISLAND_RADIUS = 105.0  # about how far an island's shore is from its middle (ADR-094)
ISLAND_LEVEL = 11.0  # how high its flat top lies above the sea
ISLAND_FLAT = 0.62  # how much of the way to the shore is flat top, and the rest slopes down to the water
ISLAND_REACH = 168.0  # how far around its middle the island, with the sea bed at its foot, takes the place of the sea bed
ISLAND_SPOT = 7.0  # how far around a feed or a gate on it the ground is level
GENERATOR_SPOT = 11.0  # and around a generator, which has cover beside it (ADR-096)
WATER_DEPTH = 0.35  # ankle-deep everywhere, so that nobody has to swim
WATER_BELOW_BANKS = 0.35  # how far the water stays under the lowest ground beside it
BANK_METERS = 7.0  # from the edge of the riverbed to the land as it was


@dataclass
class Peak:
    x: float
    z: float
    height: float
    radius: float
    flat_top: float  # how wide the level top is, and 0 for a pointed one
    turn: float  # makes the outline of one peak differ from the next


@dataclass
class Bluff:
    line: np.ndarray  # points of x, z and how high the brink stands above the land before it
    depth: float  # how far back the high land stays level. It is gone at twice that


@dataclass
class Fall:
    bluff: Bluff
    x: float
    z: float
    half_width: float


@dataclass
class Island:
    """Land in the sea that nobody walks to (ADR-094): around a printer with its feeds, or around a station with its
    generators (ADR-096). What stands on it, by name, as x, z and quarter turns."""
    name: str
    x: float
    z: float
    turns: int
    feeds: dict
    gate: tuple


@dataclass
class Layout:
    ridges: dict  # name to points of x, z and the height of the crest
    paths: list
    coast: np.ndarray
    peaks: list
    pads: dict  # name to x, z, how far it is lifted, and its quarter turns
    fabricators: dict
    hub: tuple
    outer: dict  # the pads and nests beyond the heights, which stand on the land around them: as pads, and the last is the kind
    islands: list
    capital: tuple
    river: np.ndarray  # points of x, z and half the width, from the fall down
    bluffs: list
    falls: list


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
    river = bpy.data.collections["Water"].objects["River"]
    river = np.column_stack([lines("Water")["River"][:, :2], [point.radius for point in river.data.splines[0].points]])
    bluffs = {name: Bluff(points, float(bpy.data.objects[name]["depth_meters"])) for name, points in lines("Bluffs").items()}
    falls = []
    for thing in sorted(bpy.data.collections["Falls"].objects, key=lambda t: t.name):
        x, z, _ = thing.matrix_world.translation
        nearest = min(bluffs.values(), key=lambda bluff: line_distance(np.array([x]), np.array([z]), bluff.line[:, :2])[0][0])
        falls.append(Fall(nearest, x, z, thing.empty_display_size * thing.matrix_world.to_scale().x))
    kind = lambda word: {name: (*places[name], turns[name]) for name in sorted(places) if name.startswith(word)}
    sites = kind("Pad") | kind("Nest")
    outer = {name: (*place, name.split(".")[0]) for name, place in sites.items() if not land.on_heights(*place[:2])}
    for name, (x, z, *_) in outer.items():
        out = max(abs(x), abs(z))
        if not HALF + land.PAD_RADIUS + SLOPE_OF_PAD < out < FOOT_OF_BANK - land.PAD_RADIUS - SLOPE_OF_PAD:
            raise SystemExit(f"{name} stands across the edge of the heights, or at the bank")
    pads = {name: place for name, place in sites.items() if name not in outer}
    if any(name.startswith("Nest") for name in pads):
        raise SystemExit("a nest stands on the heights, where only pads are levelled")
    # A gate, the feeds and the generators belong to the printer or station that is nearest to them.
    middles, islands = kind("Printer") | kind("Station"), []
    beside = lambda word, name: {other: (place[0], place[1], place[3]) for other, place in kind(word).items()
                                 if min(middles, key=lambda p: math.dist(middles[p][:2], place[:2])) == name}
    for name, (x, z, _, turn) in middles.items():
        gates = list(beside("Gate", name).values())
        if len(gates) != 1:
            raise SystemExit(f"the island of {name} has {len(gates)} gates, and needs one")
        islands.append(Island(name, x, z, turn, beside("Feed", name) | beside("Generator", name), gates[0]))
        shore = line_distance(np.array([x]), np.array([z]), lines("Coast")["Coast"][:, :2])[0][0]
        if on_land(np.array([x]), np.array([z]), lines("Coast")["Coast"][:, :2])[0] or shore < ISLAND_REACH + 60:
            raise SystemExit(f"the island of {name} is too near to the land, or on it")
        if max(abs(x), abs(z)) > FOOT_OF_BANK - ISLAND_REACH - 0.5 * WALKED_STEP:
            raise SystemExit(f"the island of {name} is too near to the edge of the land that is walked on")
    return Layout(lines("Ridges"), [points[:, :2] for points in lines("Paths").values()], lines("Coast")["Coast"][:, :2], peaks, pads,
                  kind("Fabricator"), kind("Hub")["Hub"], outer, islands, tuple(places["Capital"])[:2], river, list(bluffs.values()), falls)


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


def behind(x, z, bluff, hub):
    """How far a point lies behind the brink of a bluff, seen from the hub, and the height of the brink there. Before it is less than 0."""
    line = bluff.line
    away, part = line_distance(x, z, line[:, :2])
    first = np.clip(part.astype(int), 0, len(line) - 2)
    (ax, az), (bx, bz) = line[first, :2].T, line[first + 1, :2].T
    side = lambda px, pz: np.sign((bx - ax) * (pz - az) - (bz - az) * (px - ax))
    return np.where(side(x, z) == side(hub[0], hub[1]), -away, away), np.interp(part, np.arange(len(line)), line[:, 2])


def lifted(x, z, layout, rise):
    """How much the bluffs lift the land. A brink rises over this many meters. The water has cut a notch in it."""
    total = np.zeros(np.shape(x))
    for bluff in layout.bluffs:
        back, height = behind(x.ravel(), z.ravel(), bluff, layout.hub)
        back, height = back.reshape(x.shape), height.reshape(x.shape)
        for fall in layout.falls:
            if fall.bluff is bluff:
                (tx, tz), _ = fall_axes(fall, layout.hub)
                beside = np.abs((x - fall.x) * tx + (z - fall.z) * tz)
                height = height - 0.07 * height * (1 - smooth(fall.half_width, fall.half_width * 1.5, beside))
        total = total + height * np.clip(back / rise + 0.5, 0, 1) * (1 - smooth(bluff.depth, 2 * bluff.depth, back))
    return total


def fall_axes(fall, hub):
    """Along the brink at a fall, and away from the hub across it, as x and z."""
    line = fall.bluff.line
    _, part = line_distance(np.array([fall.x]), np.array([fall.z]), line[:, :2])
    first = min(int(part[0]), len(line) - 2)
    along_x, along_z = (line[first + 1, :2] - line[first, :2]) / np.hypot(*(line[first + 1, :2] - line[first, :2]))
    if -along_z * (hub[0] - fall.x) + along_x * (hub[1] - fall.z) > 0:
        along_x, along_z = -along_x, -along_z
    return (along_x, along_z), (-along_z, along_x)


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
    """The land without bluffs, ridges, pads and paths: open ground in the middle, which runs over into the far land."""
    weight = smooth(HALF + 6, 400, np.maximum(np.abs(x), np.abs(z)))
    return open_ground(x, z) * (1 - weight) + far_height(x, z, layout) * weight


def river_levels(height, x, z, layout):
    """The river in steps of 4 m: x, z, half the width, and the height of the water, which never climbs."""
    points = along(layout.river, 4.0)
    lowest = np.array([height[np.hypot(x - px, z - pz) <= half + BANK_METERS + land.SPACING].min() for px, pz, half in points])
    return np.column_stack([points, np.minimum.accumulate(lowest - WATER_BELOW_BANKS)])


def cut_river(height, x, z, water):
    away, part = line_distance(x, z, water[:, :2])
    half, level = (np.interp(part, np.arange(len(water)), water[:, column]) for column in (2, 3))
    weight = 1 - smooth(half, half + BANK_METERS, away)
    return np.minimum(height, height * (1 - weight) + (level - WATER_DEPTH) * weight)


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

    water = river_levels(height, x, z, layout)
    height = cut_river(height, x, z, water)
    lift = lifted(x, z, layout, 2 * land.SPACING)

    return height + lift, water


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


def island_markers(island):
    """The markers of an island, as place_markers wants them: a name, x, z, a lift and quarter turns, and how far it is level."""
    number = island.name.split(".")[1]
    return [(island.name, (island.x, island.z, 0.0, island.turns), land.PAD_RADIUS),
            (f"Gate.{number}", (*island.gate[:2], 0.0, island.gate[2]), ISLAND_SPOT),
            *((name, (*place[:2], 0.0, place[2]), spot_reach(name)) for name, place in island.feeds.items())]


def spot_reach(name):
    return GENERATOR_SPOT if name.startswith("Generator") else ISLAND_SPOT


def place_markers(layout):
    markers, guide = addon.collection("Markers"), addon.collection("Guide")
    addon.clear(markers)
    addon.clear(guide)
    for name, (x, z, _, turns), radius in (("Hub", layout.hub, land.HUB_RADIUS), *((n, p, land.PAD_RADIUS) for n, p in layout.pads.items()),
                                           *((n, p, land.FABRICATOR_RADIUS) for n, p in layout.fabricators.items()),
                                           *((n, p[:4], land.PAD_RADIUS) for n, p in layout.outer.items()),
                                           *((n, p, reach) for island in layout.islands for n, p, reach in island_markers(island))):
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


# ---- the ground as the facets the game draws and stands on (ADR-074)


def beside(line, step, distances):
    """Points along a line at even distances, on rows beside it. A distance to the left is negative."""
    middle = along(line[:, :2], step)
    forward = np.gradient(middle, axis=0)
    across = np.stack([-forward[:, 1], forward[:, 0]], axis=1) / np.linalg.norm(forward, axis=1, keepdims=True)
    return np.concatenate([middle + across * distance for distance in distances])


def rim_reach(radius, step):
    """How far from the middle the corners around a circle stand, so that their sides touch it and nothing of it is cut off."""
    return radius / math.cos(math.pi / max(8, int(2 * math.pi * radius / step)))


def around(place, radius, step):
    """Corners around a circle at even distances."""
    turn = np.arange(max(8, int(2 * math.pi * radius / step))) * 2 * math.pi / max(8, int(2 * math.pi * radius / step))
    reach = rim_reach(radius, step)
    return np.column_stack([place[0] + reach * np.cos(turn), place[1] + reach * np.sin(turn)])


def square_line(reach, step):
    """Points on the square at one distance from the middle. On every such square they stand at the same places along a
    side, so that between two squares no facet reaches across a third."""
    run = np.arange(-math.ceil(reach / step) + 1, math.ceil(reach / step)) * step
    run = np.concatenate([[-reach], run[np.abs(run) < reach - 0.25 * step]])
    far = np.full_like(run, reach)
    return np.concatenate([np.column_stack(side) for side in ((run, -far), (far, run), (-run, far), (-far, -run))])


def level_points(layout):
    """The corners that keep something level: around the rims of the pads and along both sides of the paths. Gives x and z."""
    places = [(layout.hub, land.HUB_RADIUS), *((pad, land.PAD_RADIUS) for pad in layout.pads.values())]
    parts = [around(place, radius, EDGE_STEP) for place, radius in places]
    parts += [around(place, land.FABRICATOR_RADIUS, EDGE_STEP) for place in layout.fabricators.values()]
    # No row runs down the middle of a path, which would crease it.
    parts += [beside(line, EDGE_STEP, (-PAVED_METERS, PAVED_METERS)) for line in layout.paths]
    return np.concatenate(parts)


def slope_points(layout):
    """The corners that let the facets follow a slope someone made: down from a pad or a path, the river, a bluff."""
    parts = []
    # The pool of the near fall is far wider than the river, and level right up to the foot of its cliff.
    for fall in (fall for fall in layout.falls if walked(fall)):
        (tx, tz), (nx, nz) = fall_axes(fall, layout.hub)
        parts += [np.array([(fall.x + tx * u + nx * v, fall.z + tz * u + nz * v) for u in np.arange(*POOL_ROW, EDGE_STEP)]) for v in POOL_ROWS]
    for place, radius in ((layout.hub, land.HUB_RADIUS), *((pad, land.PAD_RADIUS) for pad in layout.pads.values())):
        parts += [around(place, radius + out, EDGE_STEP) for out in (5, 11, 16)] + [np.array([place[:2]])]
    parts += [around(place, land.FABRICATOR_RADIUS + 8, EDGE_STEP) for place in layout.fabricators.values()]
    for line in layout.paths:
        parts.append(beside(line, EDGE_STEP, [side * (PAVED_METERS + out) for side in (-1, 1) for out in (3, 6, 9)]))
    bed = along(layout.river, EDGE_STEP)
    forward = np.gradient(bed[:, :2], axis=0)
    across = np.stack([-forward[:, 1], forward[:, 0]], axis=1) / np.linalg.norm(forward, axis=1, keepdims=True)
    parts.append(bed[:, :2])
    parts += [bed[:, :2] + side * across * (bed[:, 2:] + out) for side in (-1, 1) for out in (0, BANK_METERS)]
    for bluff in layout.bluffs:
        parts.append(beside(bluff.line, EDGE_STEP, (-2.0, 2.0, bluff.depth, 1.5 * bluff.depth, 2 * bluff.depth)))
    return np.concatenate(parts)


def make_facets(heights, layout):
    """The ground as facets: large between the things that shape it, and with an edge where one of them does.

    Their corners stand on the heights, so paths, pads, the river and corrections made by hand are all in them.
    Gives corners and faces as triangulate does.
    """
    level, slopes = level_points(layout), slope_points(layout)
    # Between them, the same points that make_heights spread its facets over, so that a crease stays where it was.
    between = scattered(FACET_METERS, 0, HALF + 3 * FACET_METERS, 11)
    between = between[np.maximum(np.abs(between[:, 0]), np.abs(between[:, 1])) < HALF - 0.45 * FACET_METERS]
    between = between[cKDTree(np.concatenate([level, slopes])).query(between)[0] > 0.45 * FACET_METERS]
    loose = np.concatenate([slopes, between])
    # A ridge is its crest and its foot and nothing between them, or its flank breaks into wedges.
    for line in layout.ridges.values():
        foot = line[:, 2].max() / math.tan(math.radians(FLANK_DEGREES)) + 8
        loose = loose[line_distance(*loose.T, line[:, :2])[0] > foot]
    ridges = [ridge_points(name, line)[:, :2] for name, line in layout.ridges.items()]
    # Of two corners that stand too near each other the earlier one stays: the edge, where the land around these
    # heights takes over, then what has to stay level.
    inside = np.concatenate([level, *ridges, loose])
    inside = inside[np.maximum(np.abs(inside[:, 0]), np.abs(inside[:, 1])) < HALF - NO_NEARER]
    points = np.concatenate([square_line(HALF, EDGE_STEP), inside])
    kept = np.ones(len(points), bool)
    for first, second in sorted(cKDTree(points).query_pairs(0.99 * NO_NEARER)):
        if kept[first]:
            kept[second] = False
    points = points[kept]
    height = land.surface(points[:, 0], points[:, 1], heights)[0]
    # A corner on a rim stands between heights inside and outside it, and would dent the pad. It takes the pad's height.
    rims = [(place, land.HUB_RADIUS if place is layout.hub else land.PAD_RADIUS) for place in (layout.hub, *layout.pads.values())]
    rims += [(place, land.FABRICATOR_RADIUS) for place in layout.fabricators.values()]
    for place, radius in rims:
        inside = np.hypot(points[:, 0] - place[0], points[:, 1] - place[1]) <= rim_reach(radius, EDGE_STEP) + 0.01
        height[inside] = heights[land.corner(place[0], place[1])]
    return triangulate(np.column_stack([points, height]))


PACK_TURNED_BOXES = 3  # the kind of the part that holds what is solid of the rock at the near fall (ADR-105)
PACK_FACETS = 6  # and of the part that holds the facets (ADR-072)
PACK_PLANTS = 7  # and of the part that holds what grows (ADR-080)
PACK_SEA = 8  # and of the part that says how high the sea stands (ADR-082)
PACK_FALLS = 9  # and of the part that holds the falls (ADR-084)
PACK_RIVER = 10  # and of the part that holds the middle of the river (ADR-086)
PACK_RIVER_FACETS = 12  # and of the part that holds the facets of the river, which flow (ADR-106)
PACK_SEA_DEPTHS = 13  # and of the part that says how deep the sea is (ADR-107); 11 was that of its facets


def export_pack(corners, faces, plants, falls, river, sea, solids, flow):
    """Write Landscape.pack: the facets as triangles of nine floats, clockwise seen from above, in the game's x, y and z,
    after them the plants, each as its number in PLANTS and its x, y, z, turn and size, then how high the sea stands, and
    then the falls as fall_rows gives them, and the middle of the river downstream as x, z, half its width and the height
    of its water. Last the river's surface: how many corners it has, each as the seven numbers that flow_river gives, and
    its triangles as three numbers of corners each, and the map of the sea's depth: where it starts as x and z, how far
    apart its places lie, how many a side has, the least and the greatest depth, and a byte for each place. Before all of them the solids of the rock at the near fall, each the
    middle, the half sizes and the turn of a box."""
    facets = corners[faces[:, ::-1]][:, :, (0, 2, 1)].astype("<f4").tobytes()
    rows = np.zeros(len(plants), np.dtype([("kind", "<u4"), ("place", "<f4", 3), ("turn", "<f4"), ("size", "<f4")]))
    rows["kind"], rows["place"], rows["turn"], rows["size"] = plants[:, 0], plants[:, (1, 3, 2)], plants[:, 4], plants[:, 5]
    parts = [(kind, part) for kind, part in ((PACK_TURNED_BOXES, solids.tobytes()), (PACK_FACETS, facets), (PACK_PLANTS, rows.tobytes()), (PACK_SEA, struct.pack("<f", SEA_LEVEL)),
                                                  (PACK_FALLS, falls.tobytes()),
                                                  (PACK_RIVER, np.asarray(river, "<f4").tobytes()),
                                                  (PACK_RIVER_FACETS, struct.pack("<I", len(flow[0])) + np.asarray(flow[0], "<f4").tobytes()
                                                   + np.asarray(flow[1], "<u4").tobytes()),
                                                  (PACK_SEA_DEPTHS, struct.pack("<fffIff", *SEA_MAP, *SEA_DEPTHS) + sea.tobytes())) if part]
    header, start = struct.pack("<4sIiiI", b"VDPK", 1, 0, 0, len(parts)), 20 + 12 * len(parts)
    for kind, part in parts:
        header += struct.pack("<III", kind, start, len(part))
        start += len(part)
    return addon.put_in_assets("Landscape", {"Landscape.pack": header + b"".join(part for _, part in parts)})


# ---- what grows


WOOD_STEP = 7.0  # about how far apart the trees of a wood stand
TRUNKS_APART = 4.5  # and never nearer than this, so that there is a way between any two trunks
RIVER_WOOD = 36.0  # how far from the river's bank its wood reaches
FABRICATOR_WOOD = (12.0, 40.0)  # from where to where around an abandoned fabricator the misprinted trees stand
TREE_SLOPE = math.tan(math.radians(24.0))  # steeper than this, the widest crown hides someone who stands uphill
TUFT_SLOPE = math.tan(math.radians(35.0))
TUFTS_AT_A_TREE = (8, 14)  # the fewest and the most tufts of grass around one tree
TUFT_REACH = (0.8, 6.0)  # from where to where around its trunk they stand
TUFT_SIZE = (0.75, 1.0)  # never larger than modelled: a tuft stays under 0.3 m (style guide, section 9)
CLEAR_OF_PATH = PAVED_METERS + 4.0  # from the middle of a path
CLEAR_OF_PAD = 14.0  # beyond the rim of a pad or the hub: the ground people fight on stays as it is
CLEAR_OF_FALL = 14.0  # so that the fall is seen from the ground before it
VIEW_OF_FALL = (100.0, math.radians(-28.0), math.radians(48.0))  # how far off, and from where to where from straight before it to the east, no tree hides it
GROWN = ("TreeTallA", "TreeTallB", "TreeTallC", "TreeWideA", "TreeWideB", "TreeWideC")
# The Canon's orchard: its middle, how many trees along X and along Z, and how far apart. None stands here if this is None.
ORCHARD = ((186.0, -196.0), 6, 6, 8.0)
MISPRINTED = ("TreeMisprintA", "TreeMisprintB", "TreeMisprintC")
pieces = addon.pieces_module()
PLANTS = (*pieces.TREES, *pieces.UNDERGROWTH, *pieces.FAR_TREES)  # a plant is written as its place in this row
# The woods on the hills that are walked on beyond the heights (ADR-092), and the misprinted trees around the nests there.
ARM = 3  # how many places one arm of them has, from the nearest to the hub to the farthest (ways_to_outer)
HILL_WOOD_STEP = 10.5  # about how far apart their trees stand
HILL_WOOD_PATCH = 330.0  # about how far it is from one wood to the next
HILL_WOOD_SEED = 8  # where the woods are: with this one they stand where the map had them that Stefan chose
HILL_WOOD_FROM = 8.0  # no grown tree lower than this: the low ground is open, and is what is fought and walked over
CLEAR_OF_SITE = 75.0  # from the middle of a site: the reach of a fight there
CLEAR_OF_WAY = 40.0  # to both sides of the straight line from a site to the one after it
TUFTS_ON_A_HILL = (3, 6)  # fewer than in the woods at the hub, because there are twenty times as many trees
NEST_WOOD = (31.0, 64.0)  # from where to where around the middle of a nest its misprinted trees stand
NEST_TREES_APART = 7.5
# The woods on the land that is only looked at (ADR-088), of the simple trees that are made for it.
FAR_WOOD_STEP = 13.0  # about how far apart their trees stand
FAR_WOODS = (WALKED + 30.0, 2300.0)  # from where to where from the middle they grow: beyond, a tree is a few pixels
FAR_WOOD_PATCH = 520.0  # about how far it is from one wood to the next
FAR_WOOD_SHARE = 0.56  # the higher, the less of the land is wood
FAR_TREE_SLOPE = math.tan(math.radians(33.0))
FAR_TREE_LINE = (SEA_LEVEL + 5.0, 150.0)  # no tree lower, where the shore is, and none higher, where the mountains are bare
FAR_TREE_SIZE = (1.0, 1.5)


def facet_under(x, z, corners, faces):
    """For each point the height of the facet under it and how steeply that facet rises, and -1 where there is none."""
    a, b, c = (corners[faces[:, n]] for n in range(3))
    height, rise = np.full(len(x), np.nan), np.full(len(x), -1.0)
    area = (b[:, 0] - a[:, 0]) * (c[:, 1] - a[:, 1]) - (b[:, 1] - a[:, 1]) * (c[:, 0] - a[:, 0])
    normal = np.cross(b - a, c - a)
    for n, (px, pz) in enumerate(zip(x, z)):
        u = ((px - a[:, 0]) * (c[:, 1] - a[:, 1]) - (pz - a[:, 1]) * (c[:, 0] - a[:, 0])) / area
        v = ((b[:, 0] - a[:, 0]) * (pz - a[:, 1]) - (b[:, 1] - a[:, 1]) * (px - a[:, 0])) / area
        found = np.flatnonzero((u >= -1e-9) & (v >= -1e-9) & (u + v <= 1 + 1e-9))
        if len(found):
            f = found[0]
            height[n] = a[f, 2] + u[f] * (b[f, 2] - a[f, 2]) + v[f] * (c[f, 2] - a[f, 2])
            rise[n] = math.hypot(normal[f, 0], normal[f, 1]) / abs(normal[f, 2])
    return height, rise


def free_ground(x, z, layout):
    """Where a plant may stand at all: not on a path, a pad or the hub, not in the river, at a fall or on the bank."""
    free = np.maximum(np.abs(x), np.abs(z)) < EDGE_OF_WOODS
    for line in layout.paths:
        free &= line_distance(x, z, line)[0] > CLEAR_OF_PATH
    for place, radius in ((layout.hub, land.HUB_RADIUS), *((pad, land.PAD_RADIUS) for pad in layout.pads.values())):
        free &= np.hypot(x - place[0], z - place[1]) > radius + CLEAR_OF_PAD
    for place in layout.fabricators.values():
        free &= np.hypot(x - place[0], z - place[1]) > FABRICATOR_WOOD[0]
    away, part = line_distance(x, z, layout.river[:, :2])
    free &= away > np.interp(part, np.arange(len(layout.river)), layout.river[:, 2]) + BANK_METERS + 1.0
    for fall in layout.falls:
        free &= np.hypot(x - fall.x, z - fall.z) > fall.half_width + CLEAR_OF_FALL
    return free


def hides_fall(x, z, layout):
    """Whether a tree would stand between the near fall and those who come to it."""
    reach, first, last = VIEW_OF_FALL
    return any(math.hypot(x - fall.x, z - fall.z) < reach and first < math.atan2(x - fall.x, fall.z - z) < last for fall in layout.falls if walked(fall))


def place_plants(corners, faces, layout):
    """Where the trees and the tufts of grass stand (style guide, section 9): grown trees in a wood at the river and
    misprinted ones around the abandoned fabricators. The open ground between the sites has none.

    Gives rows of the plant's number in PLANTS, x, z, height, turn and size.
    """
    dice = np.random.default_rng(seed_of("Plants"))
    spots = scattered(WOOD_STEP, 0, HALF, seed_of("Woods"))
    x, z = spots.T
    from_river = line_distance(x, z, layout.river[:, :2])[0]
    from_fabricator = np.min([np.hypot(x - place[0], z - place[1]) for place in layout.fabricators.values()], axis=0)
    # A wood is thick at what it grows around and thins out toward its edge.
    at_river = dice.random(len(x)) < 1.15 - from_river / RIVER_WOOD
    at_fabricator = (from_fabricator < FABRICATOR_WOOD[1]) & (dice.random(len(x)) < 1.1 - from_fabricator / FABRICATOR_WOOD[1])
    grows = (at_river | at_fabricator) & free_ground(x, z, layout)
    x, z, at_river = x[grows], z[grows], at_river[grows]
    kept = np.ones(len(x), bool)
    for first, second in sorted(cKDTree(np.column_stack([x, z])).query_pairs(TRUNKS_APART)):
        if kept[first]:
            kept[second] = False
    height, rise = facet_under(x, z, corners, faces)
    kept &= (rise >= 0) & (rise <= TREE_SLOPE)
    # No tree on a ridge: on its crest one stands against the sky, alone, and its flanks are too steep anyway.
    for line in layout.ridges.values():
        kept &= line_distance(x, z, line[:, :2])[0] > line[:, 2].max() / math.tan(math.radians(FLANK_DEGREES)) + 4
    x, z, height, at_river = x[kept], z[kept], height[kept], at_river[kept]
    names = np.where(at_river, dice.choice(GROWN, len(x)), dice.choice(MISPRINTED, len(x)))
    # A grown tree is turned freely and up to a fifth larger, never smaller. A misprint is as it came out.
    size = np.where(at_river, dice.uniform(1.0, 1.2, len(x)), 1.0)
    trees = [(PLANTS.index(name), *row) for name, row in zip(names, zip(x, z, height, dice.uniform(0, 2 * math.pi, len(x)), size))]

    # Tufts of grass: the ground under a wood is rock with grass in it, around every tree.
    count = dice.integers(TUFTS_AT_A_TREE[0], TUFTS_AT_A_TREE[1] + 1, len(x))
    around_tree = np.repeat(np.arange(len(x)), count)
    turn, reach = dice.uniform(0, 2 * math.pi, len(around_tree)), dice.uniform(*TUFT_REACH, len(around_tree))
    gx, gz = x[around_tree] + reach * np.cos(turn), z[around_tree] + reach * np.sin(turn)
    grows = free_ground(gx, gz, layout)
    gx, gz = gx[grows], gz[grows]
    height, rise = facet_under(gx, gz, corners, faces)
    grows = (rise >= 0) & (rise <= TUFT_SLOPE)
    gx, gz, height = gx[grows], gz[grows], height[grows]
    tufts = [(PLANTS.index(name), *row) for name, row in
             zip(dice.choice(pieces.UNDERGROWTH, len(gx)), zip(gx, gz, height, dice.uniform(0, 2 * math.pi, len(gx)), dice.uniform(*TUFT_SIZE, len(gx))))]
    # The trees between the way in and the fall are taken out last, so that all others stay as they were.
    trees = [tree for tree in trees if not hides_fall(tree[1], tree[2], layout)]
    return np.array(trees + tufts + place_orchard(corners, faces, layout), np.float64).reshape(-1, 6)


def ways_to_outer(layout):
    """The straight lines a player goes from site to site beyond the heights: from the hub to the first of an arm and
    on to the next. An arm is as many places as follow each other in their numbers, ARM of them."""
    number = lambda name: int(name.split(".")[1])
    places = [layout.outer[name][:2] for name in sorted(layout.outer, key=number)]
    return [np.array([layout.hub[:2], *places[n:n + ARM]]) for n in range(0, len(places), ARM)]


def reached_faces(corners, faces):
    """Which facets of the land around the heights somebody walks to from the heights: over sides they share with others,
    and over none that is steeper than a character climbs. The land on top of a far bluff is not among them."""
    a, b, c = (corners[faces[:, n]] for n in range(3))
    normal = np.cross(b - a, c - a)
    climbed = np.hypot(normal[:, 0], normal[:, 1]) <= land.STEEPEST_RISE * np.abs(normal[:, 2])
    sides = np.sort(np.concatenate([faces[:, (0, 1)], faces[:, (1, 2)], faces[:, (2, 0)]]), axis=1)
    beside_it, meeting = {}, [[] for _ in faces]
    for n, side in enumerate(map(tuple, sides)):
        beside_it.setdefault(side, []).append(n % len(faces))
    for pair in beside_it.values():
        if len(pair) == 2:
            meeting[pair[0]].append(pair[1])
            meeting[pair[1]].append(pair[0])
    out = np.maximum(np.abs(corners[:, 0]), np.abs(corners[:, 1]))[faces].min(axis=1)
    reached = climbed & (out <= HALF)
    open_faces = list(np.flatnonzero(reached))
    while open_faces:
        for other in meeting[open_faces.pop()]:
            if climbed[other] and not reached[other]:
                reached[other] = True
                open_faces.append(other)
    return reached


def tufts_around(x, z, count, may_grow, corners, faces, dice):
    """Tufts of grass around trees, as many around each as counted, where they may grow. Rows as place_plants gives them."""
    around_tree = np.repeat(np.arange(len(x)), count)
    turn, reach = dice.uniform(0, 2 * math.pi, len(around_tree)), dice.uniform(*TUFT_REACH, len(around_tree))
    gx, gz = x[around_tree] + reach * np.cos(turn), z[around_tree] + reach * np.sin(turn)
    height, rise = facet_under(gx, gz, corners, faces)
    grows = may_grow(gx, gz) & (rise >= 0) & (rise <= TUFT_SLOPE)
    gx, gz, height = gx[grows], gz[grows], height[grows]
    return [(PLANTS.index(name), *row) for name, row in
            zip(dice.choice(pieces.UNDERGROWTH, len(gx)), zip(gx, gz, height, dice.uniform(0, 2 * math.pi, len(gx)), dice.uniform(*TUFT_SIZE, len(gx))))]


def place_hill_woods(corners, faces, layout):
    """What grows on the walked land beyond the heights (ADR-092): grown trees in woods on the hills, and misprinted ones
    around each nest. The low ground, a wide clearing around every site and the ways between the sites have none.
    Rows as place_plants gives them."""
    dice = np.random.default_rng(seed_of("Hill woods"))
    sites = np.array([place[:2] for place in layout.outer.values()]).reshape(-1, 2)
    nests = [(name, place) for name, place in layout.outer.items() if place[-1] == "Nest"]
    # An island is a nest to what grows around its middle, but for the ground at its feeds and its gate. Only at a printer are the trees misprints.
    nests += [(island.name, (island.x, island.z)) for island in layout.islands]
    kept_clear = [spot for island in layout.islands for spot in island_spots(island)[1:]]
    walked_to = faces[reached_faces(corners, faces)]
    from_sites = lambda x, z: np.min([np.hypot(x - sx, z - sz) for sx, sz in sites], axis=0) if len(sites) else np.full(len(x), np.inf)

    def open_land(x, z):
        """Where anything may grow: on the walked land beyond the heights, not on the bank, at a fall or under the brink of a bluff."""
        out = np.maximum(np.abs(x), np.abs(z))
        grows = (out > HALF + 2 * CLEAR_OF_PAD) & (out < FOOT_OF_BANK - CLEAR_OF_PAD) & (from_sites(x, z) > land.PAD_RADIUS + CLEAR_OF_PAD / 2)
        for fall in layout.falls:
            grows &= np.hypot(x - fall.x, z - fall.z) > fall.half_width + 3 * CLEAR_OF_FALL
        return grows

    x, z = scattered(HILL_WOOD_STEP, HALF, WALKED, seed_of("Hill trees")).T
    grows = open_land(x, z) & (from_sites(x, z) > CLEAR_OF_SITE)
    for way in ways_to_outer(layout):
        grows &= line_distance(x, z, way)[0] > CLEAR_OF_WAY
    grows &= dice.random(len(x)) < waves(x, z, HILL_WOOD_PATCH, HILL_WOOD_SEED, 2) / 0.25
    x, z = x[grows], z[grows]
    height, rise = facet_under(x, z, corners, walked_to)
    grows = (rise >= 0) & (rise <= TREE_SLOPE) & (height > HILL_WOOD_FROM)
    x, z, height = x[grows], z[grows], height[grows]
    kept = np.ones(len(x), bool)
    for first, second in sorted(cKDTree(np.column_stack([x, z])).query_pairs(TRUNKS_APART)):
        if kept[first]:
            kept[second] = False
    x, z, height = x[kept], z[kept], height[kept]
    rows = [(PLANTS.index(name), *row) for name, row in
            zip(dice.choice(GROWN, len(x)), zip(x, z, height, dice.uniform(0, 2 * math.pi, len(x)), dice.uniform(1.0, 1.2, len(x))))]
    rows += tufts_around(x, z, dice.integers(TUFTS_ON_A_HILL[0], TUFTS_ON_A_HILL[1] + 1, len(x)), open_land, corners, faces, dice)

    for name, (nx, nz, *_) in nests:
        # A dice of its own for every nest, so that moving one leaves the wood around the others as it was.
        dice = np.random.default_rng(seed_of(name))
        spread = scattered(NEST_TREES_APART, 0, NEST_WOOD[1], seed_of(name + " trees"))
        reach = np.hypot(*spread.T)
        # Thick at the nest and thinner toward its edge.
        x, z = (spread[(reach > NEST_WOOD[0]) & (reach < NEST_WOOD[1]) & (dice.random(len(spread)) < 1.35 - reach / NEST_WOOD[1])] + (nx, nz)).T
        height, rise = facet_under(x, z, corners, faces)
        grows = open_land(x, z) & (rise >= 0) & (rise <= TREE_SLOPE) & (height > SEA_LEVEL + 3.0)
        for px, pz, reach in kept_clear:
            grows &= np.hypot(x - px, z - pz) > reach + CLEAR_OF_PAD / 2
        x, z, height = x[grows], z[grows], height[grows]
        kept = np.ones(len(x), bool)
        for first, second in sorted(cKDTree(np.column_stack([x, z])).query_pairs(TRUNKS_APART)):
            if kept[first]:
                kept[second] = False
        x, z, height = x[kept], z[kept], height[kept]
        rows += [(PLANTS.index(kind), *row, 1.0) for kind, row in
                 zip(dice.choice(GROWN if name.startswith("Station") else MISPRINTED, len(x)), zip(x, z, height, dice.uniform(0, 2 * math.pi, len(x))))]
        rows += tufts_around(x, z, dice.integers(TUFTS_AT_A_TREE[0], TUFTS_AT_A_TREE[1] + 1, len(x)), open_land, corners, faces, dice)
    return np.array(rows, np.float64).reshape(-1, 6)


def place_far_woods(corners, faces, layout):
    """Where the trees of the far woods stand, on the facets that are only looked at: in patches, on land that is
    neither steep nor high nor the shore, and not in the capital. Rows as place_plants gives them."""
    dice = np.random.default_rng(seed_of("Far woods"))
    x, z = scattered(FAR_WOOD_STEP, *FAR_WOODS, seed_of("Far trees")).T
    # A cheap look first, at the land as it is meant, so that only what may grow is looked up among the facets.
    meant = natural_height(x, z, layout)
    grows = on_land(x, z, layout.coast) & (meant > FAR_TREE_LINE[0]) & (meant < FAR_TREE_LINE[1])
    # A wood is thick in its middle and thins out toward its edge.
    patch = waves(x, z, FAR_WOOD_PATCH, seed_of("Far wood patches"), 2)
    grows &= dice.random(len(x)) < (patch - FAR_WOOD_SHARE) / 0.12
    grows &= np.hypot(x - layout.capital[0], z - layout.capital[1]) > CITY_RADIUS + 40.0
    for fall in layout.falls:
        grows &= np.hypot(x - fall.x, z - fall.z) > fall.half_width + 3 * CLEAR_OF_FALL
    x, z = x[grows], z[grows]
    height, rise = facet_under(x, z, corners, faces)
    grows = (rise >= 0) & (rise <= FAR_TREE_SLOPE) & (height > FAR_TREE_LINE[0]) & (height < FAR_TREE_LINE[1])
    x, z, height = x[grows], z[grows], height[grows]
    names = dice.choice(pieces.FAR_TREES, len(x))
    return np.array([(PLANTS.index(name), *row) for name, row in
                     zip(names, zip(x, z, height, dice.uniform(0, 2 * math.pi, len(x)), dice.uniform(*FAR_TREE_SIZE, len(x))))], np.float64).reshape(-1, 6)


def place_orchard(corners, faces, layout):
    """The Canon's orchard: one tree on a grid, each at the same size and turn. A place on the grid where no tree may
    stand stays empty. It is a part of its own, so that taking it out changes no other plant."""
    if ORCHARD is None:
        return []
    (middle_x, middle_z), across, deep, apart = ORCHARD
    x, z = np.meshgrid((np.arange(across) - (across - 1) / 2) * apart + middle_x, (np.arange(deep) - (deep - 1) / 2) * apart + middle_z)
    x, z = x.ravel(), z.ravel()
    height, rise = facet_under(x, z, corners, faces)
    stands = free_ground(x, z, layout) & (rise >= 0) & (rise <= TREE_SLOPE)
    return [(PLANTS.index("TreeOrchard"), *row, 0.0, 1.0) for row in zip(x[stands], z[stands], height[stands])]


# ---- the far land


def natural_height(x, z, layout):
    """The land around the heights as its lines make it, before anything is levelled on it."""
    return height_at(x, z, layout) + lifted(x, z, layout, 2 * FAR_BRINK)


def outer_level(place, layout):
    """How high a pad or a nest beyond the heights lies: as the land under it does on average, and lifted as its marker says."""
    x, z = np.meshgrid(np.arange(-land.PAD_RADIUS, land.PAD_RADIUS + 1, 4.0), np.arange(-land.PAD_RADIUS, land.PAD_RADIUS + 1, 4.0))
    under = np.hypot(x, z) <= land.PAD_RADIUS
    return float(natural_height(place[0] + x[under], place[1] + z[under], layout).mean()) + place[2]


def level_outer(points, height, layout):
    """Put the places beyond the heights in the land around them: a level pad, a slope down from its rim, and around it
    facets as small as where people fight at the hub. Gives the points of x and z and their heights with those in it."""
    for name, place in layout.outer.items():
        away = np.hypot(points[:, 0] - place[0], points[:, 1] - place[1]) > FOUGHT_ON
        rim = np.concatenate([around(place, land.PAD_RADIUS, EDGE_STEP), [place[:2]]])
        spread = scattered(FACET_METERS, 0, FOUGHT_ON, seed_of(name))
        reach = np.hypot(*spread.T)
        spread = spread[(reach > land.PAD_RADIUS + SLOPE_OF_PAD + 0.6 * FACET_METERS) & (reach < FOUGHT_ON - 0.6 * FACET_METERS)] + place[:2]
        land_there = np.concatenate([around(place, land.PAD_RADIUS + SLOPE_OF_PAD, 2 * EDGE_STEP), spread])
        height = np.concatenate([height[away], np.full(len(rim), outer_level(place, layout)), natural_height(*land_there.T, layout)])
        points = np.concatenate([points[away], rim, land_there])
    return points, height


def island_shore(island, x, z):
    """How far points are from the middle of an island, and how far its shore is from there on that side."""
    dice = np.random.default_rng(seed_of(island.name))
    turn, away = np.arctan2(z - island.z, x - island.x), np.hypot(x - island.x, z - island.z)
    first, second, third = dice.uniform(0, math.tau, 3)
    return away, ISLAND_RADIUS * (1 + 0.10 * np.sin(2 * turn + first) + 0.07 * np.sin(3 * turn + second) + 0.03 * np.sin(7 * turn + third))


def island_height(island, x, z):
    """An island as it stands in the sea: a flat top that rolls a little, a slope down to the shore, and the bed around it.
    Around the printer, the feeds and the gate the top is level."""
    away, shore = island_shore(island, x, z)
    top = ISLAND_LEVEL + 1.1 * np.sin(x * 0.047 + 0.7) * np.cos(z * 0.053)
    falls = smooth(ISLAND_FLAT, 1.0, away / shore)
    for px, pz, reach in island_spots(island):
        beside = smooth(reach, reach + 14.0, np.hypot(x - px, z - pz))
        top = ISLAND_LEVEL + (top - ISLAND_LEVEL) * beside
        falls = falls * beside  # and the shore begins behind it
    dry = SEA_LEVEL - 0.6 + (top + 0.6) * (1 - falls)
    return np.where(away < shore, dry, SEA_LEVEL - 0.6 - 14.4 * np.clip((away - shore) / 45.0, 0, 1))


def island_spots(island):
    """What is level on an island: x, z and how far around it."""
    return [(island.x, island.z, land.PAD_RADIUS), (*island.gate[:2], ISLAND_SPOT), *((x, z, spot_reach(name)) for name, (x, z, _) in island.feeds.items())]


def raise_islands(points, height, layout):
    """Put the islands in the sea bed, in facets as small as where people fight. Gives points and heights as level_outer does."""
    for island in layout.islands:
        away = np.hypot(points[:, 0] - island.x, points[:, 1] - island.z) > ISLAND_REACH
        rims = np.concatenate([np.concatenate([around((x, z), reach, EDGE_STEP), [(x, z)]]) for x, z, reach in island_spots(island)])
        spread = scattered(FACET_METERS, 0, ISLAND_REACH, seed_of(island.name)) + (island.x, island.z)
        spread = spread[np.hypot(*(spread - (island.x, island.z)).T) < ISLAND_REACH - 0.6 * FACET_METERS]
        for x, z, reach in island_spots(island):
            spread = spread[np.hypot(spread[:, 0] - x, spread[:, 1] - z) > reach + 0.5 * FACET_METERS]
        new = np.concatenate([rims, spread])
        points = np.concatenate([points[away], new])
        height = np.concatenate([height[away], island_height(island, *new.T)])
    return points, height


def make_land_around(edge, layout):
    """The land around the heights, which it touches at every corner their facets have on their edge: points of x, z
    and height. Gives corners and faces as triangulate does, and which of the faces are walked on. The others are only
    looked at. No facet lies across the line between the two."""
    shore = along(layout.coast, 45.0)
    shore = shore + np.random.default_rng(seed_of("Coast")).uniform(-14, 14, shore.shape)
    outside = np.maximum(np.abs(shore[:, 0]), np.abs(shore[:, 1]))
    parts = [shore[(outside > RINGS[0][0] + 6) & (outside < FAR_REACH)], np.array([(peak.x, peak.z) for peak in layout.peaks])]
    parts += [scattered(step, low, high, 20 + n) for n, (low, high, step) in enumerate(RINGS)]
    points = np.concatenate(parts)
    for bluff in layout.bluffs:
        # The brink and the foot of a far bluff become edges of its facets.
        line = along(bluff.line, 28.0)
        away = lambda place, reach: line_distance(*place.T, bluff.line[:, :2])[0] > reach
        if np.maximum(np.abs(line[:, 0]), np.abs(line[:, 1])).min() < RINGS[0][1]:
            continue
        forward = np.gradient(line[:, :2], axis=0)
        across = np.stack([-forward[:, 1], forward[:, 0]], axis=1) / np.linalg.norm(forward, axis=1, keepdims=True)
        points = np.concatenate([points[away(points, 24.0)], line[:, :2] - across * FAR_BRINK, line[:, :2] + across * FAR_BRINK])
    # The line between what is walked on and what is looked at is a row of corners, and before it stand the rows of
    # the bank, its foot and its top. Nothing else stands so near to any of them that a facet would rather reach across.
    out = np.maximum(np.abs(points[:, 0]), np.abs(points[:, 1]))
    points = points[(out < FOOT_OF_BANK - 0.55 * WALKED_STEP) | (out > WALKED + 0.55 * WALKED_STEP)]
    # Beside each corner of the foot the top has a corner of its own, and the edge one behind that, or the facet at
    # the corner would lean from the foot to the top over the long way and let somebody up.
    turns = [(FOOT_OF_BANK, reach) for reach in (TOP_OF_BANK, WALKED)] + [(reach, FOOT_OF_BANK) for reach in (TOP_OF_BANK, WALKED)]
    turns += [(TOP_OF_BANK, WALKED), (WALKED, TOP_OF_BANK)]
    corners = np.array([(east * x, north * z) for x, z in turns for east in (-1, 1) for north in (-1, 1)])
    points = np.concatenate([square_line(reach, WALKED_STEP) for reach in (WALKED, TOP_OF_BANK, FOOT_OF_BANK)] + [corners, points])
    height = natural_height(*points.T, layout)
    # The bank lifts its top and the edge behind it. Where the land ends in the sea there is none, and it goes on into
    # the water until the bed is so deep that between two of its corners nobody wades around its end.
    out = np.maximum(np.abs(points[:, 0]), np.abs(points[:, 1]))
    banked = (out > TOP_OF_BANK - 0.01) & (out < WALKED + 0.01) & (height > SEA_LEVEL - 12.0)
    height = height + banked * BANK * (1 + 0.08 * np.sin(points[:, 0] * 0.09 + points[:, 1] * 0.07))
    height[np.hypot(points[:, 0] - layout.capital[0], points[:, 1] - layout.capital[1]) < CITY_RADIUS] = CITY_LEVEL
    points, height = level_outer(points, height, layout)
    points, height = raise_islands(points, height, layout)
    corners, faces = triangulate(np.concatenate([edge, np.column_stack([points, height])]))
    middle = corners[faces].mean(axis=1)
    faces = faces[np.maximum(np.abs(middle[:, 0]), np.abs(middle[:, 1])) > HALF]
    reach = np.maximum(np.abs(corners[faces][:, :, 0]), np.abs(corners[faces][:, :, 1]))
    walked = reach.max(axis=1) <= WALKED + 0.01
    if np.any(~walked & (reach.min(axis=1) < WALKED - 0.01)):
        raise SystemExit("a facet lies across the edge of the land that is walked on")
    return corners, faces, walked


def start_piece(name):
    """An empty scene for a model that the game draws at the world's origin without a turn. Gives what adds triangles to it."""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    addon.set_up_piece(name)
    target = bpy.data.collections[name]

    def stand(part, points, triangles, material):
        # A piece looks along -Y and the world's north is +Y, so everything is turned by half a turn here and by the game again.
        mesh = bpy.data.meshes.new(part)
        mesh.from_pydata((np.asarray(points) * (-1, -1, 1)).tolist(), [], np.asarray(triangles).tolist())
        mesh.materials.append(bpy.data.materials[material])
        mesh.shade_flat()
        target.objects.link(bpy.data.objects.new(part, mesh))

    return stand


def export_far_land(corners, faces, on_foot, layout):
    """FarLand: the rock that is only looked at and the capital in one model. The falls and the sea are not in it:
    their water moves, and the game makes it (ADR-105, ADR-107)."""
    stand = start_piece("FarLand")
    used, looked_at = np.unique(faces[~on_foot], return_inverse=True)
    stand("Rock", corners[used], looked_at.reshape(-1, 3), "Rock")
    city = addon.shown_mesh("Capital", addon.pieces_module().MATERIALS)
    if city is None:
        raise SystemExit("Capital.cmo is missing: run make_pieces.py -- Capital first")
    capital = bpy.data.objects.new("Capital", city)
    capital.location = (-layout.capital[0], -layout.capital[1], CITY_LEVEL)
    bpy.data.collections["FarLand"].objects.link(capital)
    bpy.context.view_layer.update()
    save(FAR_LAND)
    _, triangles, remarks = addon.export_piece()
    return triangles, remarks


# ---- the water


SEA_MAP = (-1860.0, -1330.0, 4.0, 720)  # where the map of the sea's depth starts, how far apart its places lie, and how many a side has
SEA_DEPTHS = (-3.0, 12.0)  # the least and the greatest depth it tells apart: what is less is land, and what is more is deep
WADED = 0.6  # a little more than anybody wades (Game::DEEPEST_WADE_METERS), and less than has waves (SeaVS.hlsl)
STEEP_BESIDE_WADED = 2.0  # so deep within two places of where it is waded, the bed is a ledge and not a beach


def sea_depths(corners, faces):
    """How deep the sea is on a grid of places (ADR-107), read off the facets of all the land there is, as bytes from the
    least depth to the greatest. Where there is no land at all it is deep. The game calms its waves by it."""
    # Read twice as fine as it is kept, so that no ledge between two places is missed.
    first_x, first_z, step, side = SEA_MAP
    step, side = step / 2, side * 2
    bed = np.full((side, side), SEA_LEVEL - SEA_DEPTHS[1])
    places = (corners[faces][:, :, :2] - (first_x, first_z)) / step
    low, high = np.ceil(places.min(axis=1)).astype(int).clip(0), np.floor(places.max(axis=1)).astype(int).clip(max=side - 1)
    for face in np.flatnonzero((low <= high).all(axis=1)):
        a, b, c = places[face]
        turned = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
        if turned == 0:
            continue
        x, z = np.meshgrid(np.arange(low[face, 0], high[face, 0] + 1), np.arange(low[face, 1], high[face, 1] + 1))
        toward_b = ((x - a[0]) * (c[1] - a[1]) - (z - a[1]) * (c[0] - a[0])) / turned
        toward_c = ((b[0] - a[0]) * (z - a[1]) - (b[1] - a[1]) * (x - a[0])) / turned
        inside = (toward_b >= -1e-9) & (toward_c >= -1e-9) & (toward_b + toward_c <= 1 + 1e-9)
        rise = corners[faces[face], 2]
        height = rise[0] + toward_b * (rise[1] - rise[0]) + toward_c * (rise[2] - rise[0])
        bed[z[inside], x[inside]] = height[inside]
    depth = SEA_LEVEL - bed
    # Beside a place that is waded it is never kept as deep, or waves would come over whoever stands there.
    waded = maximum_filter((depth > 0) & (depth < WADED), size=5)
    depth = np.where(waded & (depth > STEEP_BESIDE_WADED), WADED, depth)[::2, ::2]
    least, greatest = SEA_DEPTHS
    return np.rint((np.clip(depth, least, greatest) - least) / (greatest - least) * 255).astype(np.uint8)


def walked_place(x, z):
    return max(abs(x), abs(z)) < HALF


def walked(fall):
    """Whether a fall comes down on the ground that is walked on."""
    return walked_place(fall.x, fall.z)


def fall_rows(layout, heights, pool, around, around_faces):
    """The falls as the pack holds them (ADR-084), in the game's axes: the middle of the lip the water comes over as
    x, y and z, the level direction along it, the level direction the water goes, half its width, how far out it lands
    and how high that is. The far fall is one, and the near one is as many as FALL_PARTS has."""
    tree, rows = BVHTree.FromPolygons(around.tolist(), around_faces.tolist()), []
    for fall in layout.falls:
        (tx, tz), (nx, nz) = fall_axes(fall, layout.hub)
        place = lambda u, v: (fall.x + tx * u + nx * v, fall.z + tz * u + nz * v)
        if walked(fall):
            brink, foot = near_brink(fall, heights, layout), pool - WATER_DEPTH
            rise = brink - foot
            for u, v, half, run, start, end in FALL_PARTS:
                x, z = place(u, v)
                rows.append((x, foot + rise * start, z, tx, tz, -nx, -nz, half, run, foot + rise * end))
            continue
        lip, run = FAR_BRINK, 2 * FAR_BRINK + 2.0
        brink, foot = (tree.ray_cast((*place(0.0, v), 2000.0), (0, 0, -1))[0].z for v in (lip, lip - run))
        x, z = place(0.0, lip)
        rows.append((x, brink, z, tx, tz, -nx, -nz, fall.half_width, run, foot))
    return np.array(rows, "<f4").reshape(-1, 10)


def near_brink(fall, heights, layout):
    """How high the water stands where it comes over a fall on the ground of the heights."""
    (tx, tz), (nx, nz) = fall_axes(fall, layout.hub)
    spots = np.array([(fall.x + tx * u + nx * 3.5, fall.z + tz * u + nz * 3.5) for u in (-fall.half_width, 0, fall.half_width)])
    return float(land.surface(*np.clip(spots, -HALF, HALF).T, heights)[0].max()) + 0.25


def make_river(heights, water, layout):
    """River: the water on the walked ground, with the falls that feed it, standing still. Layout.blend and the pictures
    show it. The game draws the facets of flow_river (ADR-106)."""
    stand, dice = start_piece("River"), np.random.default_rng(seed_of("River"))
    middle, forward = water[:, :2], np.gradient(water[:, :2], axis=0)
    forward /= np.linalg.norm(forward, axis=1, keepdims=True)
    across, reach = np.stack([-forward[:, 1], forward[:, 0]], axis=1), water[:, 2:3] + BANK_METERS - 0.5
    # Five lines along the river. The outer two lie under the banks.
    rows = [np.column_stack([middle + across * (reach * share + (dice.uniform(-1, 1, (len(water), 1)) if abs(share) < 1 else 0)), water[:, 3]])
            for share in (-1.0, -0.36, 0.0, 0.36, 1.0)]
    ends = [np.column_stack([middle[n:][:1] + way * forward[n] * (reach[n] * 0.8), water[n:, 3][:1]]) for n, way in ((0, -1), (-1, 1))]
    corners, faces = triangulate(np.concatenate([*rows, *ends]))
    # Only what is not wholly under the ground is kept.
    inside = np.clip(corners[faces], -HALF, HALF)
    shares = np.array([(a, b, 4 - a - b) for a in range(5) for b in range(5 - a)]) / 4
    spots = np.einsum("sk,fkc->fsc", shares, inside)
    shown = (land.surface(spots[..., 0].ravel(), spots[..., 1].ravel(), heights)[0].reshape(spots.shape[:2]) < spots[..., 2]).any(axis=1)
    away, part = line_distance(*corners[faces].mean(axis=1)[:, :2].T, middle)
    faces = faces[shown & (away < np.interp(part, np.arange(len(water)), reach[:, 0]))]
    pale = dice.random(len(faces)) < 0.18
    stand("Water", corners, faces[~pale], "River")
    stand("Pale water", corners, faces[pale], "RiverLight")
    for number, fall in enumerate(layout.falls):
        if walked(fall):
            stand_near_fall(stand, f"Fall {number}", fall, heights, layout)
    bpy.context.view_layer.update()
    save(RIVER)
    _, triangles, remarks = addon.export_piece(RIVER.with_suffix(".cmo"))
    return triangles, remarks


def stand_near_fall(stand, name, fall, heights, layout):
    """The stream that feeds a fall, level, from behind its lip to the edge of the heights. The falling water itself is
    not modelled: it moves, and the game makes it (ADR-084)."""
    (tx, tz), (nx, nz) = fall_axes(fall, layout.hub)
    place = lambda u, v, y: (fall.x + tx * u + nx * v, fall.z + tz * u + nz * v, y)
    brink, wide = near_brink(fall, heights, layout), fall.half_width
    edge = (HALF - fall.z) / nz if abs(nz) > 0.5 else 12.0
    stand(f"{name} RiverLight", [place(-wide, 1.5, brink), place(wide, 1.5, brink), place(wide, edge, brink), place(-wide, edge, brink)],
          [(0, 1, 2), (0, 2, 3)], "RiverLight")


# ---- the river as it flows (ADR-106)


FLOW_CELL = 0.5  # how large the facets of the river are, and the cells its flow is worked out on
STREAM_CELL = 1.0  # and those of the stream on top of the cliff, which is seen from afar
UNDER_BANK_METERS = 1.6  # how far the surface goes on under the bank, so that no gap opens where the two meet
RIVER_METERS_PER_SECOND = 2.1  # how fast it is where it is as wide as it mostly is
FASTEST_METERS_PER_SECOND = 4.5  # and nowhere faster, or its foam would tear
STREAM_METERS_PER_SECOND = 2.5


def steps(outward):
    """The slope of a field that is nothing but a number outside: over both neighbors, or over the one there is."""
    slope = []
    for axis in (1, 0):
        before, after = np.roll(outward, 1, axis), np.roll(outward, -1, axis)
        one = np.where(np.isnan(after), outward - before, after - outward)
        slope.append(np.nan_to_num(np.where(np.isnan(before) | np.isnan(after), one, (after - before) / 2)))
    return slope


def flow_river(corners, faces, water, falls, solids):
    """The river's surface as facets that know how the water runs through them. Gives corners, each as x, z, the height of
    the water, how deep it looks, the way it flows as meters a second along x and z, and how much foam it carries, and
    triangles as numbers of corners.

    The flow is that of water that neither piles up nor turns in circles: it has a potential, one at the falls and zero
    at the river's end, and runs around every rock in its way.
    """
    near = [fall for fall in falls if walked_place(fall[0], fall[2])]
    reach = float(water[:, 2].max()) + BANK_METERS
    low, high = water[:, :2].min(axis=0) - reach, water[:, :2].max(axis=0) + reach
    across, up = (np.ceil((high - low) / FLOW_CELL)).astype(int) + 1
    # Every other row is moved by half a cell, and every corner a little, so that no line runs through the facets.
    columns, rows = np.meshgrid(np.arange(across), np.arange(up))
    dice = np.random.default_rng(seed_of("Flow"))
    x = low[0] + (columns + 0.5 * (rows % 2) + dice.uniform(-0.25, 0.25, columns.shape)) * FLOW_CELL
    z = low[1] + (rows + dice.uniform(-0.25, 0.25, columns.shape)) * FLOW_CELL
    # The middle of the river, fine enough that the nearest point of it says how high the water stands.
    fine = np.linspace(0, len(water) - 1, 40 * len(water))
    middle = np.column_stack([np.interp(fine, np.arange(len(water)), water[:, n]) for n in range(4)])
    away, nearest = cKDTree(middle[:, :2]).query(np.column_stack([x.ravel(), z.ravel()]))
    away, nearest = away.reshape(x.shape), nearest.reshape(x.shape)
    level = middle[nearest, 3]
    tree = BVHTree.FromPolygons(corners.tolist(), faces.tolist())
    maybe = away < middle[nearest, 2] + BANK_METERS
    ground = np.full(x.shape, 1000.0)
    for spot in zip(*np.nonzero(maybe)):
        hit = tree.ray_cast((x[spot], z[spot], 1000.0), (0, 0, -1))[0]
        ground[spot] = hit.z if hit else 1000.0
    wet = level - ground > 0.02
    for sx, sy, sz, half, tall, _, _ in solids:
        wet &= (np.hypot(x - sx, z - sz) > half * 1.12) | (sy + tall < level)
    # One water: what the first fall lands in, and all that hangs together with it.
    great = near[0]
    landing = lambda fall: (fall[0] + fall[5] * fall[8], fall[2] + fall[6] * fall[8])
    parts, _ = label(wet)
    wet = parts == parts[np.unravel_index(np.argmin(np.where(wet, np.hypot(x - landing(great)[0], z - landing(great)[1]), np.inf)), x.shape)]

    # How far each corner is from the line a fall lands on, for the falls that end in the pool.
    lands = []
    for fall in near:
        if abs(fall[9] + WATER_DEPTH - water[0, 3]) < 0.5:
            fx, fz = landing(fall)
            along = np.maximum(np.abs((x - fx) * fall[3] + (z - fz) * fall[4]) - fall[7], 0)
            lands.append((along, (x - fx) * fall[5] + (z - fz) * fall[6]))
    source = wet & np.any([(along <= 0) & (np.abs(out) < 1.0) for along, out in lands], axis=0)
    drain = wet & (nearest > len(middle) - 12) & (away < 6.0)
    fixed = source | drain
    number = np.cumsum(wet).reshape(wet.shape) - 1
    count, first, second = int(wet.sum()), [], []
    for a, b in (((slice(None), slice(None, -1)), (slice(None), slice(1, None))), ((slice(None, -1),), (slice(1, None),))):
        both = wet[a] & wet[b]
        first += [number[a][both], number[b][both]]
        second += [number[b][both], number[a][both]]
    first, second = np.concatenate(first), np.concatenate(second)
    held = fixed[wet]
    open_ = ~held[first]
    joins = np.bincount(first, minlength=count).astype(float)
    matrix = csr_matrix((np.concatenate([-np.ones(open_.sum()), np.where(held, 1.0, joins + 1e-9)]),
                         (np.concatenate([first[open_], np.arange(count)]), np.concatenate([second[open_], np.arange(count)]))), (count, count))
    potential = np.full(x.shape, np.nan)
    potential[wet] = spsolve(matrix.tocsc(), source[wet].astype(float))
    flow_x, flow_z = (-slope for slope in steps(potential))
    speed = np.hypot(flow_x, flow_z)
    scale = RIVER_METERS_PER_SECOND / np.median(speed[wet & (middle[nearest, 2] < water[:, 2].min() + 1.0)])
    scale = scale * np.minimum(1, FASTEST_METERS_PER_SECOND / np.maximum(speed * scale, 1e-6))
    flow_x, flow_z, speed = flow_x * scale, flow_z * scale, speed * scale

    bank = distance_transform_edt(wet) * FLOW_CELL
    run = np.maximum(np.hypot(np.gradient(middle[:, 0]), np.gradient(middle[:, 1])), 1e-6)
    falling = gaussian_filter(-np.gradient(middle[:, 3]) / run, 12)[nearest]
    # Foam: where the river runs downhill, where it is fast, along the banks, where the falls land, and behind rocks.
    foam = 0.36 * np.clip(falling / 0.16, 0, 1) + 0.10 * np.clip((speed - 1.6) / 2.5, 0, 1) + 0.20 * np.exp(-bank / 0.55)
    for along, out in lands:
        apart = np.hypot(along, np.where(out > 0, out * 0.75, out))
        foam = np.maximum(foam, 1.15 * np.exp(-apart / 2.4) + 0.36 * np.exp(-apart / 11))
    for sx, sy, sz, half, tall, _, _ in solids:
        distance = np.hypot(x - sx, z - sz)
        close = wet & (distance < half * 1.5 + 2)
        if tall > 3.0 or not close.any():
            continue  # a column, or a rock on land
        ux, uz = flow_x[close].mean(), flow_z[close].mean()
        length = max(math.hypot(ux, uz), 1e-6)
        ux, uz = ux / length, uz / length
        behind_it, beside_it = (x - sx) * ux + (z - sz) * uz, np.abs((z - sz) * ux - (x - sx) * uz)
        tail = 0.72 * np.exp(-np.maximum(behind_it, 0) / (half * 3.6)) * np.exp(-((beside_it - half * 0.66) / (0.5 * half + 0.08 * np.maximum(behind_it, 0))) ** 2)
        foam = np.maximum(foam, np.where(behind_it > 0, tail, 0.75 * np.exp(-((distance - half * 1.1) / 0.4) ** 2)))
    foam, flow_x, flow_z = gaussian_filter(foam, 0.7), gaussian_filter(flow_x, 1), gaussian_filter(flow_z, 1)
    deep = np.where(wet, np.maximum(level - ground, 0) + 0.09 * bank, 0.0)
    kept = distance_transform_edt(~wet) * FLOW_CELL < UNDER_BANK_METERS
    table = np.stack([x, z, level, deep, flow_x, flow_z, foam], axis=-1)
    parts = [grid_facets(table, kept, wet)]

    # On top of the cliff each part of the fall has a stream that comes to its lip, from the edge of the heights.
    brink = max(fall[1] for fall in near)
    for fall in near:
        if brink - fall[1] > 3.0:
            continue
        ox, oz = -fall[5], -fall[6]
        far = (HALF - fall[2]) / oz if abs(oz) > 0.5 else 12.0
        u, v = np.meshgrid(np.linspace(-fall[7], fall[7], int(2 * fall[7] / STREAM_CELL) + 2), np.linspace(0.0, far, int(far / STREAM_CELL) + 1))
        height = fall[1] + (brink - fall[1]) * smooth(3.0, 8.0, v)
        stream = np.stack([fall[0] + fall[3] * u + ox * v, fall[2] + fall[4] * u + oz * v, height, np.full(u.shape, 0.4),
                           np.full(u.shape, -ox * STREAM_METERS_PER_SECOND), np.full(u.shape, -oz * STREAM_METERS_PER_SECOND), 0.15 + 0.25 * np.exp(-v / 2)], axis=-1)
        parts.append(grid_facets(stream, np.ones(u.shape, bool), np.ones(u.shape, bool)))
    starts = np.cumsum([0] + [len(table) for table, _ in parts])
    return np.concatenate([table for table, _ in parts]), np.concatenate([triangles + start for (_, triangles), start in zip(parts, starts)])


def grid_facets(table, kept, wet):
    """The two triangles of every cell of a grid whose corners are all kept, if one of a triangle's corners is wet."""
    up, across = kept.shape
    number = np.arange(up * across).reshape(up, across)
    a, b, c, d = number[:-1, :-1], number[:-1, 1:], number[1:, :-1], number[1:, 1:]
    odd = (np.arange(up - 1) % 2 == 1)[:, None]  # an odd row stands to the right, so its cells are cut the other way
    first = np.where(odd[..., None], np.stack([a, d, b], -1), np.stack([a, c, b], -1))
    second = np.where(odd[..., None], np.stack([a, c, d], -1), np.stack([b, c, d], -1))
    triangles = np.concatenate([first.reshape(-1, 3), second.reshape(-1, 3)])
    triangles = triangles[kept.ravel()[triangles].all(axis=1) & wet.ravel()[triangles].any(axis=1)]
    used, places = np.unique(triangles, return_inverse=True)
    return table.reshape(-1, table.shape[-1])[used], places.reshape(-1, 3)


# ---- the rock at the near fall (ADR-105)


# The near fall comes down in parts. For each: how far along the brink its middle is, how far back its lip lies, half its
# width, how far out it lands, and where between the pool at 0 and the brink at 1 it starts and lands.
FALL_PARTS = (
    (-2.0, 0.6, 7.0, 5.4, 1.0, 0.0),  # the great one, in one leap
    (-16.3, 0.0, 3.6, 3.2, 0.96, 0.52), (-17.6, -3.4, 4.6, 3.6, 0.53, 0.0),  # to its left over one ledge
    (11.6, 0.2, 3.4, 2.8, 0.98, 0.69), (12.8, -2.8, 3.8, 2.8, 0.70, 0.31), (14.0, -5.8, 4.6, 2.8, 0.32, 0.0),  # to its right over two
    (-27.6, -2.7, 0.8, 1.9, 0.97, 0.52), (22.0, -2.9, 0.7, 1.8, 0.96, 0.44))  # and a thread at each end
COLUMN_METERS = 1.55  # from the middle of a column to its corners
# The columns stand in blocks: from where to where along the brink, from where to where behind it, how high they reach on
# the same scale, and how many meters lower or higher than that one of them may be.
COLUMN_BLOCKS = (
    (-10.0, 5.6, 1.4, 8.0, 0.985, 0.1),  # behind the great fall
    (-21.0, -12.0, 1.2, 8.0, 0.945, 0.1), (-22.5, -12.6, -3.1, 1.0, 0.52, 0.3),  # and behind the others, with their ledges
    (7.6, 15.4, 1.2, 8.0, 0.965, 0.1), (8.4, 17.6, -2.2, 1.0, 0.69, 0.3), (9.0, 19.4, -5.1, -2.6, 0.31, 0.3),
    (-11.8, -10.2, -1.4, 9.0, 1.05, 0.8), (5.6, 7.0, -1.2, 9.0, 1.07, 0.8),  # the noses that part them
    (-38.0, -30.0, -1.4, 8.0, 1.01, 2.6), (-29.4, -26.0, -1.0, 8.0, 0.975, 0.1), (-24.8, -21.8, -1.4, 8.0, 1.01, 2.6),
    (16.0, 19.6, -1.6, 8.0, 1.01, 2.8), (20.6, 23.4, -1.2, 8.0, 0.965, 0.1), (25.0, 33.0, -1.6, 8.0, 1.01, 2.8),  # the sides, lower toward the front
    (-42.0, -29.4, -4.6, -2.0, 0.56, 4.5), (24.0, 35.0, -4.8, -2.0, 0.49, 4.5),
    (-30.3, -24.8, -5.2, -2.6, 0.52, 0.3), (20.6, 23.4, -5.2, -2.6, 0.44, 0.3),  # and in them the ledges that the threads land on
    (-39.0, -29.0, -7.4, -5.0, 0.23, 3.0), (24.0, 33.0, -7.6, -5.0, 0.20, 3.0))
# The boulders: along the brink, behind it, how wide to either side, and how high above the water. First those in the pool.
FALL_BOULDERS = (
    (-9.6, -8.4, 1.5, 1.6), (6.4, -8.8, 1.7, 1.8), (-12.4, -11.4, 1.0, 0.9), (9.8, -12.2, 1.1, 1.0), (-23.8, -9.7, 1.4, 1.4),
    (20.8, -10.0, 1.5, 1.5), (-4.0, -15.6, 0.8, 0.55))
# And those in the river: how far down it, how far to the left of its middle as a share of half its width, and the same sizes.
RIVER_BOULDERS = ((24.0, 0.5, 0.9, 0.65), (36.0, -0.5, 0.8, 0.55), (39.0, 0.35, 1.1, 0.8), (54.0, -0.45, 1.0, 0.7), (63.0, 0.5, 0.8, 0.65),
                  (76.0, -0.35, 0.9, 0.65), (86.0, 0.45, 1.0, 0.7), (100.0, -0.5, 1.1, 0.8), (108.0, 0.3, 0.9, 0.65), (121.0, 0.5, 1.2, 0.9),
                  (130.0, -0.4, 1.1, 0.8))
WET_WITHIN = 22.0  # this far from the fall's middle along the brink its rock is wet, which is darker


def prism(x, z, reach, low, high, dice, sides=6, turn=None, lean=0.05):
    """A column with an uneven outline and a cut top. Gives its corners and its triangles, which face outward. It has no underside."""
    turn = dice.uniform(0, math.tau) if turn is None else turn
    angle, out = turn + np.arange(sides) * math.tau / sides, reach * dice.uniform(0.88, 1.12, sides)
    px, pz = x + out * np.cos(angle), z + out * np.sin(angle)
    slope = dice.uniform(-1, 1, 2) * lean
    top = high + (px - x) * slope[0] + (pz - z) * slope[1]
    corners = np.concatenate([np.column_stack([px, pz, np.full(sides, low)]), np.column_stack([px, pz, top]), [(x, z, high)]])
    faces = []
    for n in range(sides):
        after = (n + 1) % sides
        faces += [(n, after, sides + after), (n, sides + after, sides + n), (sides + n, sides + after, 2 * sides)]
    return corners, faces


def turned_box(x, z, reach, low, high, turn):
    """A box that stops people and shots where a prism stands, as the pack holds it: its middle, its half sizes and its yaw."""
    half = reach * 0.88  # the columns of a row stand 1.74 of this apart, so that no shot goes between two
    return x, (low + high) / 2, z, half, (high - low) / 2, half, turn


def make_fall_rock(heights, water, layout):
    """FallRock: the columns that the near fall comes down between, and the boulders in its pool and in the river. Gives
    their solids, the number of triangles and the remarks."""
    stand, dice, solids = start_piece("FallRock"), np.random.default_rng(seed_of("FallRock")), []
    parts = {"WetRock": [], "DarkRock": []}
    for fall in (fall for fall in layout.falls if walked(fall)):
        (tx, tz), (nx, nz) = fall_axes(fall, layout.hub)
        place = lambda u, v: (fall.x + tx * u + nx * v, fall.z + tz * u + nz * v)
        pool, foot = float(water[0, 3]), float(water[0, 3]) - WATER_DEPTH
        rise = near_brink(fall, heights, layout) - foot
        for first, last, front, back, share, uneven in COLUMN_BLOCKS:
            for row, v in enumerate(np.arange(front, back + 0.01, COLUMN_METERS * 1.5)):
                for u in np.arange(first + (COLUMN_METERS * 0.87 if row % 2 else 0.0), last + 0.01, COLUMN_METERS * 1.74):
                    high = foot + rise * share + dice.uniform(-uneven, 0.35 * uneven) - (dice.uniform(0, uneven) if row == 0 else 0.0)
                    x, z = place(u + dice.uniform(-0.15, 0.15), v)
                    # The corners point along the brink's normal, so that the rows close.
                    turn = math.atan2(nz, nx)
                    parts["WetRock" if abs(u) < WET_WITHIN else "DarkRock"].append(prism(x, z, COLUMN_METERS * 1.02, foot - 1.5, high, dice, turn=turn))
                    solids.append(turned_box(x, z, COLUMN_METERS, foot - 1.5, high, math.atan2(nx, nz)))
        boulders = [(*place(u, v), reach, high, pool) for u, v, reach, high in FALL_BOULDERS]
        run = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(water[:, :2], axis=0).T))])
        forward = np.gradient(water[:, :2], axis=0)
        forward /= np.linalg.norm(forward, axis=1, keepdims=True)
        for down, side, reach, high in RIVER_BOULDERS:
            x, z, half, level, fx, fz = (np.interp(down, run, column) for column in (*water.T, *forward.T))
            boulders.append((x - fz * side * half, z + fx * side * half, reach, high, level))
        for x, z, reach, high, level in boulders:
            turn = dice.uniform(0, math.tau)
            parts["WetRock"].append(prism(x, z, reach, level - 1.2, level + high, dice, turn=turn, lean=0.3))
            parts["WetRock"].append(prism(x + reach * 0.8, z - reach * 0.3, reach * 0.6, level - 1.2, level + high * 0.45, dice, sides=5, lean=0.3))
            solids.append(turned_box(x, z, reach, level - 1.2, level + high, -turn))
    for material, prisms in parts.items():
        starts = np.cumsum([0] + [len(corners) for corners, _ in prisms])
        stand(material, np.concatenate([corners for corners, _ in prisms]),
              np.concatenate([np.array(faces) + start for (_, faces), start in zip(prisms, starts)]), material)
    bpy.context.view_layer.update()
    save(FALL_ROCK)
    _, triangles, remarks = addon.export_piece(FALL_ROCK.with_suffix(".cmo"))
    remarks += addon.put_in_assets("Sites", {"FallRock.cmo": FALL_ROCK.with_suffix(".cmo").read_bytes()})
    return np.array(solids, "<f4").reshape(-1, 7), triangles, remarks


# ---- showing the result among the lines


def show_in_layout():
    """Layout.blend shows the land as it was built last, linked from the files it was built into."""
    bpy.ops.wm.open_mainfile(filepath=str(LAYOUT))
    shown = addon.collection("Built")
    missing = [part for part in ((LANDSCAPE, "Land", 0.0), (FAR_LAND, "FarLand", math.pi), (RIVER, "River", math.pi))
               if f"Built {part[1]}" not in shown.objects]
    if not missing:
        return
    for path, name, turn in missing:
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
    built, water = make_heights(layout)
    heights = update_ground(built, layout)
    _, _, found = addon.export_ground()
    print("Landscape.ground: " + ("; ".join(found) or "everything is as the brief asks"))
    corners, faces = make_facets(heights, layout)
    edge = corners[np.maximum(np.abs(corners[:, 0]), np.abs(corners[:, 1])) == HALF]
    plants = place_plants(corners, faces, layout)
    around_corners, around_faces, walked = make_land_around(edge, layout)
    far_trees = place_far_woods(around_corners, around_faces[~walked], layout)
    hills = place_hill_woods(around_corners, around_faces[walked], layout)
    plants = np.concatenate([plants, hills, far_trees])
    # The facets of the heights first, as they always were, then those of the land around them out to where it is walked.
    faces = np.concatenate([faces, around_faces[walked] + len(corners)])
    corners = np.concatenate([corners, around_corners])
    sea = sea_depths(corners, np.concatenate([faces, around_faces[~walked] + len(corners) - len(around_corners)]))
    solids, triangles, remarks = make_fall_rock(heights, water, layout)
    print(f"FallRock.cmo: {triangles} triangles, {len(solids)} solids; " + ("; ".join(remarks) or "everything is as the brief asks"))
    falls = fall_rows(layout, heights, water[0, 3], around_corners, around_faces)
    flow = flow_river(corners, faces, water, falls, solids)
    print(f"The river: {len(flow[1])} facets with {len(flow[0])} corners")
    found = export_pack(corners, faces, plants, falls, water, sea, solids, flow)
    trees = int(np.isin(plants[:, 0], [PLANTS.index(name) for name in pieces.TREES]).sum())
    print(f"Landscape.pack: {len(faces)} facets, {trees} trees, {len(plants) - trees - len(far_trees)} tufts of grass and "
          f"{len(far_trees)} far trees, a sea of {np.mean(sea == 255):.0%} deep water; "
          + ("; ".join(found) or "the game's project lists it"))
    triangles, found = export_far_land(around_corners, around_faces, walked, layout)
    print(f"FarLand.cmo: {triangles} triangles; " + ("; ".join(found) or "everything is as the brief asks"))
    triangles, found = make_river(heights, water, layout)
    print(f"River.cmo: {triangles} triangles; " + ("; ".join(found) or "everything is as the brief asks"))
    show_in_layout()


if __name__ == "__main__":
    main()
