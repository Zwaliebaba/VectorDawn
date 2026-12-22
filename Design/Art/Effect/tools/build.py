#!/usr/bin/env python3
"""Make the effect textures and write them as BC4 .dds files with mips.

  python Design/Art/Effect/tools/build.py            writes the .dds files beside the README
  python Design/Art/Effect/tools/build.py --preview  also writes preview.png

Every texture is one channel: how much light there is at a texel, from 0 to 1. The color is not in
the texture. The game multiplies it by the light of the vertex, so one flash serves both sides.

Everything is computed from a fixed seed, so a rebuild gives the same bytes. Needs numpy; the
preview needs Pillow as well. Neither is linked into the game (AGENTS.md R14).
"""

from __future__ import annotations

import argparse
import struct
from pathlib import Path

import numpy as np

SIZE = 256
SEED = 20261222
HERE = Path(__file__).resolve().parent.parent


def grid(size: int = SIZE, supersample: int = 4):
    """Texel centers from -1 to 1 in x and y, supersampled so that thin streaks do not alias."""
    n = size * supersample
    axis = (np.arange(n) + 0.5) / n * 2.0 - 1.0
    x, y = np.meshgrid(axis, axis)
    return x, y


def downsample(image: np.ndarray, factor: int) -> np.ndarray:
    h, w = image.shape
    return image.reshape(h // factor, factor, w // factor, factor).mean(axis=(1, 3))


def edge_fade(r: np.ndarray, start: float = 0.8) -> np.ndarray:
    """One inside `start`, falling to zero at the rim: no texture may be lit at its edge."""
    t = np.clip((1.0 - r) / (1.0 - start), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def value_noise(x: np.ndarray, y: np.ndarray, cells: int, rng: np.random.Generator) -> np.ndarray:
    """Smooth noise from 0 to 1 over the square, `cells` lumps across."""
    lattice = rng.random((cells + 2, cells + 2))
    u = (x * 0.5 + 0.5) * cells
    v = (y * 0.5 + 0.5) * cells
    iu = np.clip(np.floor(u).astype(int), 0, cells)
    iv = np.clip(np.floor(v).astype(int), 0, cells)
    fu = u - iu
    fv = v - iv
    fu = fu * fu * (3 - 2 * fu)
    fv = fv * fv * (3 - 2 * fv)
    top = lattice[iv, iu] * (1 - fu) + lattice[iv, iu + 1] * fu
    bottom = lattice[iv + 1, iu] * (1 - fu) + lattice[iv + 1, iu + 1] * fu
    return top * (1 - fv) + bottom * fv


def make_glow() -> np.ndarray:
    """A soft round light: a bolt's halo, the bloom of a dash, anything that only has to glow."""
    x, y = grid()
    r = np.hypot(x, y)
    return np.exp(-(r / 0.38) ** 2) * edge_fade(r, 0.6)


def facet(inside: np.ndarray, soft: float = 0.012) -> np.ndarray:
    """A hard edge, softened over a texel or so: one where `inside` is positive, zero where it is negative."""
    return np.clip(inside / soft + 0.5, 0.0, 1.0)


def shard(x: np.ndarray, y: np.ndarray, at: float, length: float, half_width: float, widest: float = 0.25) -> np.ndarray:
    """A flat-sided shard from the middle outward: a kite, widest `widest` of the way along, brighter at its root."""
    dx, dy = np.cos(at), np.sin(at)
    along = (x * dx + y * dy) / length
    across = np.abs(-x * dy + y * dx)
    width = half_width * np.where(along < widest, along / widest, (1.0 - along) / (1.0 - widest))
    return facet(width - across) * (along > 0) * (along < 1) * (1.0 - 0.6 * np.clip(along, 0, 1))


def make_flash_front(rng: np.random.Generator) -> np.ndarray:
    """A muzzle flash seen down the barrel: flat-sided shards around a hot middle, over a faint bloom.

    The concept art is hard planes that glow, not smoke, so a flash is cut from facets like everything else.
    """
    x, y = grid()
    r = np.hypot(x, y)
    image = 0.30 * np.exp(-(r / 0.42) ** 2)
    shards = 8
    for index in range(shards):
        at = (index + rng.uniform(-0.2, 0.2)) * 2 * np.pi / shards
        long = index % 2 == 0
        image = np.maximum(image, shard(x, y, at, rng.uniform(0.75, 0.92) if long else rng.uniform(0.4, 0.55), 0.10 if long else 0.13))
    # The middle: an octagon, hotter than any shard.
    octagon = np.maximum(np.maximum(np.abs(x), np.abs(y)), (np.abs(x) + np.abs(y)) / np.sqrt(2))
    image = np.maximum(image, facet(0.17 - octagon))
    return np.clip(image, 0.0, 1.0) * edge_fade(r, 0.9)


def make_flash_side(rng: np.random.Generator) -> np.ndarray:
    """A muzzle flash seen from the side: the muzzle is at the left edge's middle and the shards go right."""
    x, y = grid()
    mx = x + 1.0  # the muzzle is the origin
    r = np.hypot(mx / 2.0, y)
    image = 0.30 * np.exp(-((mx - 0.5) / 0.7) ** 2 - (y / 0.35) ** 2) * np.clip(mx / 0.3, 0.0, 1.0)  # no bloom behind the muzzle
    image = np.maximum(image, shard(mx, y, 0.0, 1.85, 0.20, 0.2) * 0.85)
    for at, length, half_width in ((0.42, 1.0, 0.11), (-0.38, 1.1, 0.12), (0.85, 0.55, 0.08), (-0.9, 0.5, 0.08)):
        image = np.maximum(image, shard(mx, y, at + rng.uniform(-0.05, 0.05), length, half_width) * 0.8)
    # A hot core along the barrel's line.
    image = np.maximum(image, shard(mx, y, 0.0, 1.1, 0.07, 0.15) * 1.6)
    rim = np.minimum(1 - np.abs(y), 1 - x)
    return np.clip(image, 0.0, 1.0) * np.clip(rim / 0.1, 0.0, 1.0)


def make_sparks(rng: np.random.Generator) -> np.ndarray:
    """Sparks thrown from a point: thin streaks with bright heads, no two alike."""
    x, y = grid()
    r = np.hypot(x, y)
    image = np.exp(-(r / 0.07) ** 2)
    for _ in range(26):
        at = rng.uniform(0, 2 * np.pi)
        start = rng.uniform(0.05, 0.35)
        end = start + rng.uniform(0.2, 0.55)
        end = min(end, 0.92)
        width = rng.uniform(0.006, 0.014)
        dx, dy = np.cos(at), np.sin(at)
        along = x * dx + y * dy
        across = -x * dy + y * dx
        inside = np.clip((along - start) / (end - start), 0.0, 1.0)
        streak = np.exp(-(across / width) ** 2) * (along > start) * (along < end) * inside**2
        head = np.exp(-(((along - end) ** 2 + across**2) / (width * 2.2) ** 2))
        image += (streak + head) * rng.uniform(0.5, 1.0)
    return np.clip(image, 0.0, 1.0) * edge_fade(r, 0.9)


def make_shield_ripple() -> np.ndarray:
    """A hit on a shield: a ring, brightest at its outer edge, showing the cells the shield is made of."""
    x, y = grid()
    r = np.hypot(x, y)
    ring = np.exp(-((r - 0.72) / 0.10) ** 2) + 0.35 * np.clip(r / 0.72, 0, 1) ** 3 * (r < 0.72)
    # Hexagonal cells: distance to the nearest cell center in a triangular lattice.
    scale = 5.5
    q = np.stack([x * scale, y * scale], axis=-1)
    basis = np.array([[1.0, 0.0], [0.5, np.sqrt(3) / 2]])
    coords = q @ np.linalg.inv(basis)
    base = np.floor(coords)
    nearest = np.full(x.shape, 1e9)
    second = np.full(x.shape, 1e9)
    for di in (0, 1):
        for dj in (0, 1):
            center = (base + np.array([di, dj])) @ basis
            d = np.hypot(q[..., 0] - center[..., 0], q[..., 1] - center[..., 1])
            closer = d < nearest
            second = np.where(closer, nearest, np.minimum(second, d))
            nearest = np.where(closer, d, nearest)
    walls = np.exp(-((second - nearest) / 0.09) ** 2)
    image = ring * (0.45 + 0.9 * walls)
    return np.clip(image, 0.0, 1.0) * edge_fade(r, 0.86)


def mip_chain(image: np.ndarray) -> list[np.ndarray]:
    chain = [image]
    while chain[-1].shape[0] > 1:
        chain.append(downsample(chain[-1], 2))
    return chain


def encode_bc4(image: np.ndarray) -> bytes:
    """One channel, 0 to 1, as BC4_UNORM blocks. A mip smaller than a block is padded by repeating its edge."""
    h, w = image.shape
    values = np.clip(np.rint(image * 255.0), 0, 255).astype(np.int32)
    ph, pw = max(4, (h + 3) // 4 * 4), max(4, (w + 3) // 4 * 4)
    values = np.pad(values, ((0, ph - h), (0, pw - w)), mode="edge")
    blocks = values.reshape(ph // 4, 4, pw // 4, 4).transpose(0, 2, 1, 3).reshape(-1, 16)
    high = blocks.max(axis=1)
    low = blocks.min(axis=1)
    # red0 > red1 selects the mode with six values between the two ends. A flat block has red0 == red1,
    # which is the other mode, where index 0 is still red0: every texel takes index 0.
    weights = np.array([[8, 0], [0, 8], [6, 1], [5, 2], [4, 3], [3, 4], [2, 5], [1, 6]], dtype=np.float64)
    weights[0] = [7, 0]
    weights[1] = [0, 7]
    palette = (high[:, None] * weights[:, 0] + low[:, None] * weights[:, 1]) / 7.0
    index = np.abs(blocks[:, :, None] - palette[:, None, :]).argmin(axis=2)
    index[high == low] = 0
    bits = np.zeros(len(blocks), dtype=np.uint64)
    for texel in range(16):
        bits |= index[:, texel].astype(np.uint64) << np.uint64(3 * texel)
    out = bytearray()
    for block in range(len(blocks)):
        out += bytes((int(high[block]), int(low[block])))
        out += int(bits[block]).to_bytes(6, "little")
    return bytes(out)


def decode_bc4(data: bytes, width: int, height: int) -> np.ndarray:
    """The reverse of encode_bc4, to check a file by what a GPU would read from it."""
    pw, ph = max(4, (width + 3) // 4 * 4), max(4, (height + 3) // 4 * 4)
    out = np.zeros((ph, pw))
    offset = 0
    for by in range(ph // 4):
        for bx in range(pw // 4):
            r0, r1 = data[offset], data[offset + 1]
            bits = int.from_bytes(data[offset + 2 : offset + 8], "little")
            offset += 8
            if r0 > r1:
                pal = [r0, r1] + [((7 - i) * r0 + i * r1) / 7 for i in range(1, 7)]
            else:
                pal = [r0, r1] + [((5 - i) * r0 + i * r1) / 5 for i in range(1, 5)] + [0, 255]
            for texel in range(16):
                out[by * 4 + texel // 4, bx * 4 + texel % 4] = pal[(bits >> (3 * texel)) & 7]
    return out[:height, :width] / 255.0


DDS_MAGIC = b"DDS "
DDSD_CAPS, DDSD_HEIGHT, DDSD_WIDTH, DDSD_PIXELFORMAT, DDSD_MIPMAPCOUNT, DDSD_LINEARSIZE = 0x1, 0x2, 0x4, 0x1000, 0x20000, 0x80000
DDPF_FOURCC = 0x4
DDSCAPS_COMPLEX, DDSCAPS_TEXTURE, DDSCAPS_MIPMAP = 0x8, 0x1000, 0x400000
DXGI_FORMAT_BC4_UNORM = 80
D3D10_RESOURCE_DIMENSION_TEXTURE2D = 3


def write_dds(path: Path, chain: list[np.ndarray]) -> None:
    """A .dds file with the DX10 header, which names the format by its DXGI number and leaves nothing to guess."""
    top = chain[0]
    payload = [encode_bc4(level) for level in chain]
    header = struct.pack(
        "<4s7I44x",
        DDS_MAGIC,
        124,
        DDSD_CAPS | DDSD_HEIGHT | DDSD_WIDTH | DDSD_PIXELFORMAT | DDSD_MIPMAPCOUNT | DDSD_LINEARSIZE,
        top.shape[0],
        top.shape[1],
        len(payload[0]),
        0,
        len(chain),
    )
    pixel_format = struct.pack("<2I4s5I", 32, DDPF_FOURCC, b"DX10", 0, 0, 0, 0, 0)
    caps = struct.pack("<5I", DDSCAPS_COMPLEX | DDSCAPS_TEXTURE | DDSCAPS_MIPMAP, 0, 0, 0, 0)
    dx10 = struct.pack("<5I", DXGI_FORMAT_BC4_UNORM, D3D10_RESOURCE_DIMENSION_TEXTURE2D, 0, 1, 0)
    data = header + pixel_format + caps + dx10
    assert len(data) == 4 + 124 + 20
    path.write_bytes(data + b"".join(payload))


def build() -> dict[str, np.ndarray]:
    rng = np.random.default_rng(SEED)
    made = {
        "glow": make_glow(),
        "flash_front": make_flash_front(rng),
        "flash_side": make_flash_side(rng),
        "sparks": make_sparks(rng),
        "shield_ripple": make_shield_ripple(),
    }
    return {name: downsample(np.clip(image, 0.0, 1.0), image.shape[0] // SIZE) for name, image in made.items()}


def write_preview(textures: dict[str, np.ndarray], path: Path) -> None:
    """Each texture as the game would show it: added to the sky and to dark ground, in both sides' colors."""
    from PIL import Image

    sky = np.array([0.32, 0.49, 0.66])
    ground = np.array([0.10, 0.12, 0.08])
    # The colors of the concept art: the player's lime green, the red of the towers on the far hill,
    # the cyan of the hologram for a shield, and the amber of the ground lamps for hot metal.
    own = np.array([0.45, 1.0, 0.12])
    hostile = np.array([1.0, 0.12, 0.08])
    shield = np.array([0.25, 0.85, 1.0])
    plating = np.array([1.0, 0.7, 0.25])
    tints = {"glow": (own, hostile), "flash_front": (own, hostile), "flash_side": (own, hostile), "sparks": (plating, plating), "shield_ripple": (shield, shield)}
    rows = []
    for back in (sky, ground):
        for which in (0, 1):
            row = []
            for name, image in textures.items():
                tint = tints[name][which]
                # A hot middle goes toward white, as the effect pipeline's brightness above one does.
                light = image[..., None] * tint * 1.8 + (image[..., None] ** 3) * 0.8
                cover = image[..., None] * 0.6
                row.append(back * (1 - cover) + light)
            rows.append(np.concatenate(row, axis=1))
    picture = np.clip(np.concatenate(rows, axis=0), 0.0, 1.0)
    encoded = np.where(picture <= 0.0031308, picture * 12.92, 1.055 * picture ** (1 / 2.4) - 0.055)
    Image.fromarray(np.rint(encoded * 255).astype(np.uint8)).save(path)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--preview", action="store_true", help="also write preview.png")
    arguments = parser.parse_args()
    textures = build()
    decoded: dict[str, np.ndarray] = {}
    for name, image in textures.items():
        chain = mip_chain(image)
        write_dds(HERE / f"{name}.dds", chain)
        # What the GPU will read back is what was meant, within what four bits a block can say.
        top = decode_bc4(encode_bc4(chain[0]), SIZE, SIZE)
        worst = float(np.abs(top - chain[0]).max())
        decoded[name] = top
        size = (HERE / f"{name}.dds").stat().st_size
        print(f"{name}.dds: {SIZE}x{SIZE}, {len(chain)} mips, {size} bytes, worst error {worst * 255:.1f}/255")
    if arguments.preview:
        write_preview(decoded, HERE / "preview.png")  # from the compressed texels, as the GPU reads them


if __name__ == "__main__":
    main()
