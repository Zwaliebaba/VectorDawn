"""The pieces a site is built from, the three kits and the hub, as the art brief (Design/Art/ArtBrief.md) gives them.

    python3 kits.py [output directory]     checks the layouts, draws plans.png and sizes.png

A piece is its solid size: width along X, depth along Z, height, in meters. A placement is the piece, where its
middle stands from the middle of the pad, and how many quarter turns to the right it is turned. +X is right and +Z is up
the plan, and a piece that is not turned has its front toward +Z.
"""

import sys
from pathlib import Path

from PIL import Image, ImageDraw

PIECES = {
    "LowWall": (6.0, 1.2, 1.3), "HighBlock": (4.0, 4.0, 2.6), "GuardHut": (6.0, 4.0, 3.5), "LightTower": (4.0, 4.0, 22.0),
    "RelayHouse": (8.0, 8.0, 6.0), "DepotHall": (14.0, 6.0, 4.5), "Fabricator": (8.0, 6.0, 5.0),
    "PrintHall": (26.0, 16.0, 24.0), "Workshop": (20.0, 8.0, 5.0), "Pylon": (3.0, 3.0, 9.0), "Terminal": (1.2, 0.8, 2.1),
}
KITS = {
    "Relay": ([("RelayHouse", 0, 8, 2), ("LightTower", -11, 10, 0), ("GuardHut", 12, 5, 3), ("LowWall", -8, -1, 0),
               ("LowWall", 4, -4, 0), ("LowWall", -3, -12, 1), ("HighBlock", -13, -7, 0), ("LowWall", 11, -8, 1)], (0, 1.5)),
    "Depot": ([("DepotHall", -2, 11, 2), ("LightTower", 11, 9, 0), ("HighBlock", -13, 2, 0), ("HighBlock", -5, -8, 0),
               ("LowWall", 4, 1, 0), ("LowWall", 11, -5, 1), ("LowWall", -5, 0, 1), ("LowWall", 3, -13, 0)], (0, 5.5)),
    "Outpost": ([("LightTower", 0, 0, 0), ("GuardHut", -10, 10, 2), ("GuardHut", 10, -10, 0), ("LowWall", 8, 9, 0),
                 ("LowWall", -8, -9, 0), ("LowWall", 0, 14, 0), ("LowWall", -15, 0, 1), ("LowWall", 15, 1, 1),
                 ("HighBlock", 0, -14, 0)], (-5, 3)),
}
HUB = [("PrintHall", 0, -21, 0), ("Workshop", 26, 2, 3), ("Pylon", -9, 27, 0), ("Pylon", 9, 27, 0), ("Terminal", -10, -5, 1)]
PAD_RADIUS = 20.0  # every solid of a kit stays inside this
HUB_RADIUS = 34.0
WAY_METERS = 2.5  # two people pass each other, and a soldier finds a way


def footprint(name, x, z, turns):
    w, d, _ = PIECES[name]
    if turns % 2:
        w, d = d, w
    return x - w / 2, z - d / 2, x + w / 2, z + d / 2


def check(name, placements, radius):
    faults = []
    feet = [(p[0], footprint(*p)) for p in placements]
    for piece, (x0, z0, x1, z1) in feet:
        reach = max((x * x + z * z) ** 0.5 for x in (x0, x1) for z in (z0, z1))
        if reach > radius:
            faults.append(f"{name}: {piece} reaches {reach:.1f} m from the middle")
    for n, (a, p) in enumerate(feet):
        for b, q in feet[:n]:
            dx, dz = max(q[0] - p[2], p[0] - q[2], 0), max(q[1] - p[3], p[1] - q[3], 0)
            gap = (dx * dx + dz * dz) ** 0.5
            if gap < WAY_METERS:
                faults.append(f"{name}: {b} and {a} are {gap:.1f} m apart")
    return faults


FILL = {"LowWall": (92, 108, 126), "HighBlock": (66, 80, 98), "LightTower": (190, 52, 40), "Terminal": (150, 255, 60)}
NAMED = ("GuardHut", "RelayHouse", "DepotHall", "PrintHall", "Workshop", "HighBlock")
FRONTED = ("GuardHut", "RelayHouse", "DepotHall", "PrintHall", "Workshop", "Terminal")


def draw_plans(path):
    size, top, foot = 700, 56, 150
    picture = Image.new("RGB", (size * 2, (size + top) * 2 + foot), (18, 22, 29))
    pen = ImageDraw.Draw(picture)
    sheets = [(f"{name} site", *kit, PAD_RADIUS, 16) for name, kit in KITS.items()]
    sheets.append(("Hub", HUB, None, HUB_RADIUS, 9.4))
    for n, (title, placements, case, radius, zoom) in enumerate(sheets):
        cx, cz = size * (n % 2) + size / 2, (size + top) * (n // 2) + top + size / 2
        pen.text((cx, cz - size / 2 - 38), title, fill=(255, 255, 255), anchor="ma", font_size=30)
        r = radius * zoom
        pen.ellipse([cx - r, cz - r, cx + r, cz + r], fill=(40, 48, 58), outline=(130, 145, 160), width=2)
        for m in range(-30, 31, 10):
            if abs(m) < radius:
                half = (radius**2 - m * m) ** 0.5 * zoom
                pen.line([cx + m * zoom, cz - half, cx + m * zoom, cz + half], fill=(58, 69, 82))
                pen.line([cx - half, cz + m * zoom, cx + half, cz + m * zoom], fill=(58, 69, 82))
        for name, x, z, turns in placements:
            x0, z0, x1, z1 = footprint(name, x, z, turns)
            pen.rectangle([cx + x0 * zoom, cz - z1 * zoom, cx + x1 * zoom, cz - z0 * zoom], fill=FILL.get(name, (52, 64, 80)),
                          outline=(205, 215, 225), width=2)
            if name in NAMED:
                w, d, _ = PIECES[name]
                pen.text((cx + x * zoom, cz - z * zoom), f"{name}\n{w:g} x {d:g}", fill=(255, 255, 255), anchor="mm", align="center",
                         font_size=13 if name in ("HighBlock", "GuardHut") else 17)
            if name == "Pylon":
                pen.text((cx + x * zoom, cz - z0 * zoom + 4), "Pylon 3 x 3", fill=(255, 255, 255), anchor="ma", font_size=14)
            if name == "Terminal":
                pen.text((cx + x0 * zoom - 8, cz - z * zoom), "Terminal", fill=(170, 255, 90), anchor="rm", font_size=17)
            if name in FRONTED:
                fx, fz = [(0, 1), (1, 0), (0, -1), (-1, 0)][turns % 4]
                ex, ez = cx + (x + fx * ((x1 - x0) / 2 + 0.6)) * zoom, cz - (z + fz * ((z1 - z0) / 2 + 0.6)) * zoom
                pen.ellipse([ex - 5, ez - 5, ex + 5, ez + 5], fill=(255, 205, 90))
        if case:
            x, z = cx + case[0] * zoom, cz - case[1] * zoom
            pen.polygon([(x, z - 9), (x + 9, z), (x, z + 9), (x - 9, z)], outline=(255, 205, 90), width=3)
            pen.text((x + 14, z), "case", fill=(255, 205, 90), anchor="lm", font_size=17)
    y = (size + top) * 2 + 14
    for n, line in enumerate((
            "Grey bars: LowWall, 6 x 1.2. Red square: LightTower, 4 x 4. Amber dot: the front of a piece. Grid: 10 m.",
            "Circles: 20 m radius for a site, 34 m for the hub. The plaza and the lamps are not drawn.",
            "North is up: +Y in the landscape scene, +Z in the game. Sites are turned and mirrored, the hub is not.")):
        pen.text((30, y + 42 * n), line, fill=(210, 218, 226), font_size=22)
    picture.save(path)


WALL, SUN, DEEP, METAL = (56, 69, 87), (92, 110, 132), (24, 31, 42), (34, 43, 56)
SIDE, LAMP, WARM, PALE = (150, 255, 60), (255, 200, 100), (255, 216, 120), (226, 234, 240)
RED = (255, 62, 44)

# The front of each piece as flat shapes, back to front: a color and corners in meters, X to the right, height up.
FRONTS = {
    "LowWall": [(WALL, [(-3, 0), (3, 0), (3, 1.3), (-3, 1.3)]), (SUN, [(-3, 1.1), (3, 1.1), (3, 1.3), (-3, 1.3)]),
                (DEEP, [(-1.1, 0), (-0.95, 0), (-0.95, 1.1), (-1.1, 1.1)]), (DEEP, [(0.95, 0), (1.1, 0), (1.1, 1.1), (0.95, 1.1)]),
                (RED, [(-2.6, 0.85), (-1.5, 0.85), (-1.5, 0.95), (-2.6, 0.95)])],
    "HighBlock": [(WALL, [(-2, 0), (2, 0), (2, 2.6), (-2, 2.6)]), (SUN, [(-2, 2.3), (2, 2.3), (2, 2.6), (-2, 2.6)]),
                  (DEEP, [(-1.4, 0.5), (1.4, 0.5), (1.4, 1.9), (-1.4, 1.9)]), (METAL, [(-1.2, 0.7), (1.2, 0.7), (1.2, 1.7), (-1.2, 1.7)])],
    "GuardHut": [(WALL, [(-3, 0), (3, 0), (3, 3.5), (-3, 3.5)]), (SUN, [(-3, 3.1), (3, 3.1), (3, 3.5), (-3, 3.5)]),
                 (DEEP, [(-0.9, 0), (0.9, 0), (0.9, 2.4), (-0.9, 2.4)]), (RED, [(-2.6, 2.6), (2.6, 2.6), (2.6, 2.75), (-2.6, 2.75)]),
                 (LAMP, [(1.5, 1.4), (2.5, 1.4), (2.5, 1.9), (1.5, 1.9)])],
    "LightTower": [(WALL, [(-2, 0), (2, 0), (2, 3), (1.4, 3.6), (1, 17), (-1, 17), (-1.4, 3.6), (-2, 3)]),
                   (SUN, [(-1.9, 17), (1.9, 17), (2.3, 18), (2.3, 20.4), (-2.3, 20.4), (-2.3, 18)]),
                   (RED, [(-2, 18.4), (2, 18.4), (2, 19.9), (-2, 19.9)]), (METAL, [(-0.8, 20.4), (0.8, 20.4), (0.4, 22), (-0.4, 22)]),
                   (RED, [(-0.12, 4.5), (0.12, 4.5), (0.12, 16.2), (-0.12, 16.2)])],
    "RelayHouse": [(WALL, [(-4, 0), (4, 0), (4, 3), (3.4, 6), (-3.4, 6), (-4, 3)]), (METAL, [(-0.6, 6), (0.6, 6), (0.4, 8), (-0.4, 8)]),
                   (SUN, [(-4.2, 11.6), (3.4, 7.2), (3.9, 9.4), (2.4, 11.8), (-0.6, 13), (-3.2, 12.8)]),
                   (DEEP, [(-1.2, 0), (1.2, 0), (1.2, 2.6), (-1.2, 2.6)]), (RED, [(-3.4, 3.3), (3.4, 3.3), (3.4, 3.5), (-3.4, 3.5)])],
    "DepotHall": [(WALL, [(-7, 0), (7, 0), (7, 4.5), (-7, 4.5)]), (SUN, [(-7, 4), (7, 4), (7, 4.5), (-7, 4.5)])]
    + [(c, [(x - w, lo), (x + w, lo), (x + w, hi), (x - w, hi)]) for x in (-4.6, 0, 4.6)
       for c, w, lo, hi in ((DEEP, 1.8, 0, 3.2), (METAL, 1.6, 0, 3.0), (RED, 1.8, 3.4, 3.55))],
    "Fabricator": [(WALL, [(-4, 0), (4, 0), (4, 5), (1.5, 5), (1.0, 4.4), (-4, 4.4)]), (DEEP, [(-2.6, 0), (2.2, 0), (2.2, 2.8), (-2.6, 2.8)]),
                   (SUN, [(-4, 4.1), (1, 4.1), (1, 4.4), (-4, 4.4)]), (METAL, [(2.6, 5), (3.4, 5), (3.7, 7.4), (3.1, 7.2)]),
                   (PALE, [(-2.6, 2.85), (2.2, 2.85), (2.2, 3.0), (-2.6, 3.0)])],
    "Pylon": [(WALL, [(-1.5, 0), (1.5, 0), (1.5, 3), (0.9, 9), (-0.9, 9), (-1.5, 3)]), (SIDE, [(-0.9, 8.3), (0.9, 8.3), (0.9, 8.8), (-0.9, 8.8)]),
              (SIDE, [(-0.1, 1), (0.1, 1), (0.1, 7.6), (-0.1, 7.6)])],
    "Workshop": [(WALL, [(-10, 0), (10, 0), (10, 5), (-10, 5)]), (SUN, [(-10, 4.4), (10, 4.4), (10, 5), (-10, 5)]),
                 (SIDE, [(-9.6, 4.2), (9.6, 4.2), (9.6, 4.35), (-9.6, 4.35)]), (METAL, [(5.5, 5), (6.5, 5), (6.5, 9), (5.5, 9)]),
                 (METAL, [(7.5, 5), (8.5, 5), (8.5, 9), (7.5, 9)]), (LAMP, [(5.4, 8.6), (6.6, 8.6), (6.6, 9), (5.4, 9)]),
                 (LAMP, [(7.4, 8.6), (8.6, 8.6), (8.6, 9), (7.4, 9)])]
    + [(WARM, [(x - 1.3, 0.2), (x + 1.3, 0.2), (x + 1.3, 3), (x - 1.3, 3)]) for x in (-7.5, -2.5, 2.5, 7.5)],
    "PrintHall": [(WALL, [(-13, 0), (13, 0), (13, 4), (10, 4), (6.5, 17), (-6.5, 17), (-10, 4), (-13, 4)]),
                  (SUN, [(-5, 17), (5, 17), (3.5, 21), (-3.5, 21)]), (METAL, [(-2, 21), (-1.6, 21), (-1.7, 24), (-1.9, 24)]),
                  (METAL, [(1.6, 21), (2, 21), (1.9, 24), (1.7, 24)]), (SIDE, [(-3.6, 16.4), (3.6, 16.4), (3, 7.6), (-3, 7.6)]),
                  (WALL, [(-3.3, 16.1), (3.3, 16.1), (2.75, 7.9), (-2.75, 7.9)]),
                  (SIDE, [(-0.7, 9.4), (0.7, 9.4), (0.7, 11.3), (1.6, 11.3), (1.6, 12.7), (0.7, 12.7), (0.7, 14.6), (-0.7, 14.6), (-0.7, 12.7),
                          (-1.6, 12.7), (-1.6, 11.3), (-0.7, 11.3)]),
                  (SIDE, [(-3.6, 0), (3.6, 0), (3.6, 5), (-3.6, 5)]), (WARM, [(-3.3, 0), (3.3, 0), (3.3, 4.7), (-3.3, 4.7)])],
    "Terminal": [(METAL, [(-0.6, 0), (0.6, 0), (0.6, 0.15), (-0.6, 0.15)]), (WALL, [(-0.5, 0.15), (0.5, 0.15), (0.6, 2.1), (-0.6, 2.1)]),
                 (DEEP, [(-0.47, 1.15), (0.47, 1.15), (0.5, 1.8), (-0.5, 1.8)]), (SIDE, [(-0.42, 1.2), (0.42, 1.2), (0.45, 1.75), (-0.45, 1.75)]),
                 (SUN, [(-0.5, 0.95), (0.5, 0.95), (0.5, 1.08), (-0.5, 1.08)]), (DEEP, [(-0.25, 0.6), (0.25, 0.6), (0.25, 0.7), (-0.25, 0.7)]),
                 (SIDE, [(-0.58, 1.95), (0.58, 1.95), (0.59, 2.03), (-0.59, 2.03)])],
    "Lamp": [(METAL, [(-0.35, 0), (0.35, 0), (0.35, 0.3), (-0.35, 0.3)]), (LAMP, [(-0.29, 0.06), (0.29, 0.06), (0.29, 0.25), (-0.29, 0.25)])],
    "Case": [(WALL, [(-0.3, 0.03), (0.3, 0.03), (0.3, 0.36), (0.25, 0.4), (-0.25, 0.4), (-0.3, 0.36)]),
             (LAMP, [(-0.3, 0.19), (0.3, 0.19), (0.3, 0.23), (-0.3, 0.23)]), (METAL, [(-0.12, 0.4), (0.12, 0.4), (0.12, 0.45), (-0.12, 0.45)])],
}
SOLDIER = [((40, 74, 24), [(-0.18, 0), (-0.04, 0), (-0.02, 0.9), (-0.18, 0.9)]), ((40, 74, 24), [(0.04, 0), (0.18, 0), (0.18, 0.9), (0.02, 0.9)]),
           ((104, 165, 50), [(-0.23, 0.9), (0.23, 0.9), (0.25, 1.5), (-0.25, 1.5)]), ((70, 120, 32), [(-0.36, 0.8), (-0.25, 0.8), (-0.25, 1.5), (-0.38, 1.5)]),
           ((70, 120, 32), [(0.25, 0.8), (0.36, 0.8), (0.38, 1.5), (0.25, 1.5)]), ((104, 165, 50), [(-0.16, 1.54), (0.16, 1.54), (0.17, 1.84), (-0.17, 1.84)]),
           ((255, 190, 60), [(-0.13, 1.63), (0.13, 1.63), (0.13, 1.71), (-0.13, 1.71)])]


def draw_sizes(path):
    """The fronts at two scales, with the soldier beside them. They fix the size and the big shapes, not the detail."""
    width = 1920
    picture = Image.new("RGB", (width, 1190), (74, 92, 114))
    pen = ImageDraw.Draw(picture)

    def shape(parts, x, base, zoom):
        for color, corners in parts:
            pen.polygon([(x + a * zoom, base - b * zoom) for a, b in corners], fill=color)

    zoom = 21
    for names, base, gap in ((("LightTower", "RelayHouse", "DepotHall", "GuardHut", "HighBlock", "LowWall", "Fabricator"), 520, 3.6),
                             (("PrintHall", "Workshop", "Pylon"), 1110, 3.6)):
        x = 60
        for name in names:
            w = PIECES[name][0]
            middle = x + w / 2 * zoom
            shape(FRONTS[name], middle, base, zoom)
            x += (w + 1) * zoom
            shape(SOLDIER, x, base, zoom)
            x += (gap - 1) * zoom
            w, d, h = PIECES[name]
            pen.text((middle, base + 10), name, fill=(255, 255, 255), anchor="ma", font_size=20)
            pen.text((middle, base + 34), f"{w:g} x {d:g} x {h:g} m", fill=(215, 224, 232), anchor="ma", font_size=16)
        pen.line([(30, base), (width - 30, base)], fill=(200, 210, 220))
    zoom, base, x = 118, 1110, 1330
    for name, w, label in (("Terminal", 1.2, "1.2 x 0.8 x 2.1 m"), ("Case", 0.6, "0.6 x 0.25 x 0.45 m"), ("Lamp", 0.7, "0.7 x 0.35 x 0.3 m")):
        middle = x + w / 2 * zoom
        shape(FRONTS[name], middle, base, zoom)
        pen.text((middle, base + 10), name, fill=(255, 255, 255), anchor="ma", font_size=20)
        pen.text((middle, base + 34), label, fill=(215, 224, 232), anchor="ma", font_size=13)
        x += w * zoom + 50
        if name == "Terminal":
            shape(SOLDIER, x, base, zoom)
            x += 80
    pen.text((1330, base - 290), "These three are drawn larger", fill=(215, 224, 232), font_size=16)
    picture.save(path)


def main():
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parent.parent
    faults = [fault for name, (placements, _) in KITS.items() for fault in check(name, placements, PAD_RADIUS)]
    faults += check("Hub", HUB, HUB_RADIUS)
    print("\n".join(faults) or "every kit fits its pad and leaves its ways open")
    draw_plans(out / "plans.png")
    draw_sizes(out / "sizes.png")
    return 1 if faults else 0


if __name__ == "__main__":
    sys.exit(main())
