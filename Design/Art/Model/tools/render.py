"""Software preview rendered from the .cmo files themselves (not from rig.py)."""
import sys, math, numpy as np
from PIL import Image, ImageDraw
from cmo_io import read_cmo

def pose_globals(mesh, clip=None, key_time_index=0):
    bones = mesh["bones"]; nb = len(bones)
    loc = [b["local"].astype(np.float64) for b in bones]
    if clip is not None:
        c = next(c for c in mesh["clips"] if c["name"] == clip)
        times = np.unique(c["keys"]["t"]); t = times[key_time_index % len(times)]
        for k in c["keys"][c["keys"]["t"] == t]:
            loc[int(k["b"])] = k["m"].astype(np.float64)
    g = [None] * nb
    for i, b in enumerate(bones):                       # row-vector convention
        g[i] = loc[i] if b["parent"] < 0 else loc[i] @ g[b["parent"]]
    return g

def skinned(mesh, g):
    vb = mesh["vbs"][0]; sk = mesh["skin"][0]
    P = np.c_[vb["p"].astype(np.float64), np.ones(len(vb))]
    N = vb["n"].astype(np.float64)
    pal = [b["inv"].astype(np.float64) @ g[i] for i, b in enumerate(mesh["bones"])]
    outP = np.zeros((len(vb), 3)); outN = np.zeros((len(vb), 3))
    for j in range(4):
        w = sk["w"][:, j]
        if not w.any(): continue
        M = np.stack([pal[i] for i in sk["i"][:, j]])
        outP += w[:, None] * np.einsum("vi,vij->vj", P, M)[:, :3]
        outN += w[:, None] * np.einsum("vi,vij->vj", N, M[:, :3, :3])
    return outP, outN

def tris_of(mesh, P, N=None):
    ib = mesh["ibs"][0].astype(int); out = []
    for mat, _, _, start, prims in mesh["submeshes"]:
        m = mesh["materials"][mat]
        idx = ib[start:start + 3 * prims].reshape(-1, 3)
        out.append((P[idx], None if N is None else N[idx], m["diffuse"][:3], m["emissive"][:3]))
    return out

def draw(tri_sets, yaw, pitch, W=420, H=560, scale=270, center=(0, 0.93, 0), bg=(38, 42, 50)):
    """Orthographic z-buffer render. Uses per-vertex normals when given, else face normals."""
    cy, sy, cp, sp = math.cos(yaw), math.sin(yaw), math.cos(pitch), math.sin(pitch)
    right = np.array([cy, 0, -sy]); fwd = np.array([sy * cp, sp, cy * cp]); up = np.cross(fwd, right)
    img = np.zeros((H, W, 3)); img[:] = bg; zb = np.full((H, W), -1e9)
    L = np.array([0.35, 0.75, 0.55]); L /= np.linalg.norm(L)
    L2 = np.array([-0.6, 0.2, 0.3]); L2 /= np.linalg.norm(L2)
    for T, NN, dif, emi in tri_sets:
        for ti, tri in enumerate(T):
            n = np.cross(tri[1] - tri[0], tri[2] - tri[0]); ln = np.linalg.norm(n)
            if ln < 1e-12: continue
            n /= ln
            if n @ fwd <= 0: continue                   # back-face cull: CCW = front
            q = tri - np.array(center)
            x = q @ right * scale + W / 2; y = H / 2 - q @ up * scale; z = q @ fwd
            x0, x1 = int(max(math.floor(x.min()), 0)), int(min(math.ceil(x.max()), W - 1))
            y0, y1 = int(max(math.floor(y.min()), 0)), int(min(math.ceil(y.max()), H - 1))
            if x1 < x0 or y1 < y0: continue
            gx, gy = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
            d = (y[1] - y[2]) * (x[0] - x[2]) + (x[2] - x[1]) * (y[0] - y[2])
            if abs(d) < 1e-9: continue
            a = ((y[1] - y[2]) * (gx - x[2]) + (x[2] - x[1]) * (gy - y[2])) / d
            b = ((y[2] - y[0]) * (gx - x[2]) + (x[0] - x[2]) * (gy - y[2])) / d
            c = 1 - a - b
            zz = a * z[0] + b * z[1] + c * z[2]
            sub = zb[y0:y1 + 1, x0:x1 + 1]
            m = (a >= -1e-4) & (b >= -1e-4) & (c >= -1e-4) & (zz > sub)
            if not m.any(): continue
            if NN is None:
                nn = np.broadcast_to(n, (int(m.sum()), 3))
            else:
                nn = a[m][:, None] * NN[ti][0] + b[m][:, None] * NN[ti][1] + c[m][:, None] * NN[ti][2]
                nn = nn / np.maximum(np.linalg.norm(nn, axis=1, keepdims=True), 1e-9)
            lam = 0.34 + 0.72 * np.maximum(nn @ L, 0) + 0.16 * np.maximum(nn @ L2, 0)
            col = np.clip(np.array(dif)[None, :] * lam[:, None] + np.array(emi)[None, :] * 0.6, 0, 1) ** (1 / 2.2) * 255
            sub[m] = zz[m]; img[y0:y1 + 1, x0:x1 + 1][m] = col
    return Image.fromarray(img.astype(np.uint8))

def scene(soldier, rifle, clip=None, key=0, with_rifle=True):
    g = pose_globals(soldier, clip, key)
    P, N = skinned(soldier, g)
    N = N / np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9)
    sets = tris_of(soldier, P, N)
    if with_rifle:
        s = next(i for i, b in enumerate(soldier["bones"]) if b["name"] == "R_HandSocket")
        if rifle["bones"] and any(c["name"] == clip for c in rifle["clips"]):
            rv, rn = skinned(rifle, pose_globals(rifle, clip, key))
        else:
            rv = rifle["vbs"][0]["p"].astype(np.float64)
            rn = rifle["vbs"][0]["n"].astype(np.float64)
        RP = (np.c_[rv, np.ones(len(rv))] @ g[s])[:, :3]
        sets += tris_of(rifle, RP, rn @ g[s][:3, :3])
    return sets

def sheet(cells, labels, cols, path, W=420, H=560):
    rows = (len(cells) + cols - 1) // cols
    out = Image.new("RGB", (cols * W, rows * H), (38, 42, 50)); d = ImageDraw.Draw(out)
    for i, (im, lab) in enumerate(zip(cells, labels)):
        x, y = (i % cols) * W, (i // cols) * H
        out.paste(im, (x, y)); d.text((x + 10, y + 8), lab, fill=(230, 235, 240))
    out.save(path); return path

if __name__ == "__main__":
    d = sys.argv[1]; mode = sys.argv[2]
    S = read_cmo(f"{d}/soldier.cmo")[0]; R = read_cmo(f"{d}/rifle.cmo")[0]
    if mode == "Reload":
        from pathlib import Path
        animated = Path(d) / "rifle_animated.cmo"
        if animated.exists():
            R = read_cmo(animated)[0]
    D = math.radians
    if mode == "bind":
        views = [("front", 0, 8), ("3/4", 35, 12), ("side", 90, 5), ("back", 180, 8)]
        cells = [draw(scene(S, R, with_rifle=False), D(y), D(p)) for _, y, p in views]
        cells.append(draw(tris_of(R, R["vbs"][0]["p"].astype(float), R["vbs"][0]["n"].astype(float)), D(90), D(5), scale=640, center=(0, 0.06, 0.12)))
        cells.append(draw(tris_of(R, R["vbs"][0]["p"].astype(float), R["vbs"][0]["n"].astype(float)), D(40), D(20), scale=640, center=(0, 0.06, 0.12)))
        sheet(cells, [v[0] for v in views] + ["rifle side", "rifle 3/4"], 3, f"{d}/bind.png")
    else:
        clip = mode; n = len(np.unique(next(c for c in S["clips"] if c["name"] == clip)["keys"]["t"])) - 1
        yaws = [float(a) for a in sys.argv[3].split(",")] if len(sys.argv) > 3 else [35]
        frames = int(sys.argv[4]) if len(sys.argv) > 4 else 6
        cells, labels = [], []
        for yw in yaws:
            for f in range(frames):
                k = int(round(f * n / frames))
                cells.append(draw(scene(S, R, clip, k), D(yw), D(10))); labels.append(f"{clip} key {k}/{n} yaw {yw:g}")
        sheet(cells, labels, frames, f"{d}/{clip}.png")
