"""What the runner and the citizens share: the soldier's skeleton and materials, the mesh builder and a timing curve.
Conventions (authoring): right-handed, +Y up, character faces +Z, metres,
column vectors internally (M @ v). Character's left is +X.
"""
import math
import numpy as np

I3 = np.eye(3)
def Rx(a): c, s = math.cos(a), math.sin(a); return np.array([[1,0,0],[0,c,-s],[0,s,c]], float)
def Ry(a): c, s = math.cos(a), math.sin(a); return np.array([[c,0,s],[0,1,0],[-s,0,c]], float)
def Rz(a): c, s = math.cos(a), math.sin(a); return np.array([[c,-s,0],[s,c,0],[0,0,1]], float)
def TR(t, R=I3):
    M = np.eye(4); M[:3,:3] = R; M[:3,3] = t; return M
def nrm(v):
    n = np.linalg.norm(v); return v / n if n > 1e-12 else v
D = math.radians

# ---------------------------------------------------------------- skeleton
SOCK_R = Rx(D(90))   # rifle +Z (barrel) -> hand -Y (fingers), rifle +Y (up) -> hand +Z

BONES = [  # name, parent, bind position (model space), bind local rotation
    ("Root",        -1, (0, 0, 0), I3),
    ("Hips",         0, (0, 0.95, 0), I3),
    ("Spine",        1, (0, 1.08, 0), I3),
    ("Chest",        2, (0, 1.25, 0), I3),
    ("Neck",         3, (0, 1.50, 0), I3),
    ("Head",         4, (0, 1.56, 0), I3),
    ("L_UpperArm",   3, ( 0.27, 1.44, 0), I3),
    ("L_LowerArm",   6, ( 0.27, 1.14, 0), I3),
    ("L_Hand",       7, ( 0.27, 0.86, 0), I3),
    ("R_UpperArm",   3, (-0.27, 1.44, 0), I3),
    ("R_LowerArm",   9, (-0.27, 1.14, 0), I3),
    ("R_Hand",      10, (-0.27, 0.86, 0), I3),
    ("L_UpperLeg",   1, ( 0.11, 0.92, 0), I3),
    ("L_LowerLeg",  12, ( 0.11, 0.52, 0), I3),
    ("L_Foot",      13, ( 0.11, 0.10, 0), I3),
    ("R_UpperLeg",   1, (-0.11, 0.92, 0), I3),
    ("R_LowerLeg",  15, (-0.11, 0.52, 0), I3),
    ("R_Foot",      16, (-0.11, 0.10, 0), I3),
    ("R_HandSocket",11, (-0.27, 0.80, 0), SOCK_R),
    ("L_HandSocket", 8, ( 0.27, 0.80, 0), SOCK_R),
]
B = {b[0]: i for i, b in enumerate(BONES)}
PARENT = [b[1] for b in BONES]

# ---------------------------------------------------------------- geometry
def box(c, s, R=None, top=(1, 1), bot=(1, 1)):
    """24 verts / 12 tris. top/bot = (sx, sz) scale of the +Y / -Y face (taper)."""
    hx, hy, hz = s[0] / 2, s[1] / 2, s[2] / 2
    P = np.array([[x * hx * (top[0] if y > 0 else bot[0]), y * hy, z * hz * (top[1] if y > 0 else bot[1])]
                  for x in (-1, 1) for y in (-1, 1) for z in (-1, 1)])
    # corner index = (x>0)*4 + (y>0)*2 + (z>0)
    faces = [  # CCW seen from outside, right-handed
        (4, 6, 7, 5),  # +X
        (1, 3, 2, 0),  # -X
        (2, 3, 7, 6),  # +Y
        (0, 4, 5, 1),  # -Y
        (5, 7, 3, 1),  # +Z
        (0, 2, 6, 4),  # -Z
    ]
    pos, nor, tan, uv, idx = [], [], [], [], []
    for f in faces:
        q = P[list(f)]
        n = nrm(np.cross(q[1] - q[0], q[3] - q[0]))
        t = nrm(q[1] - q[0])
        base = len(pos)
        for k, (u, v) in enumerate(((0, 1), (1, 1), (1, 0), (0, 0))):
            pos.append(q[k]); nor.append(n); tan.append(t); uv.append((u, v))
        idx += [base, base + 1, base + 2, base, base + 2, base + 3]
    pos = np.array(pos); nor = np.array(nor); tan = np.array(tan)
    if R is not None:
        pos = pos @ R.T; nor = nor @ R.T; tan = tan @ R.T
    pos = pos + np.array(c, float)
    return pos, nor, tan, np.array(uv, float), np.array(idx, int)

def ring_points(r):
    """Chamfered rectangle in the XZ plane, counter-clockwise order p0..p7 starting on the +X side.
    Faces between consecutive points: 0:+X 1:+X+Z 2:+Z 3:-X+Z 4:-X 5:-X-Z 6:-Z 7:+X-Z."""
    hx, hz, c = r["hx"], r["hz"], r["c"]; cx, cz, y = r.get("cx", 0.0), r.get("cz", 0.0), r["y"]
    p = [(hx, -hz + c), (hx, hz - c), (hx - c, hz), (-hx + c, hz), (-hx, hz - c), (-hx, -hz + c), (-hx + c, -hz), (hx - c, -hz)]
    return np.array([[cx + x, y, cz + z] for x, z in p])

def Rg(y, hx, hz, c, w, cx=0.0, cz=0.0):
    return dict(y=y, hx=hx, hz=hz, c=c, w=w if isinstance(w, dict) else {w: 1.0}, cx=cx, cz=cz)

class Mesh:
    def __init__(self, name, materials):
        self.name = name; self.materials = materials
        self.parts = []   # (pos, nor, tan, uv, idx, bones4, weights4, mat)
    def _mat(self, name): return [x[0] for x in self.materials].index(name)
    def add(self, mat, bone, c, s, **kw):
        pos, nor, tan, uv, idx = box(c, s, **kw)
        b4 = np.zeros((len(pos), 4), int); b4[:, 0] = B[bone] if bone else 0
        w4 = np.zeros((len(pos), 4)); w4[:, 0] = 1.0
        self.parts.append((pos, nor, tan, uv, idx, b4, w4, self._mat(mat)))
    def loft(self, rings, mats, caps=(True, True), crease=32.0):
        """Skin a stack of chamfered rings. mats[s] is the material of segment s (rings s..s+1),
        either a name or {'*': default, faceIndex: name}. Normals are area-weighted and smoothed
        across edges shallower than 'crease' degrees; each ring carries its own bone weights."""
        if rings[0]["y"] > rings[-1]["y"]:          # always build bottom-up so faces wind outwards
            rings = rings[::-1]; mats = mats[::-1]
        pts = [ring_points(r) for r in rings]
        faces = []   # (verts[k,3], ring index per vert, material, tangent)
        for s in range(len(rings) - 1):
            for i in range(8):
                j = (i + 1) % 8
                m = mats[s] if isinstance(mats[s], str) else mats[s].get(i, mats[s]["*"])
                faces.append((np.array([pts[s][i], pts[s + 1][i], pts[s + 1][j], pts[s][j]]), [s, s + 1, s + 1, s], m,
                              nrm(pts[s][j] - pts[s][i])))
        def cap(s, top):
            m = mats[min(s, len(mats) - 1)]; m = m if isinstance(m, str) else m["*"]
            order = list(range(8))[::-1] if top else list(range(8))
            faces.append((pts[s][order], [s] * 8, m, np.array([1.0, 0, 0])))
        if caps[0]: cap(0, False)
        if caps[1]: cap(len(rings) - 1, True)
        # face normals (Newell) and areas
        fn, fa = [], []
        for V, _, _, _ in faces:
            n = np.zeros(3)
            for k in range(len(V)): n += np.cross(V[k], V[(k + 1) % len(V)])
            a = np.linalg.norm(n) / 2; fn.append(n / (2 * a) if a > 1e-12 else np.array([0, 1.0, 0])); fa.append(a)
        key = lambda p: tuple(np.round(p / 1e-5).astype(int))
        at = {}
        for f, (V, _, _, _) in enumerate(faces):
            for p in V: at.setdefault(key(p), set()).add(f)
        cosc = math.cos(math.radians(crease))
        chunks = {}
        for f, (V, ridx, m, tan) in enumerate(faces):
            if fa[f] < 1e-10: continue
            ch = chunks.setdefault(m, dict(pos=[], nor=[], tan=[], uv=[], idx=[], b4=[], w4=[]))
            base = len(ch["pos"]); n = len(V)
            for k, p in enumerate(V):
                acc = np.zeros(3)
                for g in at[key(p)]:
                    if fn[g] @ fn[f] > cosc: acc += fa[g] * fn[g]
                ch["pos"].append(p); ch["nor"].append(nrm(acc)); ch["tan"].append(tan)
                ch["uv"].append(((0, 1), (0, 0), (1, 0), (1, 1))[k] if n == 4 else (0.5 + 0.5 * math.cos(k * math.pi / 4), 0.5 + 0.5 * math.sin(k * math.pi / 4)))
                w = sorted(rings[ridx[k]]["w"].items(), key=lambda kv: -kv[1])[:4]; tot = sum(x[1] for x in w)
                b4 = [0] * 4; w4 = [0.0] * 4
                for q, (bn, wt) in enumerate(w): b4[q] = B[bn]; w4[q] = wt / tot
                ch["b4"].append(b4); ch["w4"].append(w4)
            for k in range(1, n - 1): ch["idx"] += [base, base + k, base + k + 1]
        if all(caps):                               # closed shape: signed volume must be positive (outward winding)
            vol = 0.0
            for ch in chunks.values():
                P = np.array(ch["pos"]); T = np.array(ch["idx"]).reshape(-1, 3)
                vol += np.einsum("ij,ij->i", P[T[:, 0]], np.cross(P[T[:, 1]], P[T[:, 2]])).sum() / 6
                N = np.array(ch["nor"]); fnn = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]])
                assert (np.einsum("ij,ij->i", fnn, N[T[:, 0]]) > 0).all(), "vertex normal opposes face"
            assert vol > 0, "loft is inside out"
        for m, ch in chunks.items():
            self.parts.append((np.array(ch["pos"]), np.array(ch["nor"]), np.array(ch["tan"]), np.array(ch["uv"], float),
                               np.array(ch["idx"], int), np.array(ch["b4"], int), np.array(ch["w4"]), self._mat(m)))
    def cbox(self, mat, bone, c, s, b):
        """Box with every edge bevelled by b."""
        hx, hy, hz = s[0] / 2, s[1] / 2, s[2] / 2
        b = min(b, 0.35 * min(hx, hy, hz))          # keep thin plates from folding over
        r = lambda y, d: Rg(c[1] + y, hx - d, hz - d, min(1.55 * b, 0.8 * (min(hx, hz) - d)), bone, cx=c[0], cz=c[2])
        self.loft([r(-hy, b), r(-hy + b, 0), r(hy - b, 0), r(hy, b)], [mat] * 3)
    def bake(self):
        """Sort by material -> one VB, one IB, one submesh per material."""
        pos, nor, tan, uv, b4, w4, idx, subs = [], [], [], [], [], [], [], []
        nv = 0
        for m in range(len(self.materials)):
            start = len(idx)
            for p in self.parts:
                if p[7] != m: continue
                pos.append(p[0]); nor.append(p[1]); tan.append(p[2]); uv.append(p[3]); b4.append(p[5]); w4.append(p[6])
                idx += list(p[4] + nv); nv += len(p[0])
            if len(idx) > start:
                subs.append((m, start, (len(idx) - start) // 3))
        self.pos = np.vstack(pos); self.nor = np.vstack(nor); self.tan = np.vstack(tan)
        self.uv = np.vstack(uv); self.bones4 = np.vstack(b4); self.weights4 = np.vstack(w4); self.idx = np.array(idx, int)
        # tangents: orthogonal to the (smoothed) normal
        t = self.tan - self.nor * np.sum(self.tan * self.nor, axis=1, keepdims=True)
        ln = np.linalg.norm(t, axis=1, keepdims=True); self.tan = np.where(ln > 1e-6, t / np.maximum(ln, 1e-12), self.tan)
        self.subs = subs
        assert len(self.pos) < 65536 and abs(self.weights4.sum(1) - 1).max() < 1e-6
        return self

# name, diffuse rgb, emissive rgb, specular rgb, specular power
GLOW = ("Glow", (0.43, 0.85, 0.08), (0.55, 1.0, 0.12), (0, 0, 0), 1.0)
GLASS = ((0.68, 0.28, 0.024), (0.17, 0.052, 0.002), (1.0, 0.92, 0.65), 96.0)
SOLDIER_MATS = [
    ("ArmorGreen", (0.27, 0.50, 0.087), (0, 0, 0), (0.27, 0.30, 0.20), 42.0),
    ("ArmorDark", (0.065, 0.137, 0.047), (0, 0, 0), (0.17, 0.20, 0.16), 34.0),
    ("Undersuit", (0.023, 0.034, 0.049), (0, 0, 0), (0.038, 0.045, 0.054), 10.0),
    ("Black", (0.012, 0.018, 0.024), (0, 0, 0), (0.095, 0.103, 0.12), 26.0),
    ("Visor", *GLASS), GLOW,
]

# ---------------------------------------------------------------- posing
def curve(t, points):
    """Shape-preserving cubic timing for nonuniformly spaced pose beats."""
    times = np.array([row[0] for row in points])
    values = np.array([row[1:] for row in points], float)
    slopes = np.diff(values, axis=0) / np.diff(times)[:, None]
    tangents = np.zeros_like(values)
    a, b = slopes[:-1], slopes[1:]
    np.divide(2*a*b, a+b, out=tangents[1:-1], where=a*b > 0)
    i = max(0, min(len(times)-2, np.searchsorted(times, t)-1))
    dt = times[i+1] - times[i]
    u = np.clip((t-times[i])/dt, 0, 1)
    s = u*u*(3-2*u)
    return ((1-s)*values[i] + s*values[i+1]
            + dt*u*(1-u)*((1-u)*tangents[i] - u*tangents[i+1]))
