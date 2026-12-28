#!/usr/bin/env python3
"""Make the tiling surfaces and write them as BC5 .dds files with mips.

Two files a surface, both two channels: `<name>_tone.dds` holds how light the surface is against its own color and how
rough it is, `<name>_relief.dds` holds which way it leans. Everything is computed from a fixed seed on a torus, so the
edges of a tile meet. See the README beside this folder for what the numbers mean.

Run: python Design/Art/Surface/tools/build.py [--preview]
"""

from __future__ import annotations

import struct
import sys
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[4]
ASSETS = ROOT / "VectorDawn" / "Assets" / "Surfaces"
PREVIEW = Path(__file__).resolve().parents[1] / "preview.png"
SIZE = 1024
SUPERSAMPLE = 2
SEED = 20261228

# The byte that means the middle: no change of tone, the surface's own roughness, no lean. FacePS.hlsl has it too.
MIDDLE = 128
# How far a tone goes to each side of the middle, as a share of the surface's own color.
TONE_RANGE = 0.5
# The steepest lean a relief can hold, as the sideways part of a normal of length one.
LEAN_RANGE = 0.5
# The steepest wall of a cut, as a slope.
STEEPEST = 0.35


def smooth(edge0: float, edge1: float, x: np.ndarray) -> np.ndarray:
    t = np.clip((x - edge0) / (edge1 - edge0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def waves(rng: np.random.Generator, x: np.ndarray, y: np.ndarray, lowest: int, highest: int, count: int) -> np.ndarray:
    """Soft noise that repeats over a tile, from -1 to 1: whole numbers of waves across it. x and y go from 0 to 1."""
    total = np.zeros_like(x)
    weight = 0.0
    made = 0
    while made < count:
        a, b = rng.integers(-highest, highest + 1, 2)
        length = float(np.hypot(a, b))
        if not lowest <= length <= highest:
            continue
        share = lowest / length
        total += share * np.sin(2.0 * np.pi * (a * x + b * y + rng.random()))
        weight += share * share
        made += 1
    return np.clip(total / (2.2 * np.sqrt(weight / 2.0)), -1.0, 1.0)


def groove(distance: np.ndarray, width: float) -> np.ndarray:
    """One at a cut, zero past half its width, with a soft wall."""
    return 1.0 - smooth(0.2 * width, 0.5 * width, distance)


def to_edge(x: np.ndarray, start: float, size: float) -> np.ndarray:
    return np.minimum(x - start, start + size - x)


# Slabs of the paving, in quarters of a tile: where each starts and how many quarters it is wide and high. They cover it once.
PAVING_SLABS = [(0, 0, 2, 2), (2, 0, 1, 1), (3, 0, 1, 2), (2, 1, 1, 2), (0, 2, 1, 1), (1, 2, 1, 2), (0, 3, 1, 1), (2, 3, 2, 1), (3, 2, 1, 1)]
# The panels of the plate, the same way.
PLATE_PANELS = [(0, 0, 3, 2), (3, 0, 1, 3), (0, 2, 1, 2), (1, 2, 2, 1), (1, 3, 3, 1)]


def cut_up(x: np.ndarray, y: np.ndarray, pieces: list[tuple[int, int, int, int]]) -> tuple[np.ndarray, np.ndarray]:
    """For each texel its piece, and how far it is from that piece's edge as a share of the tile."""
    which = np.full(x.shape, -1)
    edge = np.zeros_like(x)
    for index, (left, top, wide, high) in enumerate(pieces):
        inside = (x >= left / 4) & (x < (left + wide) / 4) & (y >= top / 4) & (y < (top + high) / 4)
        assert not (which[inside] >= 0).any(), "two pieces lie on one place"
        which[inside] = index
        edge[inside] = np.minimum(to_edge(x, left / 4, wide / 4), to_edge(y, top / 4, high / 4))[inside]
    assert (which >= 0).all(), "a place has no piece"
    return which, edge


Surface = tuple[np.ndarray, np.ndarray, np.ndarray]


def make_paving(rng: np.random.Generator, x: np.ndarray, y: np.ndarray, meters: float) -> Surface:
    """Slabs with clean cuts between them, each printed in its own direction."""
    which, edge = cut_up(x, y, PAVING_SLABS)
    tone, rough, height = np.zeros_like(x), np.zeros_like(x), np.zeros_like(x)
    for index in range(len(PAVING_SLABS)):
        here = which == index
        along = x if rng.random() < 0.5 else y
        lines = np.cos(2.0 * np.pi * 80.0 * along)  # a printed line every 5 cm
        height[here] = (0.0005 * lines)[here]
        tone[here] = (0.15 * (rng.random() - 0.5) + 0.018 * lines)[here]
        rough[here] = 0.5 * (rng.random() - 0.5)
    worn = waves(rng, x, y, 2, 14, 60)
    tone += 0.045 * worn
    rough += 0.3 * worn
    cut = groove(edge * meters, 0.022)
    return tone - 0.30 * cut, rough + 0.8 * cut, height - 0.004 * cut


def make_plate(rng: np.random.Generator, x: np.ndarray, y: np.ndarray, meters: float) -> Surface:
    """Panels laid down in level layers, a few of which show."""
    which, edge = cut_up(x, y, PLATE_PANELS)
    layers = 64  # one every 6 cm
    layer = np.minimum((y * layers).astype(int), layers - 1)
    within = y * layers - layer
    height = 0.0008 * np.sin(np.pi * within)
    tone = 0.05 * (rng.random(layers) - 0.5)[layer]
    rough = 0.6 * (rng.random(layers) - 0.5)[layer]
    for index in range(len(PLATE_PANELS)):
        here = which == index
        tone[here] += 0.13 * (rng.random() - 0.5)
        rough[here] += 0.4 * (rng.random() - 0.5)
    tone += 0.03 * waves(rng, x, y, 1, 8, 40)
    cut = groove(edge * meters, 0.024)
    return tone - 0.28 * cut, rough + 0.8 * cut, height - 0.004 * cut


def make_rock(rng: np.random.Generator, x: np.ndarray, y: np.ndarray, meters: float) -> Surface:
    """Flat chips, each leaning its own way: facets again, too small to be a model's."""
    cells = 150
    nearest = np.full(x.shape, 9.0)
    second = np.full(x.shape, 9.0)
    tone, rough, height = np.zeros_like(x), np.zeros_like(x), np.zeros_like(x)
    for _ in range(cells):
        px, py = rng.random(2)
        dx, dy = (x - px + 0.5) % 1.0 - 0.5, (y - py + 0.5) % 1.0 - 0.5
        distance = np.hypot(dx, dy)
        closer = distance < nearest
        second = np.where(closer, nearest, np.minimum(second, distance))
        nearest = np.where(closer, distance, nearest)
        lean_x, lean_y = rng.normal(0.0, 0.07, 2)
        tone = np.where(closer, 0.13 * (rng.random() - 0.5), tone)
        rough = np.where(closer, 0.8 * (rng.random() - 0.5), rough)
        height = np.where(closer, meters * (lean_x * dx + lean_y * dy), height)
    crack = groove((second - nearest) * meters, 0.02)
    tone += 0.05 * waves(rng, x, y, 1, 16, 60) - 0.02 * crack
    return tone, rough + 0.3 * crack, height - 0.001 * crack


# The surfaces the game knows (Game::SurfaceTexture), how many meters a tile covers and how it is made. FacePS.hlsl has the meters too.
SURFACES = {
    "paving": (4.0, make_paving),
    "plate": (4.0, make_plate),
    "rock": (8.0, make_rock),
}


def halved(image: np.ndarray) -> np.ndarray:
    return (image[0::2, 0::2] + image[1::2, 0::2] + image[0::2, 1::2] + image[1::2, 1::2]) / 4.0


def mip_chains(tone: np.ndarray, rough: np.ndarray, height: np.ndarray, meters: float) -> tuple[list[np.ndarray], list[np.ndarray]]:
    """The two textures of a surface, each a list of mips with two channels from -1 to 1."""
    texel = meters / tone.shape[0]
    slope_x = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) / (2.0 * texel)
    slope_y = (np.roll(height, -1, 0) - np.roll(height, 1, 0)) / (2.0 * texel)
    # Relief is gentle (style guide, section 6): a cut or a step has a wall that leans this much and no more.
    slope_x, slope_y = (STEEPEST * np.tanh(slope / STEEPEST) for slope in (slope_x, slope_y))
    length = np.sqrt(1.0 + slope_x**2 + slope_y**2)
    lean_x, lean_y = -slope_x / length, -slope_y / length
    # The mean is the middle, so that a tile seen from far away is the face's own color and the texture can stop there.
    tone = tone - tone.mean()
    rough = rough - rough.mean()
    square = lean_x**2 + lean_y**2
    for _ in range(int(np.log2(SUPERSAMPLE))):
        tone, rough, lean_x, lean_y, square = (halved(image) for image in (tone, rough, lean_x, lean_y, square))
    tones, reliefs = [], []
    while True:
        # Lean that a smaller mip averages away comes back as roughness, or a highlight would tighten with distance.
        lost = np.maximum(square - lean_x**2 - lean_y**2, 0.0)
        tones.append(np.stack([tone / TONE_RANGE, np.clip(rough + 6.0 * np.sqrt(lost), -1.0, 1.0)], axis=-1))
        reliefs.append(np.stack([lean_x / LEAN_RANGE, lean_y / LEAN_RANGE], axis=-1))
        if tone.shape[0] == 1:
            return tones, reliefs
        tone, rough, lean_x, lean_y, square = (halved(image) for image in (tone, rough, lean_x, lean_y, square))


def to_bytes(image: np.ndarray) -> np.ndarray:
    return np.clip(np.rint(image * 127.0) + MIDDLE, 0, 255).astype(np.int32)


def encode_channel(values: np.ndarray) -> np.ndarray:
    """One channel of bytes as BC4 blocks, eight bytes a row. A mip smaller than a block is padded by repeating its edge."""
    side = max(4, values.shape[0])
    values = np.pad(values, (0, side - values.shape[0]), mode="edge")
    blocks = values.reshape(side // 4, 4, side // 4, 4).transpose(0, 2, 1, 3).reshape(-1, 16)
    high, low = blocks.max(axis=1), blocks.min(axis=1)
    # Six values between the two ends. A flat block takes index 0, the first end, everywhere.
    weights = np.array([7, 0, 6, 5, 4, 3, 2, 1])
    palette = (high[:, None] * weights + low[:, None] * (7 - weights)) / 7.0
    index = np.abs(blocks[:, :, None] - palette[:, None, :]).argmin(axis=2)
    index[high == low] = 0
    bits = np.zeros(len(blocks), dtype=np.uint64)
    for texel in range(16):
        bits |= index[:, texel].astype(np.uint64) << np.uint64(3 * texel)
    out = np.zeros((len(blocks), 8), dtype=np.uint8)
    out[:, 0], out[:, 1] = high, low
    for byte in range(6):
        out[:, 2 + byte] = (bits >> np.uint64(8 * byte)) & np.uint64(255)
    return out


def encode_bc5(values: np.ndarray) -> bytes:
    """Two channels: a block of BC5 is a BC4 block of each."""
    return np.concatenate([encode_channel(values[..., 0]), encode_channel(values[..., 1])], axis=1).tobytes()


def decode_bc5(data: bytes, side: int) -> np.ndarray:
    """The reverse of encode_bc5, to check a file by what a GPU would read from it."""
    whole = max(4, side)
    blocks = np.frombuffer(data, np.uint8).reshape(-1, 2, 8).astype(np.uint64)
    bits = sum(blocks[:, :, 2 + byte] << np.uint64(8 * byte) for byte in range(6))
    index = np.stack([(bits >> np.uint64(3 * texel)) & np.uint64(7) for texel in range(16)], axis=-1).astype(int)
    weights = np.array([7, 0, 6, 5, 4, 3, 2, 1])[index]
    first, second = blocks[:, :, 0:1].astype(float), blocks[:, :, 1:2].astype(float)
    texels = (first * weights + second * (7 - weights)) / 7.0
    grid = texels.reshape(whole // 4, whole // 4, 2, 4, 4).transpose(0, 3, 1, 4, 2).reshape(whole, whole, 2)
    return grid[:side, :side]


DXGI_FORMAT_BC5_UNORM = 83


def write_dds(path: Path, chain: list[np.ndarray]) -> float:
    """A .dds file with the DX10 header. Returns the worst difference between a texel meant and a texel stored, of 255."""
    payload = [encode_bc5(to_bytes(level)) for level in chain]
    side = chain[0].shape[0]
    flags = 0x1 | 0x2 | 0x4 | 0x1000 | 0x20000 | 0x80000  # caps, height, width, pixel format, mip count, linear size
    header = struct.pack("<4s7I44x", b"DDS ", 124, flags, side, side, len(payload[0]), 0, len(chain))
    pixel_format = struct.pack("<2I4s5I", 32, 0x4, b"DX10", 0, 0, 0, 0, 0)
    caps = struct.pack("<5I", 0x8 | 0x1000 | 0x400000, 0, 0, 0, 0)  # complex, texture, mipmap
    dx10 = struct.pack("<5I", DXGI_FORMAT_BC5_UNORM, 3, 0, 1, 0)  # 3: a two-dimensional texture
    path.write_bytes(header + pixel_format + caps + dx10 + b"".join(payload))
    return max(float(np.abs(decode_bc5(data, level.shape[0]) - to_bytes(level)).max()) for data, level in zip(payload, chain))


def write_preview(made: dict[str, tuple[list[np.ndarray], list[np.ndarray]]]) -> None:
    """Each surface twice across, under a sun from the upper left: its tone and relief on a middle gray."""
    from PIL import Image

    sun = np.array([-0.55, -0.45, 0.70])
    rows = []
    for tones, reliefs in made.values():
        tone, lean = tones[1][..., 0] * TONE_RANGE, reliefs[1] * LEAN_RANGE
        up = np.sqrt(np.maximum(1.0 - (lean**2).sum(-1), 0.0))
        light = 0.25 + np.maximum(lean[..., 0] * sun[0] + lean[..., 1] * sun[1] + up * sun[2], 0.0)
        rows.append(np.tile(0.35 * (1.0 + tone) * light, (1, 2)))
    image = np.clip(np.concatenate(rows), 0.0, 1.0) ** (1.0 / 2.2)
    Image.fromarray(np.rint(image * 255.0).astype(np.uint8)).save(PREVIEW)


def main() -> int:
    ASSETS.mkdir(parents=True, exist_ok=True)
    middle = (np.arange(SIZE * SUPERSAMPLE) + 0.5) / (SIZE * SUPERSAMPLE)
    x, y = np.meshgrid(middle, middle)
    made = {}
    for index, (name, (meters, make)) in enumerate(SURFACES.items()):
        # A seed of its own for each, so that a change to one leaves the others as they are.
        tone, rough, height = make(np.random.default_rng(SEED + index), x, y, meters)
        made[name] = mip_chains(tone, rough, height, meters)
        for kind, chain in zip(("tone", "relief"), made[name]):
            worst = write_dds(ASSETS / f"{name}_{kind}.dds", chain)
            print(f"{name}_{kind}: {len(chain)} mips, from {chain[0].min():+.2f} to {chain[0].max():+.2f}, stored within {worst:.0f} of 255")
    if "--preview" in sys.argv[1:]:
        write_preview(made)
    return 0


if __name__ == "__main__":
    sys.exit(main())
