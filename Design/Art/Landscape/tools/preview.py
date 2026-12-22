"""Draws the proposed proving ground of Design/04-first-outing.md: a map, and the view from the hub.

This is a sketch to judge a layout by, and not the game's terrain, which is sculpted in an editor. The
ground itself and its checks are in landform.py.

    python3 preview.py [output directory] [session seed]

Needs numpy and Pillow. Left-handed like the game: +X right, +Y up, +Z forward (north on the map).
"""

import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

from kits import footprint
from landform import (CELLS, FABRICATORS, HALF, HEIGHTS, HUB, PADS, PATHS, SITES_PER_SESSION, SPACING, TOWER_METERS, sees, surface, triangle,
                      walk_meters, walkable)
from pieces import HUB as HUB_PIECES
from pieces import KITS, PIECES


def site_boxes(px, pz, rng):
    """One of the kits, turned by quarter turns and mirrored, so that every piece stays on the axes."""
    turn, mirror = int(rng.integers(4)), bool(rng.integers(2))
    ground = float(surface(np.array([px]), np.array([pz]))[0][0])
    placements, _ = list(KITS.values())[int(rng.integers(len(KITS)))]
    boxes = []
    for name, bx, bz, turns in placements:
        width, depth, tall = PIECES[name]
        hw, hd = (depth / 2, width / 2) if turns % 2 else (width / 2, depth / 2)
        if mirror:
            bx = -bx
        for _ in range(turn):
            bx, bz, hw, hd = bz, -bx, hd, hw
        boxes.append((px + bx, pz + bz, hw, hd, ground - 0.5, ground + tall))
    return boxes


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
    for px, pz, _ in FABRICATORS:
        cx, cy = at(px, pz)
        draw.rectangle([cx - 9, cy - 9, cx + 9, cy + 9], fill=(235, 240, 245), outline=(20, 24, 30), width=2)
        draw.text((cx, cy + 14), "fabricator", fill=(255, 255, 255), anchor="ma", font_size=15)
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
    for name, bx, bz, turns in HUB_PIECES:
        x0, z0, x1, z1 = footprint(name, HUB[0] + bx, HUB[1] + bz, turns)
        middle, half = ((x0 + x1) / 2, (z0 + z1) / 2), ((x1 - x0) / 2, (z1 - z0) / 2)
        boxes.append((*middle, *half, hub_level - 0.5, hub_level + PIECES[name][2], lime))
    draw_view(out / "view.png", boxes, (-4, hub_level + 5.0, -196), (24, hub_level + 11.0, 0))


if __name__ == "__main__":
    main()
