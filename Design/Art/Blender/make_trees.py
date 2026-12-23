"""Models the plants in code: a .blend and a .cmo for each, in Design/Art/Nature, checked by the exporter.

    blender -b --factory-startup --python make_trees.py -- [--replace] [plant ...]

It works as make_pieces.py does and uses its shapes. A crown is a stack of flat slices, each with a deep underside, a rim
and a light top (style guide, section 9). Below 3 m there is only the trunk, and the undergrowth stays under 0.3 m.

Lengths are meters in Blender's axes: +Z is up.
"""

import math
import random
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_pieces as kit  # noqa: E402

FOLDER = "Nature"
SUNK = -0.5  # how far a trunk goes into the ground, so that it does not float on a slope
CREST = 0.35  # how far up a slice it is widest


def slice_of(low, high, radius, sides=7, middle=(0.0, 0.0), turn=0.0, uneven=0.0, dice=None, under=0.74, over=0.8, slant=(0.0, 0.0), cut=None):
    """One printed slice of a crown. `uneven` moves its corners in and out, `slant` is its rise along X and Y, and `cut` is a line
    through it, as a direction and a distance from its middle, past which it was never printed."""
    ways = [turn + math.tau * n / sides for n in range(sides)]
    reach = [radius * (1 + (dice.uniform(-uneven, uneven) if uneven else 0)) for _ in ways]
    outline = [(math.cos(a) * r, math.sin(a) * r) for a, r in zip(ways, reach)]
    if cut:
        outline = clipped(outline, *cut)
    count = len(outline)
    corners = []
    for share, height in ((under, low), (1.0, low + CREST * (high - low)), (over, high)):
        for x, y in outline:
            if cut:  # the cut stays upright
                x, y = shrunk(x, y, share, *cut)
            else:
                x, y = x * share, y * share
            corners.append((middle[0] + x, middle[1] + y, height + x * slant[0] + y * slant[1]))
    faces, materials = [tuple(range(count - 1, -1, -1))], ["LeafDeep"]
    for ring, material in enumerate(("LeafDeep", "Leaf")):
        for n in range(count):
            m = (n + 1) % count
            faces.append((ring * count + n, ring * count + m, (ring + 1) * count + m, (ring + 1) * count + n))
            materials.append(material)
    faces.append(tuple(range(2 * count, 3 * count)))
    materials.append("LeafLight")
    return kit.make("Slice", corners, faces, materials)


def clipped(outline, way, away):
    """The part of an outline that lies before a line."""
    side = [x * math.cos(way) + y * math.sin(way) - away for x, y in outline]
    kept = []
    for n, (here, a) in enumerate(zip(outline, side)):
        there, b = outline[(n + 1) % len(outline)], side[(n + 1) % len(outline)]
        if a <= 0:
            kept.append(here)
        if (a < 0) != (b < 0) and a != 0 and b != 0:
            t = a / (a - b)
            kept.append((here[0] + (there[0] - here[0]) * t, here[1] + (there[1] - here[1]) * t))
    return kept


def shrunk(x, y, share, way, away):
    """A corner drawn toward the middle, or along the cut if it lies on it."""
    c, s = math.cos(way), math.sin(way)
    across, along = x * c + y * s, y * c - x * s
    across = across if across > away - 1e-6 else min(across * share, away)
    along *= share
    return across * c - along * s, across * s + along * c


def trunk(points, sides=6):
    """A trunk through points of X, Y, height and radius. It is upright at least as far as the crown."""
    corners, faces = [], []
    for x, y, z, radius in points:
        corners += [(x + math.cos(a) * radius, y + math.sin(a) * radius, z) for a in (math.tau * n / sides for n in range(sides))]
    for ring in range(len(points) - 1):
        faces += [(ring * sides + n, ring * sides + (n + 1) % sides, (ring + 1) * sides + (n + 1) % sides, (ring + 1) * sides + n) for n in range(sides)]
    last = len(corners) - sides
    faces += [tuple(range(last, last + sides)), tuple(range(sides - 1, -1, -1))]
    return kit.make("Trunk", corners, faces, ["Bark"] * len(faces))


def branch(start, end, radius=0.13):
    return kit.tube("Branch", start, end, radius, "Bark", radius * 0.7, 5)


# ---- the Canon's tree


ORCHARD = ((3.1, 4.0, 1.75), (4.05, 5.05, 2.1), (5.1, 5.95, 1.65), (6.0, 6.6, 0.95))


def orchard():
    """The tree the Canon prints again and again: every slice an exact octagon, straight above the last one."""
    trunk([(0, 0, SUNK, 0.3), (0, 0, 0.35, 0.3), (0, 0, 0.45, 0.2), (0, 0, 6.1, 0.15)], 8)
    for low, high, radius in ORCHARD:
        slice_of(low, high, radius, 8, turn=math.pi / 8, under=0.86, over=0.84)


# ---- the grown trees


def tall(seed, height, slices, radius):
    """A narrow tree of many slices. The trunk shows between some of them."""
    dice = random.Random(seed)
    lean = dice.uniform(0, math.tau)
    drift = 0.035 * height
    at = lambda z: tuple(drift * max(0.0, (z - 3.0) / (height - 3.0)) ** 1.5 * f(lean) for f in (math.cos, math.sin))
    trunk([(0, 0, SUNK, 0.4), (0, 0, 0.7, 0.28), (0, 0, 3.2, 0.23), (*at(height * 0.65), height * 0.65, 0.15), (*at(height - 0.4), height - 0.4, 0.07)])
    shares = [1 - 0.62 * n / (slices - 1) for n in range(slices)]  # the slices get thinner as they get narrower
    low = 3.1
    for n, share in enumerate(shares):
        t = n / (slices - 1)
        step = (height - 3.1) * share / sum(shares)
        x, y = at(low + step / 2)
        size = radius * (1 - 0.78 * t) * dice.uniform(0.86, 1.14)
        aside = 0.24 * size
        slice_of(low, low + step * dice.uniform(0.8, 1.0), size, 7 if n < slices - 2 else 6,
                 (x + dice.uniform(-aside, aside), y + dice.uniform(-aside, aside)), dice.uniform(0, 1), 0.15, dice, 0.66, 0.6)
        low += step


def wide(seed, height, plates):
    """A low tree of a few wide slices that hang beside the trunk, each on its own branch. A plate is how far up it lies, its
    size, how far out its middle is, and the way it hangs."""
    dice = random.Random(seed)
    way = plates[-1][3]
    bend = [(math.cos(way) * plates[-1][2] * s, math.sin(way) * plates[-1][2] * s) for s in (0.35, 0.95)]
    trunk([(0, 0, SUNK, 0.44), (0, 0, 0.5, 0.33), (0, 0, 3.0, 0.27), (*bend[0], height * 0.72, 0.2), (*bend[1], height - 0.35, 0.13)])
    for up, radius, out, angle in plates:
        low = up * height - 0.9
        x, y = math.cos(angle) * out, math.sin(angle) * out
        slice_of(low, up * height, radius, 8, (x, y), dice.uniform(0, 1), 0.14, dice, 0.72, 0.7)
        if up < 1:
            branch((0, 0, max(2.95, low - out * 0.55)), (x * 0.8, y * 0.8, low + 0.25))


# ---- the misprints


def misprint_shifted():
    """The head jumped sideways halfway: everything above one layer stands next to where it belongs."""
    dice = random.Random(31)
    trunk([(0, 0, SUNK, 0.4), (0, 0, 0.7, 0.28), (0, 0, 5.6, 0.21)])
    trunk([(0.95, 0.3, 5.6, 0.21), (0.95, 0.3, 10.4, 0.08)])
    for n, (low, radius) in enumerate(((3.1, 2.3), (4.4, 2.0), (5.7, 1.8), (7.0, 1.45), (8.3, 1.05), (9.6, 0.6))):
        slice_of(low, low + 1.1, radius, 7 if n < 5 else 6, (0.95, 0.3) if low > 5.6 else (0, 0), 0.4 * n, 0.08, dice, 0.7, 0.66)


def misprint_bare():
    """Slices were left out, and one was printed twice, a step aside."""
    dice = random.Random(12)
    trunk([(0, 0, SUNK, 0.44), (0, 0, 0.5, 0.33), (0, 0, 3.0, 0.26), (0, 0, 8.6, 0.12)])
    slice_of(3.4, 4.4, 2.5, 8, (0.3, 0.2), 0.2, 0.1, dice, 0.72, 0.7)
    slice_of(3.95, 4.95, 2.5, 8, (1.35, 0.75), 0.2, 0.1, random.Random(12), 0.72, 0.7)
    slice_of(7.2, 8.1, 1.5, 7, (0, 0), 0.5, 0.1, dice, 0.7, 0.66)


def misprint_halved():
    """The Canon's own tree, given up partway: past one upright cut the upper slices are not there."""
    trunk([(0, 0, SUNK, 0.3), (0, 0, 0.35, 0.3), (0, 0, 0.45, 0.2), (0, 0, 7.4, 0.15)], 8)
    for n, (low, high, radius) in enumerate(ORCHARD):
        slice_of(low, high, radius, 8, turn=math.pi / 8, under=0.86, over=0.84, cut=(0.6, 0.3 - 0.15 * n) if n else None)


# ---- the far trees


def far_crown(name, rings, sides, top):
    """Slices of a far crown in one mesh, each a ring at the bottom and one at the top: height, radius, then X and Y of the middle."""
    corners, faces, materials = [], [], []
    for number, pair in enumerate(rings):
        first = len(corners)
        for z, radius, x, y in pair:
            corners += [(x + math.cos(a) * radius, y + math.sin(a) * radius, z)
                        for a in (math.tau * n / sides + 0.7 * number for n in range(sides))]
        faces.append(tuple(range(first + sides - 1, first - 1, -1)))
        materials.append("LeafDeep")
        for n in range(sides):
            m = (n + 1) % sides
            faces.append((first + n, first + m, first + sides + m, first + sides + n))
            materials.append("Leaf")
        if number == len(rings) - 1 or top:
            faces.append(tuple(range(first + sides, first + 2 * sides)))
            materials.append("Leaf")
    return kit.make(name, corners, faces, materials)


def far_trunk(x, y, high, radius):
    """Three upright faces and no ends."""
    ways = [math.tau * n / 3 for n in range(3)]
    corners = [(px + math.cos(a) * radius, py + math.sin(a) * radius, z) for px, py, z in ((0, 0, SUNK), (x, y, high)) for a in ways]
    return kit.make("Trunk", corners, [(n, (n + 1) % 3, (n + 1) % 3 + 3, n + 3) for n in range(3)], ["Bark"] * 3)


def far_tall():
    far_trunk(0, 0, 3.4, 0.4)
    far_crown("Crown", (((3.1, 2.7, 0, 0), (6.4, 1.1, 0, 0)), ((6.0, 2.0, 0.2, 0.1), (9.0, 0.8, 0.2, 0.1)), ((8.7, 1.4, 0, 0.2), (12.0, 0.2, 0, 0.2))), 5, False)


def far_wide():
    far_trunk(0.5, 0.2, 6.4, 0.38)
    far_crown("Crown", (((3.9, 2.1, -1.2, -0.5), (4.8, 1.5, -1.2, -0.5)), ((6.2, 3.1, 0.6, 0.3), (7.2, 2.0, 0.6, 0.3))), 5, True)


# ---- under them


def grass(seed, blades):
    """A tuft of stiff blades, each a closed wedge of three faces."""
    dice = random.Random(seed)
    corners, faces, materials = [], [], []
    for n in range(blades):
        way = math.tau * n / blades + dice.uniform(-0.3, 0.3)
        x, y = math.cos(way), math.sin(way)
        near, out, high = dice.uniform(0.05, 0.25), dice.uniform(0.12, 0.3), dice.uniform(0.17, 0.28)
        first = len(corners)
        corners += [(x * near - y * 0.05, y * near + x * 0.05, -0.08), (x * near + y * 0.05, y * near - x * 0.05, -0.08),
                    (x * (near + 0.08), y * (near + 0.08), -0.08), (x * (near + out), y * (near + out), high)]
        faces += [(first, first + 1, first + 3), (first + 1, first + 2, first + 3), (first + 2, first, first + 3)]
        materials += ["LeafLight" if n % 3 == 0 else "Leaf"] * 3
    kit.make("Grass", corners, faces, materials)


PLANTS = {
    "TreeOrchard": orchard,
    "TreeTallA": lambda: tall(3, 11.5, 7, 2.6), "TreeTallB": lambda: tall(8, 13.8, 8, 2.9), "TreeTallC": lambda: tall(21, 8.8, 5, 2.4),
    "TreeWideA": lambda: wide(5, 7.4, ((0.6, 1.9, 1.7, 2.6), (0.79, 2.3, 1.3, 5.2), (1.0, 2.7, 0.7, 0.9))),
    "TreeWideB": lambda: wide(9, 6.2, ((0.71, 2.0, 1.8, 0.4), (1.0, 3.1, 0.8, 3.3))),
    "TreeWideC": lambda: wide(14, 8.9, ((0.5, 1.6, 1.6, 4.4), (0.65, 2.2, 1.5, 1.1), (0.82, 2.1, 1.4, 3.2), (1.0, 2.3, 0.9, 5.6))),
    "TreeMisprintA": misprint_shifted, "TreeMisprintB": misprint_bare, "TreeMisprintC": misprint_halved,
    "TreeFarTall": far_tall, "TreeFarWide": far_wide,
    "GrassA": lambda: grass(1, 7), "GrassB": lambda: grass(2, 11),
}


def stands_clear(name):
    """What breaks the rule that no plant hides a player."""
    pieces = kit.addon.pieces_module()
    found = []
    for thing in kit.addon.model_objects():
        for corner in thing.data.vertices:
            x, y, z = thing.matrix_world @ corner.co
            if name in pieces.TREES + pieces.FAR_TREES and z < pieces.CROWN_METERS - 0.06 and max(abs(x), abs(y)) > pieces.TRUNK:
                found.append(f"{thing.name} has a corner at {z:.2f} m that is outside the trunk's block")
    return sorted(set(found))


def main():
    words = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    replace = "--replace" in words
    names = [word for word in words if word != "--replace"] or list(PLANTS)
    if unknown := [name for name in names if name not in PLANTS]:
        raise SystemExit(f"no such plant: {', '.join(unknown)}")
    kit.MAKERS.update(PLANTS)
    for name in names:
        folder = kit.ART / FOLDER
        if (folder / f"{name}.blend").exists() and not replace:
            print(f"{name}: left as it is")
            continue
        triangles, remarks = kit.make_piece(name, folder)
        print(f"{name}: {triangles} triangles, {'; '.join(remarks + stands_clear(name)) or 'everything is as the brief asks'}")


if __name__ == "__main__":
    main()
