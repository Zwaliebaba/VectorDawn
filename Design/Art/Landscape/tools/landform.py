"""The sketch of the first piece of land, and the checks that any ground for it has to pass.

It lays down rolling ground, ridges along lines, an edge that rises, and pads and paths that are levelled last. Blender
starts from these heights (Design/Art/Blender), and the checks run again on what was sculpted. Needs numpy only.
Left-handed like the game: +X right, +Y up, +Z forward (north on the map).
"""

import heapq

import numpy as np

CELLS = 256
SPACING = 2.0
HALF = CELLS * SPACING / 2
STEEPEST_DEGREES = 40.0  # a character cannot walk up more than this
SITES_PER_SESSION = 5
TOWER_METERS = 22.0

HUB = (0.0, -185.0, 34.0)
# Where a site can stand: x, z, radius.
PADS = [
    (-165.0, -95.0, 24.0), (150.0, -110.0, 24.0), (-60.0, -45.0, 22.0), (85.0, -5.0, 24.0),
    (-175.0, 60.0, 24.0), (-45.0, 120.0, 26.0), (70.0, 165.0, 24.0), (180.0, 105.0, 24.0),
]
# How high a pad stands above the ground it is cut into.
PAD_LIFT = [0.0, 1.0, 0.0, 2.0, 4.0, 3.0, 8.0, 18.0]
# Where misprints come from: x, z, and the quarter turns of its front, from north to the right.
FABRICATORS = [(-120.0, -27.0, 2), (62.0, 92.0, 0), (88.0, -137.0, 1)]
FABRICATOR_RADIUS = 8.0
# Lines of high ground: points, height, half width at the foot. The gaps between them are the passes.
RIDGES = [
    ([(-256, 5), (-120, 10), (-85, 0)], 19.0, 26.0),
    ([(-20, 30), (25, 55), (120, 45)], 17.0, 26.0),
    ([(-130, 175), (-105, 130), (-110, 75)], 15.0, 24.0),
    ([(35, -130), (75, -75)], 11.0, 20.0),
]
PATHS = [
    [(0, -185), (-60, -120), (-60, -45), (-50, 40), (-45, 120)],
    [(0, -185), (-90, -140), (-165, -95)],
    [(0, -185), (80, -160), (150, -110), (155, -20), (165, 60), (180, 105)],
    [(-60, -45), (20, -30), (85, -5), (150, -110)],
    [(-45, 120), (15, 150), (70, 165), (130, 140), (180, 105)],
    [(-50, 40), (-100, 45), (-175, 60)],
]


def smooth(edge0, edge1, value):
    t = np.clip((value - edge0) / (edge1 - edge0), 0.0, 1.0)
    return t * t * (3 - 2 * t)


def line_distance(x, z, points):
    """The distance to a line of points, and how far along it the nearest point is, from 0 to 1 per segment."""
    best = np.full_like(x, 1e9)
    segment = np.zeros_like(x)
    for index, ((ax, az), (bx, bz)) in enumerate(zip(points, points[1:])):
        dx, dz = bx - ax, bz - az
        t = np.clip(((x - ax) * dx + (z - az) * dz) / (dx * dx + dz * dz), 0, 1)
        d = np.hypot(x - ax - t * dx, z - az - t * dz)
        nearer = d < best
        best = np.where(nearer, d, best)
        segment = np.where(nearer, index + t, segment)
    return best, segment


def make_heights():
    axis = np.linspace(-HALF, HALF, CELLS + 1)
    x, z = np.meshgrid(axis, axis)
    rolling = 2.2 * np.sin(x * 0.035) * np.cos(z * 0.028) + 1.1 * np.sin((x + z) * 0.061 + 1.3) + 0.4 * np.cos(x * 0.13 - z * 0.11)
    height = rolling + 5.0 * smooth(-150, 200, z)
    broken = 2.4 * np.sin(x * 0.21 + 0.7) * np.sin(z * 0.17) + 1.3 * np.sin(x * 0.47 - z * 0.39)
    for points, top, half_width in RIDGES:
        d, _ = line_distance(x, z, points)
        height += (top + broken) * (1 - smooth(half_width * 0.2, half_width, d))
    edge = np.maximum(np.abs(x), np.abs(z)) + 9 * np.sin(x * 0.045 + 1) * np.sin(z * 0.05 + 2) + 5 * np.sin((x - z) * 0.09)
    rim = 30.0 + 11 * np.sin(x * 0.031 + 0.5) * np.sin(z * 0.027 + 1.1) + 2 * broken
    height += rim * smooth(HALF - 46, HALF - 12, edge)
    # Facets of unequal tilt, which is what makes the ground read as cut and not as poured.
    height += np.random.default_rng(1).uniform(-0.35, 0.35, height.shape) * (1 + 3 * smooth(4, 14, height - rolling))

    def level_at(px, pz):
        return float(rolling[int((pz + HALF) / SPACING), int((px + HALF) / SPACING)] + 5.0 * smooth(-150, 200, pz))

    levels = [level_at(px, pz) + lift for (px, pz, _), lift in zip(PADS, PAD_LIFT)]
    known = {(px, pz): level for (px, pz, _), level in zip(PADS, levels)}
    known[HUB[:2]] = level_at(*HUB[:2])
    for points in PATHS:
        d, along = line_distance(x, z, points)
        # A path climbs evenly between the places it joins, so that a high pad gets a ramp and not a step.
        run = np.cumsum([0.0] + [float(np.hypot(b[0] - a[0], b[1] - a[1])) for a, b in zip(points, points[1:])])
        joins = [n for n, point in enumerate(points) if point in known]
        stops = np.interp(run, run[joins], [known[points[n]] for n in joins])
        wanted = np.interp(along, np.arange(len(points)), stops)
        weight = 1 - smooth(5.0, 17.0, d)
        height = height * (1 - weight) + wanted * weight
    for (px, pz, radius), level in [*zip(PADS, levels), (HUB, known[HUB[:2]])]:
        weight = 1 - smooth(radius, radius + 16.0, np.hypot(x - px, z - pz))
        height = height * (1 - weight) + level * weight
    for px, pz, _ in FABRICATORS:
        level = float(height[int((pz + HALF) / SPACING), int((px + HALF) / SPACING)])
        weight = 1 - smooth(FABRICATOR_RADIUS, FABRICATOR_RADIUS + 8.0, np.hypot(x - px, z - pz))
        height = height * (1 - weight) + level * weight
    return height


HEIGHTS = make_heights()


def triangle(x, z):
    """Which cell and which of its two triangles a point is over. The split is the game's (ADR-008)."""
    u = np.clip((x + HALF) / SPACING, 0, CELLS - 1e-4)
    v = np.clip((z + HALF) / SPACING, 0, CELLS - 1e-4)
    i, j = u.astype(np.int32), v.astype(np.int32)
    return i, j, u - i, v - j


def surface(x, z, heights=None):
    """The height under a point, and how steeply it rises along X and Z."""
    heights = HEIGHTS if heights is None else heights
    i, j, u, v = triangle(x, z)
    a, b, c, d = heights[j, i], heights[j, i + 1], heights[j + 1, i], heights[j + 1, i + 1]
    right = u >= v
    gx = np.where(right, b - a, d - c)
    gz = np.where(right, d - b, c - a)
    return a + gx * u + gz * v, gx / SPACING, gz / SPACING


def walkable(heights=None):
    """Which cells a character can stand and walk on."""
    heights = HEIGHTS if heights is None else heights
    a, b, c, d = heights[:-1, :-1], heights[:-1, 1:], heights[1:, :-1], heights[1:, 1:]
    steepest = np.maximum(np.hypot(b - a, d - b), np.hypot(d - c, c - a)) / SPACING
    return np.degrees(np.arctan(steepest)) <= STEEPEST_DEGREES


def walk_meters(open_cells, hub=None):
    """How far every open cell is from the hub on foot, over the eight neighbors."""
    hub = hub or HUB[:2]
    start = (int((hub[1] + HALF) / SPACING), int((hub[0] + HALF) / SPACING))
    far = np.full(open_cells.shape, np.inf)
    far[start] = 0
    queue = [(0.0, start)]
    while queue:
        meters, (j, i) = heapq.heappop(queue)
        if meters > far[j, i]:
            continue
        for dj in (-1, 0, 1):
            for di in (-1, 0, 1):
                nj, ni = j + dj, i + di
                if (dj or di) and 0 <= nj < CELLS and 0 <= ni < CELLS and open_cells[nj, ni]:
                    further = meters + SPACING * float(np.hypot(dj, di))
                    if further < far[nj, ni]:
                        far[nj, ni] = further
                        heapq.heappush(queue, (further, (nj, ni)))
    return far


def sees(from_point, to_point, heights=None):
    a, b = np.array(from_point), np.array(to_point)
    t = np.linspace(0.005, 0.995, 800)[:, None]
    points = a + (b - a) * t
    return bool(np.all(surface(points[:, 0], points[:, 2], heights)[0] < points[:, 1]))
