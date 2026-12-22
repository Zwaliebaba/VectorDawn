"""Draws the proposed proving ground of Design/04-first-outing.md: a map, and the view from the hub.

This is a sketch to judge the landform by, and not the game's terrain. The recipe below is the part worth
porting: rolling ground, ridges along lines, an edge that rises, pads and paths that are levelled last. It
also checks what the design asks of the landform and prints the answers.

    python3 preview.py [output directory] [session seed]

Needs numpy and Pillow. Left-handed like the game: +X right, +Y up, +Z forward (north on the map).
"""

import heapq
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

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
    return height


HEIGHTS = make_heights()


def triangle(x, z):
    """Which cell and which of its two triangles a point is over. The split is the game's (ADR-008)."""
    u = np.clip((x + HALF) / SPACING, 0, CELLS - 1e-4)
    v = np.clip((z + HALF) / SPACING, 0, CELLS - 1e-4)
    i, j = u.astype(np.int32), v.astype(np.int32)
    return i, j, u - i, v - j


def surface(x, z):
    i, j, u, v = triangle(x, z)
    a, b, c, d = HEIGHTS[j, i], HEIGHTS[j, i + 1], HEIGHTS[j + 1, i], HEIGHTS[j + 1, i + 1]
    right = u >= v
    gx = np.where(right, b - a, d - c)
    gz = np.where(right, d - b, c - a)
    return a + gx * u + gz * v, gx / SPACING, gz / SPACING


def site_boxes(px, pz, rng):
    """One of three layouts, turned by quarter turns and mirrored, so that every box stays on the axes."""
    layouts = [
        [(0, 9, 2, 2, TOWER_METERS), (-9, 2, 4, 0.6, 1.3), (7, 1, 0.6, 4, 1.3), (-4, -8, 3, 0.6, 1.3), (9, -9, 2, 2, 2.6), (-13, 9, 2, 3, 3.5), (13, 9, 3, 2, 3.5)],
        [(-9, 9, 2, 2, TOWER_METERS), (3, 9, 6, 1, 3.5), (12, 1, 1, 5, 3.5), (-3, -1, 3, 0.6, 1.3), (4, -8, 0.6, 3, 1.3), (-12, -6, 2, 2, 2.6)],
        [(0, 0, 2, 2, TOWER_METERS), (-9, 8, 3, 0.6, 1.3), (9, 8, 0.6, 3, 1.3), (-9, -8, 0.6, 3, 1.3), (9, -8, 3, 0.6, 1.3), (0, 14, 4, 1.5, 3.5), (0, -14, 1.5, 1.5, 2.6)],
    ]
    turn, mirror = int(rng.integers(4)), bool(rng.integers(2))
    ground = float(surface(np.array([px]), np.array([pz]))[0][0])
    boxes = []
    for bx, bz, hw, hd, tall in layouts[int(rng.integers(len(layouts)))]:
        if mirror:
            bx = -bx
        for _ in range(turn):
            bx, bz, hw, hd = bz, -bx, hd, hw
        boxes.append((px + bx, pz + bz, hw, hd, ground - 0.5, ground + tall))
    return boxes


def walkable():
    a, b, c, d = HEIGHTS[:-1, :-1], HEIGHTS[:-1, 1:], HEIGHTS[1:, :-1], HEIGHTS[1:, 1:]
    steepest = np.maximum(np.hypot(b - a, d - b), np.hypot(d - c, c - a)) / SPACING
    return np.degrees(np.arctan(steepest)) <= STEEPEST_DEGREES


def walk_meters(open_cells):
    """How far every open cell is from the hub on foot, over the eight neighbors."""
    start = (int((HUB[1] + HALF) / SPACING), int((HUB[0] + HALF) / SPACING))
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


def sees(from_point, to_point):
    a, b = np.array(from_point), np.array(to_point)
    t = np.linspace(0.005, 0.995, 800)[:, None]
    points = a + (b - a) * t
    return bool(np.all(surface(points[:, 0], points[:, 2])[0] < points[:, 1]))


SUN = np.array([-0.5, 0.72, -0.48]) / np.linalg.norm([-0.5, 0.72, -0.48])


def rock(gx, gz, x, z):
    length = np.sqrt(gx * gx + gz * gz + 1)
    lit = np.clip((-gx * SUN[0] + SUN[1] - gz * SUN[2]) / length, 0, 1)
    steep = np.clip((np.degrees(np.arctan(np.hypot(gx, gz))) - 14) / 26, 0, 1)[..., None]
    flat, cliff = np.array([88, 96, 104.0]), np.array([150, 134, 124.0])
    return (flat * (1 - steep) + cliff * steep) * (0.38 + 0.75 * lit)[..., None]


def draw_map(path, chosen, open_cells):
    size = 1024
    axis = (np.arange(size) + 0.5) / size * 2 * HALF - HALF
    x, z = np.meshgrid(axis, axis[::-1])
    _, gx, gz = surface(x, z)
    color = rock(gx, gz, x, z)
    i, j, _, _ = triangle(x, z)
    blocked = ~open_cells[j, i]
    color[blocked] = color[blocked] * 0.55 + np.array([110, 40, 34.0]) * 0.45
    picture = Image.fromarray(np.clip(color, 0, 255).astype(np.uint8))
    draw = ImageDraw.Draw(picture)

    def at(px, pz):
        return (px + HALF) / (2 * HALF) * size, (HALF - pz) / (2 * HALF) * size

    scale = size / (2 * HALF)
    for points in PATHS:
        draw.line([at(*point) for point in points], fill=(214, 200, 170), width=3)
    for index, (px, pz, radius) in enumerate(PADS):
        cx, cy = at(px, pz)
        r = radius * scale
        held = index in chosen
        draw.ellipse([cx - r, cy - r, cx + r, cy + r], outline=(255, 70, 50) if held else (200, 205, 210), width=5 if held else 2)
        if held:
            for bx, bz, hw, hd, _, _ in chosen[index]:
                (x0, y1), (x1, y0) = at(bx - hw, bz - hd), at(bx + hw, bz + hd)
                draw.rectangle([x0, y0, x1, y1], fill=(24, 28, 34), outline=(255, 70, 50))
        draw.text((cx, cy + r + 4), f"pad {index + 1}", fill=(255, 255, 255), anchor="ma", font_size=20)
    cx, cy = at(*HUB[:2])
    r = HUB[2] * scale
    draw.ellipse([cx - r, cy - r, cx + r, cy + r], outline=(140, 255, 60), width=6)
    draw.text((cx, cy), "HUB", fill=(170, 255, 90), anchor="mm", font_size=26)
    draw.line([(850, 985), (850 + 100 * scale, 985)], fill=(255, 255, 255), width=4)
    draw.text((850 + 50 * scale, 978), "100 m", fill=(255, 255, 255), anchor="ms", font_size=20)
    picture.save(path)


def draw_view(path, boxes, eye, look):
    width, height = 1280, 720
    eye = np.array(eye, float)
    forward = np.array(look, float) - eye
    forward /= np.linalg.norm(forward)
    right = np.cross([0, 1, 0], forward)
    right /= np.linalg.norm(right)
    up = np.cross(forward, right)
    px, py = np.meshgrid((np.arange(width) + 0.5) / width * 2 - 1, 1 - (np.arange(height) + 0.5) / height * 2)
    reach = np.tan(np.radians(35))
    ray = forward + px[..., None] * reach * width / height * right + py[..., None] * reach * up
    ray = (ray / np.linalg.norm(ray, axis=-1, keepdims=True)).reshape(-1, 3).astype(np.float32)
    far = np.full(len(ray), np.inf, np.float32)
    alive = np.arange(len(ray))
    t = 0.5
    while t < 640 and len(alive):
        step = max(0.4, t * 0.006)
        points = eye + ray[alive] * (t + step)
        inside = np.max(np.abs(points[:, [0, 2]]), axis=1) < HALF
        under = (surface(points[:, 0], points[:, 2])[0] > points[:, 1]) & inside
        if under.any():
            low, high = np.full(int(under.sum()), t), np.full(int(under.sum()), t + step)
            hit = alive[under]
            for _ in range(7):
                middle = (low + high) / 2
                p = eye + ray[hit] * middle[:, None]
                below = surface(p[:, 0], p[:, 2])[0] > p[:, 1]
                high, low = np.where(below, middle, high), np.where(below, low, middle)
            far[hit] = high
        alive = alive[~under]
        t += step

    sky = np.clip(ray[:, 1:2] * 2.2, 0, 1)
    color = np.array([176, 206, 232.0]) * (1 - sky) + np.array([58, 118, 196.0]) * sky
    ground = np.isfinite(far)
    points = eye + ray[ground] * far[ground, None]
    _, gx, gz = surface(points[:, 0], points[:, 2])
    color[ground] = rock(gx, gz, points[:, 0], points[:, 2])
    glow = np.zeros(len(ray), bool)
    for bx, bz, hw, hd, bottom, top, light in boxes:
        low, high = np.array([bx - hw, bottom, bz - hd]), np.array([bx + hw, top, bz + hd])
        with np.errstate(divide="ignore", invalid="ignore"):
            t0, t1 = (low - eye) / ray, (high - eye) / ray
        enter, leave = np.minimum(t0, t1), np.maximum(t0, t1)
        axis = np.argmax(enter, axis=1)
        near = enter.max(axis=1)
        hit = (near < leave.min(axis=1)) & (near > 0) & (near < far)
        if not hit.any():
            continue
        far[hit] = near[hit]
        p = eye + ray[hit] * near[hit, None]
        side = axis[hit]
        shade = np.where(side == 1, 1.25, np.where(side == 0, 0.8, 1.0))[:, None]
        color[hit] = np.array([50, 56, 66.0]) * shade
        band = top - p[:, 1] < max(0.18, (top - bottom) * 0.10)
        glow[hit] = band
        color[np.flatnonzero(hit)[band]] = light
    seen = np.isfinite(far)
    fog = np.where(seen, 1 - np.exp(-np.where(seen, far, 0) * 0.0013), 0)[:, None]
    fog = np.where(glow[:, None], fog * 0.35, fog)
    color = color * (1 - fog) + np.array([166, 194, 220.0]) * fog
    Image.fromarray(np.clip(color, 0, 255).astype(np.uint8).reshape(height, width, 3)).save(path)


def main():
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parent.parent
    rng = np.random.default_rng(int(sys.argv[2]) if len(sys.argv) > 2 else 7)
    chosen = {int(i): site_boxes(*PADS[i][:2], rng) for i in sorted(rng.choice(len(PADS), SITES_PER_SESSION, replace=False))}
    open_cells = walkable()
    far = walk_meters(open_cells)
    hub_level = float(surface(np.array([HUB[0]]), np.array([HUB[1]]))[0][0])
    print(f"heights {HEIGHTS.min():.1f} to {HEIGHTS.max():.1f} m, walkable {open_cells.mean():.0%}")
    for index, (px, pz, _) in enumerate(PADS):
        meters = far[int((pz + HALF) / SPACING), int((px + HALF) / SPACING)]
        level = float(surface(np.array([px]), np.array([pz]))[0][0])
        seen = sees((HUB[0], hub_level + 1.7, HUB[1]), (px, level + TOWER_METERS, pz))
        print(f"pad {index + 1}: {meters:.0f} m on foot, {meters / 5.5:.0f} s at a run, tower seen from the hub: {seen}")
    near = min(np.hypot(a[0] - b[0], a[1] - b[1]) for n, a in enumerate(PADS) for b in PADS[:n])
    print(f"nearest two pads: {near:.0f} m")
    draw_map(out / "map.png", chosen, open_cells)
    red, lime = np.array([255, 62, 44.0]), np.array([150, 255, 50.0])
    boxes = [(*box, red) for site in chosen.values() for box in site]
    for bx, bz, hw, hd, tall in [(-27, -168, 3, 3, 9), (27, -168, 3, 3, 9), (-32, -190, 4, 6, 5), (32, -190, 4, 6, 5)]:
        boxes.append((bx, bz, hw, hd, hub_level - 0.5, hub_level + tall, lime))
    draw_view(out / "view.png", boxes, (-6, hub_level + 5.0, -206), (24, hub_level + 11.0, 0))


if __name__ == "__main__":
    main()
