"""Studio sheet for the two CMO files. Run with the Model directory as argument."""
from pathlib import Path
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from render import read_cmo, scene, tris_of

def unit(x):
    return x / np.maximum(np.linalg.norm(x, axis=-1, keepdims=True), 1e-12)

def basis(view):
    right = unit(np.cross([0, 1, 0], view))
    return np.array([right, np.cross(right, view), view]).T

def raster(tri, width, height, scale, axes, center, depth_only=False):
    q = (tri - center) @ axes
    q[:, :, :2] = q[:, :, :2] * scale + [width / 2, height / 2]
    depth = np.full((height, width), -10., dtype=np.float32)
    if not depth_only:
        face = np.full(depth.shape, -1, dtype=int)
        weights = np.zeros((*depth.shape, 3), dtype=np.float32)
    lower = np.maximum(0, np.floor(q[:, :, :2].min(1)).astype(int))
    upper = np.minimum([width, height], np.ceil(q[:, :, :2].max(1)).astype(int))
    ab, ac = q[:, 1] - q[:, 0], q[:, 2] - q[:, 0]
    det = ab[:, 0] * ac[:, 1] - ab[:, 1] * ac[:, 0]
    for i in np.flatnonzero(det < -1e-7):
        x0, y0 = lower[i]
        x1, y1 = upper[i]
        if x1 <= x0 or y1 <= y0:
            continue
        x = np.arange(x0, x1)[None, :] + .5 - q[i, 0, 0]
        y = np.arange(y0, y1)[:, None] + .5 - q[i, 0, 1]
        b = (x * ac[i, 1] - y * ac[i, 0]) / det[i]
        c = (y * ab[i, 0] - x * ab[i, 1]) / det[i]
        a = 1 - b - c
        z = q[i, 0, 2] + b * ab[i, 2] + c * ac[i, 2]
        region = np.s_[y0:y1, x0:x1]
        mask = (a >= -1e-6) & (b >= -1e-6) & (c >= -1e-6) & (z > depth[region])
        depth[region][mask] = z[mask]
        if not depth_only:
            face[region][mask] = i
            weights[region][mask] = np.stack([a[mask], b[mask], c[mask]], 1)
    if depth_only:
        return depth
    return face, weights

def visibility(tri, pos, normal, light, center, radius):
    axes = basis(light)
    side = 1536
    scale = (side / 2 - 5) / radius
    depth = raster(tri, side, side, scale, axes, center, True)
    pt = (pos + normal * (1.6 / scale) - center) @ axes
    x, y = (pt[:, :2] * scale + side / 2).astype(int).T
    result = np.zeros(len(x))
    for dx in (-1, 0, 1):
        for dy in (-1, 0, 1):
            result += depth[y + dy, x + dx] < pt[:, 2] + 1.2 / scale
    return (result / 9)[:, None]

def studio(groups, materials, yaw, pitch, width, height, scale, center, aa=2):
    yaw, pitch = np.radians([yaw, pitch])
    view = np.array([np.sin(yaw)*np.cos(pitch), np.sin(pitch), np.cos(yaw)*np.cos(pitch)])
    axes = basis(view)
    tri = np.concatenate([g[0] for g in groups])
    normals = np.concatenate([g[1] for g in groups])
    ids = np.repeat(np.arange(len(groups)), [len(g[0]) for g in groups])
    face, weights = raster(tri, width*aa, height*aa, scale*aa, axes, center)
    hit = face >= 0
    f, w = face[hit], weights[hit, :, None]
    pos = (tri[f] * w).sum(1)
    normal = unit((normals[f] * w).sum(1))
    def field(key):
        return np.array([m[key] for m in materials])[ids[f]]
    diffuse = field("diffuse")[:, :3]
    emission = field("emissive")[:, :3]
    spec = field("specular")[:, :3]
    power = field("power")[:, None]
    radius = np.linalg.norm(tri - center, axis=-1).max()
    # Warm side light, cool sky, and a reflected horizon on polished surfaces.
    sun = axes @ unit([.89, -.96, -.38])
    fill = axes @ unit([-.78, -.48, .82])
    def cosine(direction):
        return np.maximum(0, normal @ direction)[:, None]
    def shine(direction):
        return cosine(unit(direction + view)) ** power
    sky = np.clip(.5 + .5 * normal[:, 1:2], 0, 1)
    ambient = sky * [.26, .40, .69] + (1 - sky) * [.155, .143, .095]
    color = diffuse * ambient
    for light, energy in [(sun, [3.7, 3.18, 2.05]), (fill, [.32, .43, .63])]:
        vis = visibility(tri, pos, normal, light, center, radius)
        color += vis * energy * (diffuse * cosine(light) + 2 * spec * shine(light))
    fresnel = (1 - np.clip(cosine(view), 0, 1)) ** 4
    color += spec * fresnel * [.64, .91, 1.42]
    reflection = 2 * normal * cosine(view) - view
    glass = (power >= 64)
    highlight = np.exp(-((reflection[:, 1:2] + .18) / .065)**2)
    color += glass * (highlight * [1.2, .68, .18] + [1.8, 1.1, .28] * cosine(axes @ unit([.44, 0, 1]))**90)
    color += emission
    color = np.clip((color * (2.51*color+.03))/(color*(2.43*color+.59)+.14), 0, 1)
    y, x = np.ogrid[-1:1:complex(height*aa), -1:1:complex(width*aa)]
    bg = np.exp(-1.25*(x*x + (y+.23)**2))
    frame = np.uint8([20, 29, 43] + bg[..., None] * [43, 54, 68])
    frame[hit] = np.uint8(255 * color ** (1/2.2))
    return Image.fromarray(frame).resize((width, height), Image.Resampling.LANCZOS)

class Models:
    def __init__(self, path):
        self.body, self.weapon = [read_cmo(Path(path) / (name + ".cmo"))[0] for name in ("soldier", "rifle")]

        animated = Path(path) / "rifle_animated.cmo"
        if animated.exists():
            self.weapon = read_cmo(animated)[0]

    def pose(self, clip, key, yaw, pitch, width, height, scale, center=(0, .93, 0)):
        groups = scene(self.body, self.weapon, clip, key, clip is not None)
        mats = self.body["materials"] + (self.weapon["materials"] if clip else [])
        return studio(groups, mats, yaw, pitch, width, height, scale, center)

    def rifle(self, yaw, pitch, width, height, scale, center=(0, .07, .125)):
        vb = self.weapon["vbs"][0]
        groups = tris_of(self.weapon, vb["p"].astype(float), vb["n"].astype(float))
        return studio(groups, self.weapon["materials"], yaw, pitch, width, height, scale, center)

def sheet(rows, path):
    width = sum(im.width for _, im in rows[0])
    height = sum(row[0][1].height + 40 for row in rows)
    out = Image.new("RGB", (width, height), (14, 21, 31))
    draw = ImageDraw.Draw(out)
    try:
        font = ImageFont.truetype("segoeuib.ttf", 16)
    except OSError:
        font = ImageFont.load_default()
    y = 0
    for row in rows:
        x = 0
        for title, im in row:
            draw.text((x+18, y+9), title, fill=(204, 238, 151), font=font)
            out.paste(im, (x, y+40))
            x += im.width
        y += row[0][1].height + 40
    out.save(path)

if __name__ == "__main__":
    d = Path(sys.argv[1])
    model = Models(d)
    def pose(clip, key, yaw):
        return model.pose(clip, key, yaw, 7, 420, 540, 264)
    sheet([[("FRONT", pose(None, 0, 0)), ("BACK", pose(None, 0, 151)),
            ("LOW READY", pose("Idle", 0, -22)), ("AIM", pose("Aim", 0, -53))],
           [("RIFLE   /   PROFILE", model.rifle(-90, 2, 840, 320, 850)),
            ("RIFLE   /   THREE-QUARTER", model.rifle(-54, 19, 840, 320, 855))],
           [("WALK", pose("Walk", 0, 61)), ("RUN", pose("Run", 21, -74)),
            ("SPRINT", pose("Sprint", 19, -75)), ("AIM   /   REAR", model.pose("Aim", 0, -133, 7, 420, 540, 264, (0, .93, .195)))],
           [("STRAFE LEFT", pose("StrafeLeft", 20, -8)), ("STRAFE RIGHT", pose("StrafeRight", 20, -8)),
            ("HIT REACTION", pose("HitReaction", 3, -34)),
            ("REAR", pose("Idle", 0, -158))],
           [("RUN BACKWARD", pose("RunBackward", 8, 74)), ("JUMP   /   PUSH", pose("Jump", 6, 61)),
            ("JUMP   /   TOP", pose("Jump", 28, 61)), ("JUMP   /   LANDING", pose("Jump", 54, 61))],
           [("BACK", model.pose("Death", 90, -64, 24, 420, 270, 182, (0, .35, -.72))),
            ("FORWARD", model.pose("DeathForward", 84, -64, 24, 420, 270, 182, (0, .35, .72))),
            ("LEFT", model.pose("DeathLeft", 78, 12, 24, 420, 270, 182, (.72, .35, 0))),
            ("RIGHT", model.pose("DeathRight", 78, -12, 24, 420, 270, 182, (-.72, .35, 0)))],
           [("SHOOT   /   RECOIL", model.pose("Shoot", 3, -67, 6, 420, 540, 264, (0, .93, .32))),
            ("RELOAD   /   RELEASE", pose("Reload", 27, -33)),
            ("RELOAD   /   EXCHANGE", pose("Reload", 53, -33)),
            ("RELOAD   /   INSERT", pose("Reload", 75, -33))]],
          d / "preview.png")

    model.weapon = read_cmo(d / "autorifle.cmo")[0]
    middle = (0, -.005, .125)
    sheet([[("AUTORIFLE   /   PROFILE", model.rifle(-90, 2, 840, 400, 850, middle)),
            ("AUTORIFLE   /   THREE-QUARTER", model.rifle(-54, 19, 840, 400, 790, middle))],
           [("LOW READY", pose("Idle", 0, -22)), ("AIM", pose("Aim", 0, -53)), ("RUN", pose("Run", 21, -74)),
            ("RELOAD   /   EXCHANGE", pose("Reload", 42, -33))]],
          d / "autorifle_preview.png")
