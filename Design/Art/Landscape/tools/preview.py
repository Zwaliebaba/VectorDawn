"""Draws the map of the ground the game has now, and measures it.

    python3 preview.py [output directory]

The water is read from River.cmo. Needs numpy and Pillow. Left-handed like the game: +X right, +Y up, +Z forward (north on the map).
"""

import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

from landform import HALF, HUB_RADIUS, PAD_RADIUS, TOWER_METERS, corner, read_ground, read_places, sees, surface, walk_meters, walkable

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "Model" / "tools"))
import cmo_io  # noqa: E402

RIVER = Path(__file__).resolve().parents[2] / "Site" / "River.cmo"
SUN = np.array([-0.5, 0.72, 0.48]) / np.linalg.norm([-0.5, 0.72, 0.48])  # from the upper left, as maps have it
SIZE = 1024
SCALE = SIZE / (2 * HALF)


def water_levels():
    """How high the river stands at every pixel of the map, and very low where there is none. Upright faces are left out."""
    levels = Image.new("F", (SIZE, SIZE), -1000.0)
    model, draw = cmo_io.read_cmo(str(RIVER))[0], ImageDraw.Draw(levels)
    index = model["ibs"][0].astype(int)
    points, up = model["vbs"][0]["p"][index].reshape(-1, 3, 3), model["vbs"][0]["n"][index].reshape(-1, 3, 3)[:, 0, 1]
    for corners, facing in zip(points, up):
        if facing > 0.8:
            draw.polygon([((HALF - x) * SCALE, (HALF - z) * SCALE) for x, _, z in corners], fill=float(corners[:, 1].mean()))
    return np.array(levels)


def draw_map(path, heights, places, open_corners):
    axis = (np.arange(SIZE) + 0.5) / SCALE - HALF
    x, z = np.meshgrid(axis, axis[::-1])
    level, gx, gz = surface(x, z, heights)
    lit = np.clip((-gx * SUN[0] + SUN[1] - gz * SUN[2]) / np.sqrt(gx * gx + gz * gz + 1), 0, 1)
    color = np.array([143, 140, 136.0]) * (0.3 + 0.8 * lit)[..., None]
    row, column = np.rint((z + HALF) * (len(heights) - 1) / (2 * HALF)).astype(int), np.rint((x + HALF) * (len(heights) - 1) / (2 * HALF)).astype(int)
    blocked = ~open_corners[row, column]
    color[blocked] = color[blocked] * 0.55 + np.array([110, 40, 34.0]) * 0.45
    color[water_levels() > level] = (74, 130, 160)
    picture = Image.fromarray(np.clip(color, 0, 255).astype(np.uint8))
    draw = ImageDraw.Draw(picture)
    for name, (px, pz, _) in places.items():
        cx, cy = (px + HALF) * SCALE, (HALF - pz) * SCALE
        kind = name.split(".")[0]
        if kind == "Fabricator":
            draw.rectangle([cx - 9, cy - 9, cx + 9, cy + 9], fill=(235, 240, 245), outline=(20, 24, 30), width=2)
            draw.text((cx, cy + 14), "fabricator", fill=(255, 255, 255), anchor="ma", font_size=15)
            continue
        r = (HUB_RADIUS if kind == "Hub" else PAD_RADIUS) * SCALE
        draw.ellipse([cx - r, cy - r, cx + r, cy + r], outline=(140, 255, 60) if kind == "Hub" else (235, 240, 245), width=5)
        label = "HUB" if kind == "Hub" else f"pad {int(name[4:])}"
        draw.text((cx, cy), label, fill=(255, 255, 255), anchor="mm", font_size=22, stroke_width=2, stroke_fill=(20, 24, 30))
    draw.line([(850, 1006), (850 + 100 * SCALE, 1006)], fill=(255, 255, 255), width=4)
    draw.text((850 + 50 * SCALE, 1000), "100 m", fill=(255, 255, 255), anchor="ms", font_size=20)
    picture.save(path)


def main():
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parent.parent
    heights, places = read_ground(), read_places()
    open_corners = walkable(heights)
    hub = places["Hub"][:2]
    far = walk_meters(open_corners, hub)
    level = lambda x, z: float(surface(np.array([x]), np.array([z]), heights)[0][0])
    print(f"heights {heights.min():.1f} to {heights.max():.1f} m, walkable {open_corners.mean():.0%}")
    pads = {name: place for name, place in places.items() if name.startswith("Pad")}
    for name, (px, pz, _) in pads.items():
        meters = far[corner(px, pz)]
        seen = sees((hub[0], level(*hub) + 1.7, hub[1]), (px, level(px, pz) + TOWER_METERS, pz), heights)
        print(f"{name}: {meters:.0f} m on foot, {meters / 5.5:.0f} s at a run, tower seen from the hub: {seen}")
    draw_map(out / "map.png", heights, places, open_corners)


if __name__ == "__main__":
    main()
