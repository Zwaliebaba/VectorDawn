"""Checks the layouts of the sites and the hub in pieces.py, and draws them: plans.png and sizes.png.

    python3 kits.py [output directory]
"""

import sys
from pathlib import Path

from PIL import Image, ImageDraw

from pieces import HUB, HUB_LAMPS, KITS, PIECES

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


LAMP = (240, 176, 64)
FILL = {"LowWall": (92, 108, 126), "HighBlock": (66, 80, 98), "LightTower": (190, 52, 40), "Terminal": (150, 255, 60)}
NAMED = ("GuardHut", "RelayHouse", "DepotHall", "Fabricator", "PrintHall", "Workshop", "HighBlock")
FRONTED = ("GuardHut", "RelayHouse", "DepotHall", "PrintHall", "Workshop", "Terminal")


def draw_plans(path):
    size, top, foot = 700, 56, 150
    sheets = [(f"{name} site", *kit, PAD_RADIUS, 16) for name, kit in KITS.items()]
    sheets.append(("Hub", HUB, None, HUB_RADIUS, 9.4))
    rows = (len(sheets) + 1) // 2
    picture = Image.new("RGB", (size * 2, (size + top) * rows + foot), (18, 22, 29))
    pen = ImageDraw.Draw(picture)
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
            pen.rectangle([cx + x0 * zoom, cz - z1 * zoom, cx + x1 * zoom, cz - z0 * zoom], fill=(84, 160, 24) if title == "Hub" and name == "LightTower" else FILL.get(name, (52, 64, 80)),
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
        if title == "Hub":
            for x, z, _ in HUB_LAMPS:
                pen.rectangle([cx + x * zoom - 4, cz - z * zoom - 4, cx + x * zoom + 4, cz - z * zoom + 4], fill=LAMP)
        if case:
            x, z = cx + case[0] * zoom, cz - case[1] * zoom
            pen.polygon([(x, z - 9), (x + 9, z), (x, z + 9), (x - 9, z)], outline=(255, 205, 90), width=3)
            pen.text((x + 14, z), "case", fill=(255, 205, 90), anchor="lm", font_size=17)
    y = (size + top) * rows + 14
    for n, line in enumerate((
            "Grey bars: LowWall, 6 x 1.2. Red or green square: LightTower, 4 x 4. Amber dot: the front of a piece. Grid: 10 m.",
            "Circles: 20 m radius for a site, 34 m for the hub. Small amber squares: its lamps. The plaza is not drawn.",
            "North is up: +Y in the landscape scene, +Z in the game. Sites are turned and mirrored, the hub is not.")):
        pen.text((30, y + 42 * n), line, fill=(210, 218, 226), font_size=22)
    picture.save(path)


WALL, SUN, DEEP = (74, 85, 96), (117, 129, 135), (43, 52, 62)
SIDE, SCREEN, PALE = (140, 255, 31), (110, 84, 38), (232, 236, 240)
RED, CYAN, SKY = (255, 31, 20), (70, 200, 255), (176, 206, 232)
LOZENGE = (2, 2, 4, 4, 8, 8, 6, 6, 4, 2, 2)  # the emblem's rows from the top, in squares


def slab(left, right, low, high, color=WALL):
    return color, [(left, low), (right, low), (right, high), (left, high)]


def emblem(low, square, color):
    """The stepped lozenge of Style/Emblem.svg, standing on a height."""
    rows = enumerate(reversed(LOZENGE))
    return [slab(-n * square / 2, n * square / 2, low + row * square, low + (row + 1) * square, color) for row, n in rows]


# The front of each piece as flat shapes, back to front: a color and corners in meters, X to the right, height up.
FRONTS = {
    "LowWall": [slab(-3, 3, 0, 1.2), slab(-3, 3, 1.05, 1.2, SUN), slab(-1.1, -0.95, 0, 1.05, DEEP), slab(0.95, 1.1, 0, 1.05, DEEP)],
    "HighBlock": [slab(-2, 2, 0, 2.6), slab(-2, 2, 2.3, 2.6, SUN), slab(-1.3, 1.3, 0.6, 1.8, DEEP)],
    "GuardHut": [(WALL, [(-3, 0), (3, 0), (3, 2.5), (2.7, 4), (-2.7, 4), (-3, 2.5)]), slab(-1.1, 1.1, 0, 3.4, DEEP),
                 slab(-0.9, 0.9, 0, 3.2, LAMP), slab(-2.75, 2.75, 3.6, 3.7, RED), slab(1.4, 2.0, 1.4, 2.0, LAMP), slab(2.1, 2.7, 1.4, 2.0, LAMP)],
    "LightTower": [slab(-2, 2, 0, 2.5, DEEP), (WALL, [(-1.4, 2.5), (1.4, 2.5), (1, 17), (-1, 17)]),
                   (WALL, [(-1.9, 17), (1.9, 17), (2.3, 18), (2.3, 20.4), (-2.3, 20.4), (-2.3, 18)]), slab(-1.75, 1.75, 18.65, 19.35, RED),
                   (DEEP, [(-0.8, 20.4), (0.8, 20.4), (0.4, 22), (-0.4, 22)])],
    "RelayHouse": [(WALL, [(-4, 0), (4, 0), (4, 2.5), (3.4, 6), (-3.4, 6), (-4, 2.5)]), (DEEP, [(-0.6, 6), (0.6, 6), (0.4, 8), (-0.4, 8)]),
                   (WALL, [(-4.2, 11.6), (3.4, 7.2), (3.9, 9.4), (2.4, 11.8), (-0.6, 13), (-3.2, 12.8)]),
                   slab(-1.4, 1.4, 0, 3.4, DEEP), slab(-1.2, 1.2, 0, 3.2, LAMP), slab(-3.8, 3.8, 3.6, 3.7, RED)],
    "DepotHall": [(WALL, [(-7, 0), (7, 0), (7, 2.5), (6.6, 4.5), (-6.6, 4.5), (-7, 2.5)])]
    + [part for x in (-4.6, 0, 4.6) for part in (slab(x - 1.8, x + 1.8, 0, 3.4, DEEP), slab(x - 1.6, x + 1.6, 0, 2.4),
                                                 slab(x - 1.6, x + 1.6, 2.5, 3.2, LAMP), slab(x - 1.8, x + 1.8, 3.6, 3.7, RED))],
    "Fabricator": [(WALL, [(-4, 0), (4, 0), (4, 2.5), (3.5, 5), (1.5, 5), (1.2, 4.4), (-3.6, 4.4), (-4, 2.5)]), slab(-2.6, 2.2, 0, 2.8, DEEP),
                   (DEEP, [(2.4, 5), (3.1, 5), (3.7, 7.4), (3.1, 7.2)]), slab(-2.6, -1.1, 2.85, 2.95, PALE), slab(-0.5, 0.2, 2.95, 3.05, PALE),
                   slab(1.0, 2.2, 2.8, 2.9, PALE), slab(2.25, 2.35, 1.2, 2.3, PALE)],
    "Pylon": [(WALL, [(-1.5, 0), (1.5, 0), (1.5, 2.5), (0.55, 9), (-0.55, 9), (-1.5, 2.5)]), slab(-1.5, 1.5, 0, 2.5, DEEP),
              slab(-0.6, 0.6, 8.2, 8.5, SIDE)],
    "Workshop": [(WALL, [(-10, 0), (10, 0), (10, 2.5), (9.5, 5), (-9.5, 5), (-10, 2.5)]), slab(-9.6, 9.6, 4.4, 4.5, SIDE),
                 slab(5.5, 6.5, 5, 9, DEEP), slab(7.5, 8.5, 5, 9, DEEP), slab(5.5, 6.5, 8.6, 8.9, LAMP), slab(7.5, 8.5, 8.6, 8.9, LAMP)]
    + [part for x in (-7.5, -2.5, 2.5, 7.5) for part in (slab(x - 1.7, x + 1.7, 0, 4.0, DEEP), slab(x - 1.3, x + 1.3, 0, 2.6, LAMP))]
    + [slab(x + n * 0.7 - 0.3, x + n * 0.7 + 0.3, 3.0, 3.6, LAMP) for x in (-7.5, -2.5, 2.5, 7.5) for n in (-1.5, -0.5, 0.5, 1.5)],
    "PrintHall": [slab(-13, 13, 0, 4), (SUN, [(-13, 4), (13, 4), (8.6, 8.4), (-8.6, 8.4)]),
                  (WALL, [(-9.6, 4), (9.6, 4), (6.4, 17), (-6.4, 17)]), (SUN, [(-4.8, 17), (4.8, 17), (4.5, 18.4), (-4.5, 18.4)]),
                  (WALL, [(-4.1, 18.4), (4.1, 18.4), (3.8, 19.8), (-3.8, 19.8)]), (SUN, [(-3.4, 19.8), (3.4, 19.8), (3.2, 21), (-3.2, 21)]),
                  slab(-2, -1.6, 21, 24, DEEP), slab(1.6, 2, 21, 24, DEEP), (SIDE, [(-2.8, 8), (2.8, 8), (2.4, 14), (-2.4, 14)]),
                  (DEEP, [(-2.6, 8.2), (2.6, 8.2), (2.2, 13.8), (-2.2, 13.8)]), slab(-3.6, 3.6, 0, 5, SIDE), slab(-3.45, 3.45, 0, 4.85, DEEP),
                  slab(-3.0, 3.0, 0, 3.9, LAMP)] + emblem(8.8, 0.4, SIDE),
    "JumpGate": [part for s in (-1, 1) for part in (
        (WALL, [(s * 2.2, 2.5), (s * 4.84, 2.5), (s * 4.0, 7.3), (s * 3.4, 8.0), (s * 2.2, 8.0)]), slab(*sorted((s * 2.2, s * 5.0)), 0, 2.5, DEEP),
        slab(s * 2.62 - 0.125, s * 2.62 + 0.125, 3.0, 6.6, SIDE))]
    + [slab(-2.2, 2.2, 4.4, 6.2), slab(-0.75, 0.75, 4.58, 6.75, DEEP)] + emblem(5.0, 0.1, SIDE)
    + [(color, [(r * a, 2.25 + r * b) for a, b in ((1, 0), (0.5, 0.866), (-0.5, 0.866), (-1, 0), (-0.5, -0.866), (0.5, -0.866))])
       for r, color in ((2.05, CYAN), (1.85, SKY), (1.45, CYAN), (1.31, SKY), (0.9, CYAN), (0.8, SKY))],
    "Terminal": [slab(-0.6, 0.6, 0, 0.15), (WALL, [(-0.5, 0.15), (0.5, 0.15), (0.6, 2.1), (-0.6, 2.1)]), slab(-0.475, 0.475, 1.2, 1.8, SCREEN),
                 slab(-0.5, 0.5, 0.95, 1.08), slab(-0.25, 0.25, 0.6, 0.7, DEEP), slab(-0.58, 0.58, 1.95, 2.03, SIDE)],
    "Lamp": [slab(-0.35, 0.35, 0, 0.5, DEEP), slab(-0.29, -0.03, 0.2, 0.42, LAMP), slab(0.03, 0.29, 0.2, 0.42, LAMP)],
    "Case": [(WALL, [(-0.3, 0.03), (0.3, 0.03), (0.3, 0.36), (0.25, 0.4), (-0.25, 0.4), (-0.3, 0.36)]), slab(-0.075, 0.075, 0.17, 0.26, LAMP),
             slab(-0.12, 0.12, 0.4, 0.45, DEEP)],
}
SOLDIER = [((40, 74, 24), [(-0.18, 0), (-0.04, 0), (-0.02, 0.9), (-0.18, 0.9)]), ((40, 74, 24), [(0.04, 0), (0.18, 0), (0.18, 0.9), (0.02, 0.9)]),
           ((104, 165, 50), [(-0.23, 0.9), (0.23, 0.9), (0.25, 1.5), (-0.25, 1.5)]), ((70, 120, 32), [(-0.36, 0.8), (-0.25, 0.8), (-0.25, 1.5), (-0.38, 1.5)]),
           ((70, 120, 32), [(0.25, 0.8), (0.36, 0.8), (0.38, 1.5), (0.25, 1.5)]), ((104, 165, 50), [(-0.16, 1.54), (0.16, 1.54), (0.17, 1.84), (-0.17, 1.84)]),
           ((255, 190, 60), [(-0.13, 1.63), (0.13, 1.63), (0.13, 1.71), (-0.13, 1.71)])]


def draw_sizes(path):
    """The fronts at two scales, with the soldier beside them. They fix the size and the big shapes, not the detail."""
    width = 1920
    picture = Image.new("RGB", (width, 1190), SKY)
    pen = ImageDraw.Draw(picture)

    def shape(parts, x, base, zoom):
        for color, corners in parts:
            pen.polygon([(x + a * zoom, base - b * zoom) for a, b in corners], fill=color)

    zoom = 21
    for names, base, gap in ((("LightTower", "RelayHouse", "DepotHall", "GuardHut", "HighBlock", "LowWall", "Fabricator", "JumpGate"), 520, 3.6),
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
            pen.text((middle, base + 10), name, fill=(20, 26, 34), anchor="ma", font_size=20)
            pen.text((middle, base + 34), f"{w:g} x {d:g} x {h:g} m", fill=(45, 55, 66), anchor="ma", font_size=16)
        pen.line([(30, base), (width - 30, base)], fill=(45, 55, 66))
    zoom, base, x = 118, 1110, 1330
    for name, w, label in (("Terminal", 1.2, "1.2 x 0.8 x 2.1 m"), ("Case", 0.6, "0.6 x 0.25 x 0.45 m"), ("Lamp", 0.7, "0.7 x 0.35 x 0.5 m")):
        middle = x + w / 2 * zoom
        shape(FRONTS[name], middle, base, zoom)
        pen.text((middle, base + 10), name, fill=(20, 26, 34), anchor="ma", font_size=20)
        pen.text((middle, base + 34), label, fill=(45, 55, 66), anchor="ma", font_size=13)
        x += w * zoom + 50
        if name == "Terminal":
            shape(SOLDIER, x, base, zoom)
            x += 80
    pen.text((1330, base - 290), "These three are drawn larger", fill=(45, 55, 66), font_size=16)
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
