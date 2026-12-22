#!/usr/bin/env python3
"""Make the HUD's icons and write them as BC4 .dds files with mips.

  python Design/Art/Hud/tools/build.py            writes the .dds files beside the README
  python Design/Art/Hud/tools/build.py --preview  also writes icons.png

An icon is one channel: how much of the vertex's color there is at a texel, from 0 to 1. The color is not in the texture,
so one icon serves ready, spent and owned. An icon is flat polygons on a square of 128 units, in the shapes of the style
guide: straight edges, 45 degree cuts, two or three flat tones and no outline. The portrait is the exception: it is drawn
from the soldier's model.

The encoder and the file writer are the effect textures', so the game's reader takes both. Needs numpy and Pillow.
"""

from __future__ import annotations

import argparse
import importlib.util
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

SIZE = 128
SUPERSAMPLE = 8
HERE = Path(__file__).resolve().parent.parent
FULL, MID, LOW = 1.0, 0.62, 0.34  # the three tones: a lit face, a face in half shade, a face in shade
CUT = 0.0

_spec = importlib.util.spec_from_file_location("effect_build", HERE.parent / "Effect" / "tools" / "build.py")
effect = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(effect)


def box(x0, y0, x1, y1):
    return [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]


def turned(shapes, degrees, scale=1.0):
    """Shapes turned about the middle of the icon."""
    a = np.radians(degrees)
    c, s = np.cos(a) * scale, np.sin(a) * scale
    return [(tone, [(64 + (x - 64) * c - (y - 64) * s, 64 + (x - 64) * s + (y - 64) * c) for x, y in points]) for tone, points in shapes]


def hexagon(cx, cy, r):
    return [(cx + r * np.sin(np.radians(a)), cy - r * np.cos(np.radians(a))) for a in range(0, 360, 60)]


BOLT = [(74, 6), (30, 70), (58, 70), (50, 122), (98, 50), (68, 50)]

# The Canon's emblem, the width of each row in squares from the top (Design/Art/Style/Emblem.svg).
LOZENGE = (2, 2, 4, 4, 8, 8, 6, 6, 4, 2, 2)


def lozenge(tone, square):
    """The emblem around the middle of the icon, with all its steps."""
    rows = enumerate(LOZENGE)
    return [(tone, box(64 - n * square / 2, 64 + (row - 5.5) * square, 64 + n * square / 2, 64 + (row - 4.5) * square)) for row, n in rows]


def shrunk(points, cx, cy, by):
    return [(cx + (x - cx) * by, cy + (y - cy) * by) for x, y in points]


ICONS = {
    # Energy weapon: a thick shroud with vents, and no magazine.
    "pulse_rifle": turned([
        (MID, [(0, 58), (16, 54), (30, 54), (30, 72), (18, 82), (0, 82)]),
        (FULL, [(28, 48), (40, 42), (92, 42), (100, 48), (100, 72), (92, 78), (28, 78)]),
        (MID, box(100, 53, 128, 67)), (FULL, box(118, 50, 128, 70)),
        (MID, [(36, 78), (52, 78), (47, 102), (31, 102)]),
        (FULL, box(46, 30, 74, 38)), (MID, box(52, 38, 68, 42)),
        *[(CUT, [(x, 50), (x + 6, 50), (x + 1, 69), (x - 5, 69)]) for x in (66, 77, 88)],
    ], -38, 0.98),
    # Kinetic weapon: a thin barrel, and a magazine that hangs below.
    "autorifle": turned([
        (MID, [(0, 52), (22, 56), (30, 56), (30, 68), (16, 80), (0, 80)]),
        (FULL, [(28, 50), (76, 50), (84, 56), (84, 72), (28, 72)]),
        (MID, box(84, 56, 104, 68)), (FULL, box(104, 58, 130, 66)), (FULL, box(110, 48, 115, 58)),
        (FULL, [(56, 75), (76, 75), (86, 112), (66, 112)]),
        (MID, [(32, 72), (46, 72), (41, 96), (27, 96)]),
        (MID, box(36, 40, 62, 47)),
    ], -38, 0.98),
    "dash": [(LOW, [(8, 26), (26, 26), (52, 64), (26, 102), (8, 102), (34, 64)]),
             (MID, [(38, 26), (56, 26), (82, 64), (56, 102), (38, 102), (64, 64)]),
             (FULL, [(68, 26), (88, 26), (120, 64), (88, 102), (68, 102), (94, 64)])],
    "jump_jet": [(FULL, [(64, 6), (106, 48), (106, 68), (64, 30), (22, 68), (22, 48)]),
                 (MID, [(64, 42), (92, 70), (92, 84), (64, 60), (36, 84), (36, 70)]),
                 (FULL, [(42, 90), (58, 90), (50, 122)]), (FULL, [(70, 90), (86, 90), (78, 122)])],
    "overcharge": [(MID, hexagon(64, 64, 58)), (CUT, hexagon(64, 64, 45)), (FULL, shrunk(BOLT, 64, 64, 0.66))],
    "shield": [(FULL, [(64, 6), (64, 122), (30, 92), (14, 62), (14, 22)]), (MID, [(64, 6), (114, 22), (114, 62), (98, 92), (64, 122)])],
    "plating": [(LOW, [(44, 12), (108, 12), (120, 24), (120, 84), (108, 96), (44, 96)]),
                (CUT, [(8, 28), (84, 28), (96, 40), (96, 108), (84, 120), (8, 120)]),
                (FULL, [(20, 34), (78, 34), (90, 46), (90, 78), (8, 78), (8, 46)]),
                (MID, [(8, 82), (90, 82), (90, 104), (78, 116), (20, 116), (8, 104)])],
    "energy": [(FULL, BOLT)],
    # A printed chit with the emblem cut out of it.
    "credits": [(FULL, [(28, 10), (100, 10), (118, 28), (118, 64), (10, 64), (10, 28)]),
                (MID, [(10, 64), (118, 64), (118, 100), (100, 118), (28, 118), (10, 100)]),
                *lozenge(CUT, 6.5)],
    # An order to clear a site: the mark that stands over it.
    "order_clear": [(FULL, [(64, 4), (124, 64), (64, 124), (4, 64)]), (CUT, [(64, 24), (104, 64), (64, 104), (24, 64)]),
                    (FULL, [(64, 42), (86, 64), (64, 86), (42, 64)])],
    "hub": lozenge(FULL, 11.0),
}


PORTRAIT = ("portrait_armor", "portrait_visor")


def portrait() -> dict[str, np.ndarray]:
    """The soldier's head from the game's own model, as two icons: the armor and the visor, because an icon has one color."""
    spec = importlib.util.spec_from_file_location("model_preview", HERE.parent / "Model" / "tools" / "preview.py")
    sys.path.insert(0, str(HERE.parent / "Model" / "tools"))
    preview = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(preview)
    side = SIZE * 4
    picture = preview.Models(HERE.parent / "Model").pose("Idle", 0, 18, 4, side, side, 1010, (0, 1.60, 0))
    colors = np.asarray(picture.convert("RGB"), dtype=np.float64) / 255.0
    # The backdrop is the preview's own: the same formula finds it, and what differs from it is the soldier.
    y, x = np.mgrid[-1 : 1 : complex(side), -1 : 1 : complex(side)]
    glow = np.exp(-1.25 * (x * x + (y + 0.23) ** 2))[..., None]
    backdrop = (np.array([20, 29, 43]) + glow * np.array([43, 54, 68])) / 255.0
    solid = np.abs(colors - backdrop).max(axis=-1) > 0.02
    visor = solid & (colors[..., 0] > colors[..., 1] * 1.0)
    # The frame around it on the HUD is an octagon, and the shoulders would stick out of its corners.
    solid &= np.abs(x) + np.abs(y) < 1.4142
    visor &= solid
    # The tones are lifted, so that the darkest armor still stands out from the slate behind it.
    tone = 0.10 + 0.90 * np.clip(colors.max(axis=-1), 0.0, 1.0) ** 1.4
    return {"portrait_armor": effect.downsample(tone * (solid & ~visor), 4), "portrait_visor": effect.downsample(tone * visor, 4)}


def draw(shapes) -> np.ndarray:
    side = SIZE * SUPERSAMPLE
    picture = Image.new("L", (side, side), 0)
    pen = ImageDraw.Draw(picture)
    for tone, points in shapes:
        pen.polygon([(x * SUPERSAMPLE, y * SUPERSAMPLE) for x, y in points], fill=round(tone * 255))
    image = np.asarray(picture, dtype=np.float64) / 255.0
    return effect.downsample(image, SUPERSAMPLE)


def read_back(path: Path, level: int = 0) -> np.ndarray:
    """One mip of an icon as the GPU would decode it from the file."""
    data = path.read_bytes()[148:]
    side = SIZE
    for _ in range(level):
        data = data[max(4, side) ** 2 // 2 :]
        side //= 2
    return effect.decode_bc4(data, side, side)


def write_preview(path: Path) -> None:
    """Every icon from its file, at the sizes the HUD draws at 1080 and 2160 lines, on a slate plate and on the sky."""
    names = [*ICONS, *PORTRAIT]
    picture = Image.new("RGB", (len(names) * 144 + 16, 330), (0x2B, 0x34, 0x3E))
    ImageDraw.Draw(picture).rectangle([0, 220, picture.width, 330], fill=(150, 182, 212))
    for column, name in enumerate(names):
        for level, y in ((0, 16), (1, 154), (2, 162), (1, 230)):
            image = Image.fromarray(np.rint(read_back(HERE / f"{name}.dds", level) * 255).astype(np.uint8))
            color = (0x1A, 0x23, 0x2B) if y == 230 else (232, 236, 240)
            picture.paste(color, (16 + column * 144 + (80 if level == 2 else 0), y), image)
    picture.save(path)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--preview", action="store_true", help="also write icons.png")
    arguments = parser.parse_args()
    images = {name: draw(shapes) for name, shapes in ICONS.items()} | portrait()
    for name, image in images.items():
        chain = effect.mip_chain(image)
        path = HERE / f"{name}.dds"
        effect.write_dds(path, chain)
        worst = float(np.abs(read_back(path) - chain[0]).max())
        print(f"{name}.dds: {SIZE}x{SIZE}, {len(chain)} mips, {path.stat().st_size} bytes, worst error {worst * 255:.1f}/255")
    if arguments.preview:
        write_preview(HERE / "icons.png")


if __name__ == "__main__":
    main()
