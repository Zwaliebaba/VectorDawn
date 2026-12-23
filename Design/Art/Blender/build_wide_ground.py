"""Builds WideGround.ground: the land for 1,024 m around the middle on the grid of the ground, for the experiment with tiles (ADR-056).

    blender -b --factory-startup --python build_wide_ground.py

Inside the ground that is walked on it is Landscape.ground, sample for sample. Around it, it is the far land as build_landscape.py
shapes it, in facets of the size the ground has, cast onto the grid the way the ground is. Nobody walks on it: the game draws it
and tests nothing against it. Run build_landscape.py first when a line has moved.
"""

import struct
import sys
from pathlib import Path

import bpy  # noqa: F401, before mathutils, which comes with it
import numpy as np
from mathutils.bvhtree import BVHTree

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
import build_landscape as built  # noqa: E402

land, addon = built.land, built.addon
WIDE_CELLS = 1024  # eight tiles of 128 cells along each side
WIDE_HALF = WIDE_CELLS * land.SPACING / 2
STEPS = 65535


def read_ground(path):
    data = path.read_bytes()
    letters, version, across, up, spacing, first_x, first_z, base, step = struct.unpack_from("<4sIII5f", data)
    if (letters, version, across, up) != (b"VDGR", 1, land.CELLS + 1, land.CELLS + 1):
        raise SystemExit(f"{path.name} is not the ground this script was written for")
    return np.frombuffer(data, "<u2", across * up, struct.calcsize("<4sIII5f")).reshape(up, across) * step + base


def main():
    assets = addon.assets_folder("Landscape")
    ground = read_ground(assets / "Landscape.ground")
    layout = built.read_layout(built.LAYOUT)

    axis = np.linspace(-WIDE_HALF, WIDE_HALF, WIDE_CELLS + 1)
    x, z = np.meshgrid(axis, axis)
    out = np.maximum(np.abs(x), np.abs(z))

    # Facets of the far land, as make_far_land shapes it, at the size of the ground's own.
    points = built.scattered(built.FACET_METERS, land.HALF, WIDE_HALF + 3 * built.FACET_METERS, 31)
    height = built.height_at(*points.T, layout) + built.lifted(*points.T, layout, 2 * built.FAR_BRINK)
    height[np.hypot(points[:, 0] - layout.capital[0], points[:, 1] - layout.capital[1]) < built.CITY_RADIUS] = built.CITY_LEVEL
    inner = np.linspace(-land.HALF, land.HALF, land.CELLS + 1)
    ix, iz = np.meshgrid(inner, inner)
    border = np.maximum(np.abs(ix), np.abs(iz)) == land.HALF
    edge = np.column_stack([ix[border], iz[border], ground[border]])
    corners, faces = built.triangulate(np.concatenate([edge, np.column_stack([points, height])]))
    tree = BVHTree.FromPolygons(corners.tolist(), faces.tolist())

    wide = np.zeros(x.shape)
    outside = out > land.HALF
    hits = [tree.ray_cast((px, pz, 5000.0), (0, 0, -1))[0] for px, pz in zip(x[outside], z[outside])]
    if any(hit is None for hit in hits):
        raise SystemExit("the facets do not cover the whole of the wide ground")
    wide[outside] = [hit.z for hit in hits]
    first = (WIDE_CELLS - land.CELLS) // 2
    wide[first:first + land.CELLS + 1, first:first + land.CELLS + 1] = ground

    base = float(np.floor(wide.min())) - 1.0
    step = float(np.ceil((wide.max() + 1.0 - base) / STEPS * 1000) / 1000)
    steps = np.rint((wide - base) / step)
    header = struct.pack("<4sIII5f", b"VDGR", 1, WIDE_CELLS + 1, WIDE_CELLS + 1, land.SPACING, -WIDE_HALF, -WIDE_HALF, base, step)
    (assets / "WideGround.ground").write_bytes(header + steps.astype("<u2").tobytes())
    print(f"WideGround.ground: {WIDE_CELLS + 1} samples a side, from {wide.min():.1f} to {wide.max():.1f} m in steps of {step * 1000:.0f} mm")


if __name__ == "__main__":
    main()
