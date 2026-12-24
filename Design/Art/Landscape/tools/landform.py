"""The measures of the land, the ground the game has now, and the checks that any ground for it has to pass.

The land is drawn as lines in Layout.blend and built by Design/Art/Blender/build_landscape.py. Needs numpy only.
Left-handed like the game: +X right, +Y up, +Z forward (north on the map).
"""

import heapq
import struct
from pathlib import Path

import numpy as np

CELLS = 256
SPACING = 2.0
HALF = CELLS * SPACING / 2
STEEPEST_RISE = 0.839  # for each meter: a character cannot walk up more than this, 40 degrees (Tuning.h)
TOWER_METERS = 22.0
PAD_COUNT, FABRICATOR_COUNT = 8, 3
HUB_RADIUS, PAD_RADIUS, FABRICATOR_RADIUS = 34.0, 24.0, 8.0
ASSETS = Path(__file__).resolve().parents[4] / "VectorDawn" / "Assets" / "Landscape"


def read_ground():
    """The heights of the game's ground, as rows along +Z of samples along +X."""
    content = (ASSETS / "Landscape.ground").read_bytes()
    letters, version, across, up, *_, lowest, step = struct.unpack_from("<4sIII5f", content)
    if (letters, version, across, up) != (b"VDGR", 1, CELLS + 1, CELLS + 1):
        raise ValueError("Landscape.ground is not a ground of this size")
    return np.frombuffer(content, "<u2", offset=36).reshape(up, across) * float(step) + lowest


def read_places():
    """The markers by name: x, z and the quarter turns of the front."""
    rows = [line.split() for line in (ASSETS / "Landscape.places").read_text(encoding="ascii").splitlines()]
    return {name: (float(x), float(z), int(turns)) for name, x, z, turns in rows}


def on_heights(x, z):
    """Whether a place is on the 512 m that are a grid of heights. The land around them is walked on too, and has places of its own."""
    return max(abs(x), abs(z)) <= HALF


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


def triangle(x, z):
    """Which cell and which of its two triangles a point is over. The split is the game's (ADR-008)."""
    u = np.clip((x + HALF) / SPACING, 0, CELLS - 1e-4)
    v = np.clip((z + HALF) / SPACING, 0, CELLS - 1e-4)
    i, j = u.astype(np.int32), v.astype(np.int32)
    return i, j, u - i, v - j


def surface(x, z, heights):
    """The height under a point, and how steeply it rises along X and Z."""
    i, j, u, v = triangle(x, z)
    a, b, c, d = heights[j, i], heights[j, i + 1], heights[j + 1, i], heights[j + 1, i + 1]
    right = u >= v
    gx = np.where(right, b - a, d - c)
    gz = np.where(right, d - b, c - a)
    return a + gx * u + gz * v, gx / SPACING, gz / SPACING


def corner(x, z):
    """The row and the column of the corner of the grid that is nearest to a point."""
    return min(max(round((z + HALF) / SPACING), 0), CELLS), min(max(round((x + HALF) / SPACING), 0), CELLS)


def walkable(heights):
    """Which corners of the grid can be walked over: those where no triangle is steep, as the game's soldiers have it (ADR-034)."""
    a, b, c, d = heights[:-1, :-1], heights[:-1, 1:], heights[1:, :-1], heights[1:, 1:]
    right_steep = np.hypot(b - a, d - b) > STEEPEST_RISE * SPACING
    left_steep = np.hypot(d - c, c - a) > STEEPEST_RISE * SPACING
    either = right_steep | left_steep
    steep = np.zeros(heights.shape, bool)
    steep[:-1, :-1] |= either  # both triangles of a cell meet in its two corners on the diagonal
    steep[1:, 1:] |= either
    steep[:-1, 1:] |= right_steep
    steep[1:, :-1] |= left_steep
    return ~steep


def walk_meters(open_corners, start):
    """How far every open corner is on foot from a place, over the eight neighbors."""
    far = np.full(open_corners.shape, np.inf)
    first = corner(*start)
    far[first] = 0
    queue = [(0.0, first)]
    while queue:
        meters, (j, i) = heapq.heappop(queue)
        if meters > far[j, i]:
            continue
        for dj in (-1, 0, 1):
            for di in (-1, 0, 1):
                nj, ni = j + dj, i + di
                if (dj or di) and 0 <= nj <= CELLS and 0 <= ni <= CELLS and open_corners[nj, ni]:
                    further = meters + SPACING * float(np.hypot(dj, di))
                    if further < far[nj, ni]:
                        far[nj, ni] = further
                        heapq.heappush(queue, (further, (nj, ni)))
    return far


def sees(from_point, to_point, heights):
    a, b = np.array(from_point), np.array(to_point)
    t = np.linspace(0.005, 0.995, 800)[:, None]
    points = a + (b - a) * t
    return bool(np.all(surface(points[:, 0], points[:, 2], heights)[0] < points[:, 1]))
