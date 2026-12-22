"""Soldier + rifle: geometry, skeleton, procedural clips.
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
SOCK_T = np.array([0.0, -0.06, 0.0])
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
NB = len(BONES)
B = {b[0]: i for i, b in enumerate(BONES)}
PARENT = [b[1] for b in BONES]
BIND_POS = np.array([b[2] for b in BONES], float)
BIND_G = [TR(BIND_POS[i], BONES[i][3]) for i in range(NB)]
INV_BIND = [np.linalg.inv(m) for m in BIND_G]
BIND_L = [BIND_G[i] if PARENT[i] < 0 else np.linalg.inv(BIND_G[PARENT[i]]) @ BIND_G[i] for i in range(NB)]
L1 = 0.30   # shoulder -> elbow
L2 = 0.28   # elbow -> wrist

def fk(local):
    g = [None] * NB
    for i in range(NB):
        g[i] = local[i] if PARENT[i] < 0 else g[PARENT[i]] @ local[i]
    return g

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
RIFLE_MATS = [
    ("Gunmetal", (0.085, 0.11, 0.153), (0, 0, 0), (0.44, 0.50, 0.59), 56.0),
    ("Polymer", (0.019, 0.027, 0.039), (0, 0, 0), (0.09, 0.10, 0.12), 20.0),
    GLOW, ("Lens", *GLASS),
]

# boot rings (bind space, per side) - also the ground-contact points
def boot_rings(S, sx):
    ft = S + "_Foot"; x = sx * 0.11
    return [Rg(0.000, 0.074, 0.155, 0.030, ft, cx=x, cz=0.0425),
            Rg(0.012, 0.080, 0.160, 0.030, ft, cx=x, cz=0.0425),
            Rg(0.035, 0.080, 0.160, 0.030, ft, cx=x, cz=0.0425),
            Rg(0.080, 0.080, 0.150, 0.040, ft, cx=x, cz=0.035),
            Rg(0.115, 0.076, 0.100, 0.030, ft, cx=x, cz=0.0),
            Rg(0.150, 0.074, 0.086, 0.028, ft, cx=x, cz=-0.002),
            Rg(0.160, 0.066, 0.076, 0.025, ft, cx=x, cz=-0.002)]
SOLE = {S: np.vstack([ring_points(r) for r in boot_rings(S, sx)[:2]]) for S, sx in (("L", 1), ("R", -1))}

def build_soldier():
    m = Mesh("Soldier", SOLDIER_MATS)
    G, K, U, BK = "ArmorGreen", "ArmorDark", "Undersuit", "Black"
    # torso: one continuous skin from crotch to collar, weights blending Hips -> Spine -> Chest
    H, SP, C = "Hips", "Spine", "Chest"
    m.loft([
        Rg(0.860, 0.090, 0.075, 0.030, H),
        Rg(0.900, 0.150, 0.100, 0.040, H),
        Rg(0.975, 0.165, 0.108, 0.042, H),
        Rg(0.995, 0.180, 0.122, 0.045, H),
        Rg(1.055, 0.180, 0.122, 0.045, {H: 0.7, SP: 0.3}),
        Rg(1.070, 0.155, 0.100, 0.040, {H: 0.5, SP: 0.5}),
        Rg(1.110, 0.148, 0.096, 0.040, SP),
        Rg(1.170, 0.158, 0.100, 0.040, {SP: 0.6, C: 0.4}),
        Rg(1.200, 0.168, 0.105, 0.042, {C: 0.7, SP: 0.3}),
        Rg(1.215, 0.198, 0.126, 0.048, C),
        Rg(1.270, 0.215, 0.138, 0.050, C, cz=0.004),
        Rg(1.400, 0.225, 0.142, 0.052, C, cz=0.004),
        Rg(1.455, 0.210, 0.130, 0.050, C),
        Rg(1.495, 0.140, 0.110, 0.040, C),
        Rg(1.515, 0.100, 0.090, 0.030, C)],
        [U, {"*": U, 2: G, 0: G, 4: G}, K, K, K, U, {"*": U, 2: K}, U, K, G, {"*": G, 2: K}, G, K, K])
    # Breastplate with a recessed dark surround and a stepped faction mark.
    m.loft([Rg(1.255, .088, .025, .014, C, cz=.124),
            Rg(1.300, .165, .030, .018, C, cz=.133),
            Rg(1.412, .181, .034, .023, C, cz=.137),
            Rg(1.457, .141, .025, .014, C, cz=.123)], [K, G, G])
    m.cbox(K, C, (.092, 1.368, .169), (.086, .085, .014), .004)
    # The stepped emblem (Design/Art/Style/Emblem.svg): bars of (squares wide, squares high) from the top, 8 by 11 in
    # all. Never a plain cross: Glow is red on a red soldier, and a red cross is a protected emblem.
    square, top = .0056, 1.368 + 5.5 * .0056
    for wide, high in ((2, 2), (4, 2), (8, 2), (6, 2), (4, 1), (2, 2)):
        m.add("Glow", C, (.092, top - high * square / 2, .177), (wide * square, high * square, .004))
        top -= high * square
    m.cbox(BK, H, (0, 1.025, .125), (.106, .064, .025), .008)
    m.cbox(K, H, (0, 1.025, .139), (.076, .042, .012), .004)
    # Power pack. Keep the upper corners clear of the head as it turns.
    m.loft([Rg(1.184, .097, .045, .020, C, cz=-.184),
            Rg(1.234, .155, .074, .030, C, cz=-.184),
            Rg(1.465, .155, .074, .030, C, cz=-.184),
            Rg(1.524, .121, .054, .022, C, cz=-.184),
            Rg(1.538, .084, .045, .020, C, cz=-.184)], [BK, U, K, G])
    m.loft([Rg(1.204, .038, .023, .012, C, cz=-.25),
            Rg(1.256, .064, .035, .018, C, cz=-.25),
            Rg(1.460, .064, .035, .018, C, cz=-.25),
            Rg(1.514, .047, .025, .012, C, cz=-.227)], [K, K, G])
    for y in (1.30, 1.33, 1.36):
        m.cbox(BK, C, (0, y, -.285), (.071, .015, .010), .003)
    for sx in (1, -1):
        m.cbox(G, C, (sx * .119, 1.359, -.219), (.087, .280, .110), .015)
        m.cbox(BK, C, (sx * .115, 1.351, -.274), (.047, .197, .014), .004)
        m.cbox("Glow", C, (sx * .115, 1.367, -.282), (.019, .131, .006), .002)
        m.cbox(U, H, (sx * .184, .981, .001), (.068, .151, .143), .011)
        m.cbox(K, H, (sx * .205, 1.020, .004), (.042, .061, .152), .007)
    m.cbox(BK, C, (.107, 1.604, -.203), (.012, .237, .012), .002)
    m.cbox(K, C, (.107, 1.514, -.203), (.035, .088, .035), .006)
    # Neck and instrument housing
    N, HD = "Neck", "Head"
    m.loft([Rg(1.490, 0.055, 0.060, 0.020, {C: 0.5, N: 0.5}), Rg(1.530, 0.055, 0.060, 0.020, N),
            Rg(1.570, 0.055, 0.060, 0.020, {N: 0.5, HD: 0.5}), Rg(1.610, 0.055, 0.060, 0.020, HD)], [U, U, U])
    # Raised collar and helmet with a dark seal under the brim.
    m.loft([Rg(1.474, .134, .102, .045, C),
            Rg(1.515, .145, .109, .045, C),
            Rg(1.547, .115, .092, .037, C)], [BK, K])
    # Wrap the gold glass around the front facets below the stepped crown.
    mask = {"*": K, 1: BK, 2: BK, 3: BK}
    glass = {"*": K, 1: "Visor", 2: "Visor", 3: "Visor"}
    m.loft([
        Rg(1.565, .078, .094, .029, HD, cz=.008),
        Rg(1.616, .112, .124, .038, HD, cz=.012),
        Rg(1.645, .124, .139, .043, HD, cz=.012),
        Rg(1.659, .128, .145, .045, HD, cz=.012),
        Rg(1.690, .135, .149, .050, HD, cz=.012),
        Rg(1.721, .137, .145, .050, HD, cz=.009),
        Rg(1.741, .139, .147, .048, HD, cz=.009),
        Rg(1.757, .148, .161, .044, HD, cz=.009),
        Rg(1.797, .138, .142, .045, HD, cz=.005),
        Rg(1.823, .112, .100, .036, HD, cz=-.012)],
        [BK, K, mask, glass, glass, mask, BK, G, G])
    for pos, normal, *_, mat in m.parts:
        if mat == m._mat("Visor"):
            for i, (x, y, z) in enumerate(pos):
                normal[i] = nrm(np.array([x, 1.5 * (y - 1.689), z - .023]))
    m.cbox(K, HD, (0, 1.820, -.021), (.088, .036, .185), .006)
    m.cbox(K, HD, (0, 1.618, .138), (.095, .035, .025), .004)
    # Rear plate: armor with a low vent and no lights, so the back cannot be read as a face.
    m.cbox(G, HD, (0, 1.700, -.138), (.150, .086, .022), .006)
    for y in (1.668, 1.682, 1.696):
        m.cbox(BK, HD, (0, y, -.150), (.060, .007, .006), .001)
    for sx in (1, -1):
        m.cbox(K, HD, (sx*.134, 1.705, -.008), (.044, .165, .128), .007)
        m.cbox(G, HD, (sx*.151, 1.718, -.011), (.036, .126, .102), .006)
        m.cbox("Glow", HD, (sx*.170, 1.724, -.005), (.005, .072, .014), .0008)

    for S, sx in (("L", 1), ("R", -1)):
        ua, la, hd = S + "_UpperArm", S + "_LowerArm", S + "_Hand"; x = sx * 0.27
        # arm: shoulder to wrist in one skin; the undersuit at the elbow carries the blend
        m.loft([
            Rg(1.475, 0.045, 0.050, 0.018, ua, cx=x),
            Rg(1.400, 0.054, 0.060, 0.020, ua, cx=x),
            Rg(1.385, 0.064, 0.070, 0.024, ua, cx=x),
            Rg(1.260, 0.062, 0.068, 0.024, ua, cx=x),
            Rg(1.245, 0.052, 0.058, 0.020, ua, cx=x),
            Rg(1.210, 0.052, 0.058, 0.020, ua, cx=x),
            Rg(1.170, 0.052, 0.058, 0.020, {ua: 0.8, la: 0.2}, cx=x),
            Rg(1.140, 0.054, 0.060, 0.020, {ua: 0.5, la: 0.5}, cx=x),
            Rg(1.110, 0.052, 0.058, 0.020, {la: 0.8, ua: 0.2}, cx=x),
            Rg(1.090, 0.052, 0.058, 0.020, la, cx=x),
            Rg(1.075, 0.068, 0.074, 0.026, la, cx=x),
            Rg(0.990, 0.070, 0.076, 0.026, la, cx=x),
            Rg(0.905, 0.060, 0.066, 0.022, la, cx=x),
            Rg(0.893, 0.048, 0.052, 0.018, la, cx=x),
            Rg(0.860, 0.046, 0.050, 0.018, {la: 0.5, hd: 0.5}, cx=x),
            Rg(0.840, 0.044, 0.048, 0.018, hd, cx=x)],
            [U, K, G, K, U, U, U, U, U, K, G, G, K, U, U])
        m.cbox(K, la, (x + sx * .066, .989, 0), (.020, .128, .082), .005)
        m.cbox("Glow", la, (x + sx * .077, 1.005, 0), (.006, .068, .014), .001)
        m.cbox(K, la, (x, 1.118, -0.056), (0.075, 0.07, 0.03), 0.010)                  # elbow cap
        m.loft([Rg(0.862, 0.036, 0.044, 0.014, hd, cx=x), Rg(0.835, 0.048, 0.056, 0.018, hd, cx=x),
                Rg(0.775, 0.048, 0.056, 0.018, hd, cx=x), Rg(0.752, 0.036, 0.044, 0.014, hd, cx=x)], [BK, BK, BK])
        m.cbox(U, hd, (x + sx * .044, .805, .004), (.023, .060, .087), .004)
        m.cbox(BK, hd, (x - sx * .044, .816, .032), (.040, .048, .061), .007)
        px = sx * 0.295                                                                # shoulder pad
        m.loft([Rg(1.365, 0.078, 0.095, 0.030, ua, cx=px), Rg(1.380, 0.090, 0.108, 0.034, ua, cx=px),
                Rg(1.400, 0.092, 0.110, 0.034, ua, cx=px), Rg(1.470, 0.090, 0.108, 0.036, ua, cx=px),
                Rg(1.515, 0.082, 0.095, 0.034, ua, cx=px), Rg(1.535, 0.055, 0.066, 0.020, ua, cx=px)], [BK, K, G, G, G])
        m.cbox(K, ua, (px + sx * .087, 1.443, 0), (.021, .084, .129), .005)
        m.add("Glow", ua, (px + sx * .098, 1.445, 0), (.005, .021, .094))
        # leg: hip to ankle in one skin, undersuit at the knee carries the blend
        ul, ll, ft = S + "_UpperLeg", S + "_LowerLeg", S + "_Foot"; x = sx * 0.11
        m.loft([
            Rg(0.965, 0.060, 0.065, 0.022, ul, cx=x),
            Rg(0.900, 0.074, 0.084, 0.026, ul, cx=x),
            Rg(0.855, 0.076, 0.086, 0.026, ul, cx=x),
            Rg(0.840, 0.090, 0.100, 0.032, ul, cx=x, cz=0.004),
            Rg(0.720, 0.090, 0.100, 0.032, ul, cx=x, cz=0.004),
            Rg(0.615, 0.082, 0.092, 0.030, ul, cx=x, cz=0.004),
            Rg(0.600, 0.070, 0.078, 0.025, ul, cx=x),
            Rg(0.555, 0.068, 0.076, 0.025, {ul: 0.8, ll: 0.2}, cx=x),
            Rg(0.520, 0.070, 0.078, 0.025, {ul: 0.5, ll: 0.5}, cx=x),
            Rg(0.485, 0.068, 0.076, 0.025, {ll: 0.8, ul: 0.2}, cx=x),
            Rg(0.455, 0.070, 0.078, 0.025, ll, cx=x),
            Rg(0.440, 0.086, 0.096, 0.030, ll, cx=x),
            Rg(0.310, 0.090, 0.100, 0.032, ll, cx=x, cz=-0.004),
            Rg(0.170, 0.076, 0.086, 0.028, ll, cx=x),
            Rg(0.155, 0.064, 0.070, 0.022, ll, cx=x),
            Rg(0.110, 0.062, 0.068, 0.022, {ll: 0.5, ft: 0.5}, cx=x),
            Rg(0.070, 0.060, 0.066, 0.022, ft, cx=x)],
            [U, U, BK, K, K, BK, U, U, U, U, K, G, G, K, U, U])
        m.cbox(G, ul, (x + sx * .022, .729, .099), (.103, .176, .032), .006)
        m.cbox(BK, ll, (x, .512, .080), (.140, .132, .056), .009)
        m.loft([Rg(.452, .039, .019, .012, ll, cx=x, cz=.101),
                Rg(.487, .065, .028, .017, ll, cx=x, cz=.106),
                Rg(.552, .067, .025, .017, ll, cx=x, cz=.102),
                Rg(.574, .047, .016, .010, ll, cx=x, cz=.094)], [K, G, G])
        m.loft([Rg(.192, .042, .013, .008, ll, cx=x, cz=.084),
                Rg(.375, .063, .018, .011, ll, cx=x, cz=.093),
                Rg(.413, .048, .015, .010, ll, cx=x, cz=.092)], [G, K])
        m.cbox(K, ll, (x, .315, -.095), (.096, .195, .026), .004)
        m.loft(boot_rings(S, sx), [BK, BK, U, BK, K, K])
    return m.bake()

# Rifle space: origin = centre of pistol grip, +Z muzzle, +Y up.
RIFLE_FOREGRIP = np.array([0.0, 0.0, 0.27])     # support-hand palm centre
RIFLE_MUZZLE = np.array([0.0, 0.10, 0.56])
def weapon_tools(m):
    # Author transverse sections along the barrel. A temporary Root weight
    # lets static parts use the same loft builder as the armor.
    def rail(mat, y, sections):
        start = len(m.parts)
        rings = [Rg(z, w/2, h/2, bevel, "Root", cz=-y) for z, w, h, bevel in sections]
        m.loft(rings, [mat] * (len(rings) - 1))
        for pos, normal, tangent, *_ in m.parts[start:]:
            for v in (pos, normal, tangent):
                v[:] = v @ Rx(D(90)).T

    def plate(mat, center, size, bevel=.004, pitch=0):
        start = len(m.parts)
        m.cbox(mat, "Root", (0, 0, 0), size, bevel)
        for pos, normal, tangent, *_ in m.parts[start:]:
            for v in (pos, normal, tangent):
                v[:] = v @ Rx(D(pitch)).T
            pos += center
    return rail, plate

def build_rifle():
    m = Mesh("Rifle", RIFLE_MATS)
    metal, grip = "Gunmetal", "Polymer"

    rail, plate = weapon_tools(m)

    # Stock with an open web, cheek pad and angled lower brace.
    plate(grip, (0, .085, -.302), (.054, .130, .016), .003)
    rail(metal, .108, [(-.299, .047, .060, .010), (-.212, .047, .060, .010),
                       (-.167, .036, .042, .008), (-.084, .036, .042, .008)])
    plate(grip, (0, .137, -.237), (.052, .027, .113))
    plate(grip, (0, .059, -.196), (.032, .023, .219), pitch=-16)
    plate(grip, (0, .073, -.273), (.041, .072, .046), pitch=-14)
    # Receiver, side inlays and short optic.
    rail(metal, .099, [(-.119, .043, .069, .010), (-.094, .062, .094, .013),
                       (.164, .062, .094, .013), (.202, .051, .076, .009)])
    plate(grip, (0, .151, .046), (.038, .017, .260), .002)
    plate(metal, (0, .165, .015), (.047, .018, .083), .003)
    rail(grip, .191, [(-.045, .045, .045, .010), (-.032, .053, .053, .014),
                      (.059, .053, .053, .014), (.077, .043, .045, .010)])
    rail("Lens", .191, [(.076, .031, .032, .008), (.079, .031, .032, .008)])
    rail("Lens", .191, [(-.047, .031, .032, .008), (-.044, .031, .032, .008)])
    for sx in (1, -1):
        plate(grip, (sx * .031, .102, .041), (.009, .045, .190), .0015)
        plate("Glow", (sx * .036, .105, .014), (.003, .009, .086), .0005)
        for z in (.087, .109):
            plate(metal, (sx * .036, .101, z), (.004, .026, .010), .0006, -18)
    # Keep both palm centers inside the grips and leave the guard open.
    plate(grip, (0, .002, -.001), (.039, .129, .051), .006, 14)
    plate(metal, (0, .016, .049), (.014, .010, .068), .0015)
    plate(metal, (0, .033, .080), (.014, .046, .010), .0015, 12)
    plate(grip, (0, .039, .043), (.009, .028, .011), .0015, -14)
    plate(metal, (0, .051, .133), (.054, .036, .091), .005, -8)
    mag_start = len(m.parts)
    plate(grip, (0, -.011, .143), (.043, .126, .067), .006, -10)
    plate(metal, (0, -.070, .153), (.047, .018, .074), .003, -10)
    # Bone 1 belongs to the optional skinned rifle. Static CMO export
    # omits skinning data and retains the original geometry byte for byte.
    for part in m.parts[mag_start:]:
        part[5][:, 0] = 1
    plate(grip, (0, .017, .270), (.036, .103, .044), .006)
    rail(grip, .097, [(.185, .051, .068, .011), (.207, .068, .088, .015),
                      (.348, .068, .088, .015), (.380, .049, .057, .011)])
    for sx in (1, -1):
        for z in (.235, .266, .297, .328):
            plate(metal, (sx * .034, .101, z), (.006, .036, .012), .001, -20)
    plate(metal, (0, .151, .340), (.022, .041, .022), .003)
    # Octagonal barrel, collar and muzzle with a dark end face.
    rail(metal, .10, [(.369, .026, .026, .0076), (.523, .026, .026, .0076)])
    rail(grip, .10, [(.378, .041, .041, .012), (.409, .041, .041, .012)])
    rail(grip, .10, [(.495, .032, .032, .009), (.506, .047, .047, .014),
                     (.547, .047, .047, .014), (.559, .039, .039, .011)])
    rail(metal, .10, [(.515, .049, .049, .014), (.526, .049, .049, .014)])
    rail(metal, .10, [(.558, .033, .033, .009), (.5595, .033, .033, .009)])
    rail(grip, .10, [(.5591, .020, .020, .006), (.56, .020, .020, .006)])

    return m.bake()

AUTORIFLE_MATS = RIFLE_MATS[:3]     # no optic, so no Lens
def build_autorifle():
    """Kinetic: a box magazine and no vents. The grips, the muzzle, the butt and the magazine's hold are those of the
    pulse rifle, so the soldier's clips fit both. Read from the side it is a thin barrel, a slab and a box below."""
    m = Mesh("Autorifle", AUTORIFLE_MATS)
    metal, grip = "Gunmetal", "Polymer"
    rail, plate = weapon_tools(m)

    # Straight stock: a tube, a thin plate below it and a deep butt.
    plate(grip, (0, .078, -.301), (.046, .142, .018), .003)
    rail(metal, .108, [(-.296, .034, .038, .008), (-.112, .034, .038, .008)])
    plate(grip, (0, .066, -.215), (.020, .052, .170), .003, pitch=-9)
    plate(grip, (0, .132, -.226), (.036, .016, .100), .003)
    # Receiver: a lower slab with the magazine well, and a narrower cover with a ribbed top and a charging handle.
    rail(metal, .082, [(-.124, .044, .052, .009), (-.108, .058, .068, .011), (.196, .058, .068, .011), (.212, .046, .052, .009)])
    rail(metal, .128, [(-.112, .036, .032, .008), (-.092, .046, .044, .010), (.170, .046, .044, .010), (.196, .034, .030, .008)])
    plate(metal, (0, .034, .143), (.078, .060, .118), .006, -10)
    for z in (-.06, -.02, .02, .06, .10, .14):
        plate(grip, (0, .1515, z), (.026, .009, .022), .002)
    plate(grip, (-.032, .128, .020), (.024, .012, .020), .003)
    plate(grip, (-.0235, .128, .085), (.004, .022, .076), .001)
    for sx in (1, -1):
        plate(grip, (sx * .0285, .084, -.040), (.006, .034, .100), .0015)
        plate("Glow", (sx * .0318, .084, -.075), (.002, .010, .018), .0005)
    # Pistol grip, trigger and guard where the pulse rifle has them.
    plate(grip, (0, .002, -.001), (.039, .129, .051), .006, 14)
    plate(metal, (0, .016, .049), (.014, .010, .068), .0015)
    plate(metal, (0, .031, .080), (.014, .040, .010), .0015, 12)
    plate(grip, (0, .039, .043), (.009, .028, .011), .0015, -14)
    # The box: as wide as the hand that changes it allows, and twice as deep as the pulse rifle's magazine.
    start = len(m.parts)
    axis = Rx(D(-10))
    def box_at(mat, down, size, bevel, x=0, z=0):
        plate(mat, tuple(np.array([0, .040, .134]) + axis @ np.array([x, -down, z])), size, bevel, -10)
    box_at(metal, .118, (.066, .236, .098), .007)
    box_at(grip, .243, (.074, .022, .108), .005)
    for x in (.034, -.034):
        for down in (.130, .165, .200):
            box_at(grip, down, (.005, .014, .084), .0015, x)
    for part in m.parts[start:]:
        part[5][:, 0] = 1
    # A short fore end with the support hand's grip below it, and nothing around the barrel past it.
    rail(grip, .097, [(.205, .038, .044, .009), (.218, .048, .058, .012), (.306, .048, .058, .012), (.322, .034, .040, .009)])
    plate(grip, (0, .015, .270), (.034, .108, .042), .006)
    rail(metal, .10, [(.312, .022, .022, .0064), (.520, .022, .022, .0064)])
    rail(metal, .130, [(.312, .013, .013, .0038), (.402, .013, .013, .0038)])
    plate(metal, (0, .116, .398), (.020, .048, .020), .003)
    # Iron sights in place of an optic.
    plate(metal, (0, .150, .452), (.007, .062, .012), .0015)
    plate(metal, (0, .112, .452), (.028, .036, .018), .003)
    for x in (.013, -.013):
        plate(metal, (x, .164, -.085), (.006, .026, .016), .0015)
    # Muzzle brake: two plates across the barrel, with a dark end face.
    rail(metal, .10, [(.500, .030, .030, .009), (.559, .030, .030, .009)])
    for z in (.512, .536):
        plate(metal, (0, .10, z), (.052, .030, .010), .002)
    rail(grip, .10, [(.5585, .018, .018, .005), (.56, .018, .018, .005)])
    return m.bake()

# ---------------------------------------------------------------- posing
def arm_ik(S, W, pole):
    """Two-bone IK. Returns (R_upper_global, R_lower_global, wrist_reached)."""
    d = W - S; dist = np.linalg.norm(d)
    dist_c = min(max(dist, abs(L1 - L2) + 1e-3), L1 + L2 - 1e-3)
    dirn = d / dist
    a = (L1 * L1 - L2 * L2 + dist_c * dist_c) / (2 * dist_c)
    h = math.sqrt(max(L1 * L1 - a * a, 0.0))
    pp = nrm(pole - np.dot(pole, dirn) * dirn)
    E = S + a * dirn + h * pp
    Wr = S + dist_c * dirn
    u = nrm(E - S); f = nrm(Wr - E)
    n = nrm(np.cross(f, u))             # elbow hinge axis == bone local +X
    def frame(axis):
        y = -axis; x = n; z = np.cross(x, y)
        return np.column_stack([x, y, z])
    return frame(u), frame(f), Wr

def make_pose(p, report=None):
    """p: dict of pose parameters -> list of NB local 4x4 matrices."""
    rot = [BONES[i][3] for i in range(NB)]
    rot[B["Hips"]] = p.get("hips", I3)
    rot[B["Spine"]] = p.get("spine", I3)
    rot[B["Chest"]] = p.get("chest", I3)
    rot[B["Neck"]] = p.get("neck", I3)
    rot[B["Head"]] = p.get("head", I3)
    for S in "LR":
        if "leg_frames" in p:
            for part, frame in zip(("UpperLeg", "LowerLeg", "Foot"), p["leg_frames"][S]):
                rot[B[S + "_" + part]] = frame
            continue
        th, kn, an = p["leg" + S][:3]
        yaw, splay = (p["leg" + S] + (0, 0))[3:5] if len(p["leg" + S]) > 3 else (0, 0)
        rot[B[S + "_UpperLeg"]] = Ry(yaw) @ Rz(splay) @ Rx(th)
        rot[B[S + "_LowerLeg"]] = Rx(kn)
        rot[B[S + "_Foot"]] = Rx(an) @ Rz(-splay)
    def locals_(hips_off):
        loc = [TR(BIND_L[i][:3, 3], rot[i]) for i in range(NB)]
        loc[B["Hips"]] = TR(BIND_L[B["Hips"]][:3, 3] + hips_off, rot[B["Hips"]])
        return loc
    off = np.array(p.get("hips_off", (0, 0, 0)), float)
    # Solved strides include flight clearance. Other poses start on the soles.
    if "leg_frames" not in p:
        g = fk(locals_(off))
        lo = min((g[B[S + "_Foot"]] @ INV_BIND[B[S + "_Foot"]] @ np.append(c, 1))[1] for S in "LR" for c in SOLE[S])
        off = off + np.array([0, -lo, 0])
    loc = locals_(off); g = fk(loc)
    Gc = g[B["Chest"]]; Rc = Gc[:3, :3]
    # rifle target
    if p.get("rifle_frame", "chest") == "chest":
        Rr = Rc @ p["rifle_rot"]
        pr = (Gc @ np.append(np.array(p["rifle_pos"]) - BIND_POS[B["Chest"]], 1))[:3]
    else:   # world rotation, position as offset from the posed right shoulder
        Rr = p["rifle_rot"]
        pr = (g[B["R_UpperArm"]][:3, 3]) + np.array(p["rifle_pos"])
    def solve(S, Rh, sock_target, pole):
        ua, la, hd = B[S + "_UpperArm"], B[S + "_LowerArm"], B[S + "_Hand"]
        Sh = g[ua][:3, 3]
        W = sock_target - Rh @ SOCK_T
        Ru, Rl, Wr = arm_ik(Sh, W, Rc @ np.array(pole, float))
        rot[ua] = Rc.T @ Ru; rot[la] = Ru.T @ Rl; rot[hd] = Rl.T @ Rh
        return Wr + Rh @ SOCK_T, float(np.linalg.norm(Wr - W))
    Rh_r = Rr @ SOCK_R.T
    pr_actual, e_r = solve("R", Rh_r, pr, p.get("pole_r", (-0.5, -0.6, -0.6)))
    Rh_l = Rr @ Rz(p.get("left_roll", 0.0)) @ SOCK_R.T
    hold = np.array(p.get("left_hold", RIFLE_FOREGRIP), float)
    _, e_l = solve("L", Rh_l, pr_actual + Rr @ hold, p.get("pole_l", (0.6, -0.7, -0.2)))
    if report is not None:
        report.append((e_r, e_l))
    return locals_(off)

def pose_idle(t, T=3.0):
    w = 2 * math.pi / T; b = math.sin(w * t); b2 = math.sin(w * t + 1.2)
    return dict(
        spine=Rx(D(2 + 0.7 * b)), chest=Rx(D(1 + 0.9 * b)), neck=Rx(D(-1)),
        head=Ry(D(4 * b2)) @ Rx(D(-2 - 0.8 * b)),
        legL=(D(-2), D(5), D(-3), D(4), D(3)), legR=(D(-2), D(5), D(-3), D(-4), D(-3)),
        rifle_pos=(-0.15, 1.125 + 0.003 * b, 0.19),
        rifle_rot=Ry(D(50 + 1.0 * b2)) @ Rx(D(22 + 1.0 * b)) @ Rz(D(-12)),
        pole_r=(-0.6, -0.5, -0.6), pole_l=(0.7, -0.7, -0.1))

def pose_aim(t, T=2.0):
    w = 2 * math.pi / T; b = math.sin(w * t); b2 = math.sin(w * t + 1.0)
    return dict(
        hips=Ry(D(-20)), spine=Ry(D(-10)) @ Rx(D(6 + 0.4 * b)), chest=Ry(D(-10)) @ Rx(D(4 + 0.5 * b)),
        neck=Ry(D(18)) @ Rx(D(-4)), head=Ry(D(20)) @ Rx(D(1)) @ Rz(D(-5)),
        legL=(D(-15), D(11), D(4), D(14), D(2)), legR=(D(9), D(7), D(-16), D(24), D(-2)),
        rifle_frame="world",
        rifle_pos=(0.075, -0.035 + 0.0025 * b, 0.56),
        rifle_rot=Ry(D(0.5 * b2)) @ Rx(D(0.4 * b)) @ Rz(D(4)),
        pole_r=(-0.8, -0.6, -0.1), pole_l=(0.3, -1.0, -0.1))

# Full cycles and contact times in seconds. Each boot travels against
# the actor velocity during stance. All distances are in metres.
#                          speed   cycle    stance   pelvis  bounce  heel lift
GAITS = {"Walk":          (1.6,    1.00,     .500,    .890,  -.070,   .120),
         "Run":           (5.5,    .50,     .125,    .809,   .060,   .330),
         "Sprint":        (7.5,    52/120,  .100,    .782,   .070,   .415),
         "StrafeLeft":    (5.5,    56/120,  .100,    .797,   .048,   .205),
         "StrafeRight":   (5.5,    56/120,  .100,    .797,   .048,   .205),
         "RunBackward":   (5.5,    56/120,  .100,    .822,   .040,   .150)}

def stride_foot(t, gait):
    speed, period, contact, _, _, lift = GAITS[gait]
    half = .5 * speed * contact
    if t <= contact:
        return half - speed*t, 0., 0.
    # Cubic return with matched toe-off and touchdown velocities. Bring
    # the heel up early so a long stride clears the floor on recovery.
    u = (t-contact)/(period-contact)
    arc = math.sin(math.pi*u)
    travel = -half - speed*(t-contact) + speed*period*u*u*(3-2*u)
    height = lift*arc*(1 + .25*math.sin(2*math.pi*u))
    pitch = D({"Walk": 15, "Sprint": 54}.get(gait, 40))*arc**2*(1 + .55*math.sin(2*math.pi*u))
    return travel, height, pitch

def stride_leg(delta, yaw, pitch):
    # Solve in a plane facing the direction of travel. The knee hinges
    # around X, the ankle cancels the leg rotation when the sole is down.
    x, y, z = Ry(-yaw) @ delta
    reach = np.linalg.norm(delta)
    if not .02 < reach < .82:
        raise ValueError(f"Unreachable boot at {delta}, length {reach}")
    bend = math.acos((reach**2 + .40**2 - .42**2) / (.80 * reach))
    thigh = Ry(yaw) @ Rz(math.atan2(x, -y)) @ Rx(-math.asin(z/reach) - bend)
    shin = Rx(math.acos((reach**2 - .40**2 - .42**2) / (2*.40*.42)))
    foot = (thigh @ shin).T @ Ry(yaw) @ Rx(pitch)
    return thigh, shin, foot

def pose_stride(t, gait):
    _, period, contact, low, bounce, _ = GAITS[gait]
    side = {"StrafeLeft": 1, "StrafeRight": -1}.get(gait, 0)
    sprint = gait == "Sprint"
    phase = 2*math.pi*(t-.5*contact)/period
    sway = math.cos(phase)
    height = low + bounce*math.sin(phase)**2
    hips = Ry(D(26*side + (4 if side else 6)*sway))
    drift = .014*sway
    frames = {}
    for leg, sign in (("L", 1), ("R", -1)):
        step = (t + (0 if sign == (side or 1) else .5*period)) % period
        travel, lift, pitch = stride_foot(step, gait)
        if side:
            # Stagger the two tracks in Z so the feet can pass in a
            # lateral run without one boot going through the other.
            ankle = [side*travel + sign*.088, .10+lift, -side*sign*.145]
            yaw = D(54*side + 4*sign)
        else:
            ankle = [sign*.109, .10+lift, travel]
            yaw = D(3*sign)
        hip = np.array([drift, height, 0]) + hips @ np.array([sign*.11, -.03, 0])
        thigh, shin, foot = stride_leg(ankle-hip, yaw, pitch)
        frames[leg] = hips.T @ thigh, shin, foot
    p = pose_idle(0)
    if gait == "Walk":
        p.update(hips=hips, hips_off=(drift, height-.95, 0), leg_frames=frames,
                 spine=hips.T @ Ry(D(3*sway)) @ Rx(D(4)), chest=Rx(D(2)),
                 neck=Rx(D(-2)), head=Ry(D(-3*sway)) @ Rx(D(-4)))
        return p
    p.update(hips=hips, hips_off=(drift, height-.95, 0), leg_frames=frames,
             spine=hips.T @ Ry(D(4*sway)) @ Rz(D(-8*side)) @ Rx(D(17 if sprint else 9)),
             chest=Ry(D(4*sway)) @ Rx(D(5)), neck=Rx(D(-9 if sprint else -6)),
             head=Ry(D(-8*sway)) @ Rx(D(-12 if sprint else -7)) @ Rz(D(7*side)),
             rifle_pos=(-.15+.01*sway, 1.17+.01*math.cos(2*phase), .20),
             rifle_rot=Ry(D(57+4*sway)) @ Rx(D((-30 if sprint else -14)+3*sway)) @ Rz(D(-8)),
             pole_r=(-.7, -.5, -.5), pole_l=(.7, -.7, -.1))
    return p

def pose_walk(t, T=GAITS["Walk"][1]):
    return pose_stride(t, "Walk")

def pose_run(t, T=GAITS["Run"][1]):
    return pose_stride(t, "Run")

def pose_sprint(t, T=GAITS["Sprint"][1]):
    return pose_stride(t, "Sprint")

def pose_strafe_left(t, T=GAITS["StrafeLeft"][1]):
    return pose_stride(t, "StrafeLeft")

def pose_strafe_right(t, T=GAITS["StrafeRight"][1]):
    return pose_stride(t, "StrafeRight")


def pose_run_backward(t, T=GAITS["RunBackward"][1]):
    # The boots travel the other way. The left one lands at 0 s, as in every other gait, so the stride
    # can be handed over. Upright and with low, quick steps: nobody sees where they are going.
    _, period, contact, low, bounce, _ = GAITS["RunBackward"]
    phase = 2*math.pi*(t-.5*contact)/period
    sway = math.cos(phase)
    height = low + bounce*math.sin(phase)**2
    hips = Ry(D(-5*sway)) @ Rx(D(-3))
    frames = {}
    for leg, sign in (("L", 1), ("R", -1)):
        travel, lift, pitch = stride_foot((t + (0 if sign == 1 else .5*period)) % period, "RunBackward")
        # The boots land a little behind the hips, which keeps the weight over the heels.
        ankle = [sign*.115, .10+lift, -travel-.03]
        hip = np.array([.012*sway, height, 0]) + hips @ np.array([sign*.11, -.03, 0])
        thigh, shin, foot = stride_leg(ankle-hip, D(5*sign), .55*pitch)
        frames[leg] = hips.T @ thigh, shin, foot
    p = pose_idle(0)
    p.update(hips=hips, hips_off=(.012*sway, height-.95, 0), leg_frames=frames,
             spine=hips.T @ Ry(D(3*sway)) @ Rx(D(-1)), chest=Ry(D(3*sway)) @ Rx(D(3)), neck=Rx(D(-1)),
             head=Ry(D(-6*sway)) @ Rx(D(-1)),
             rifle_pos=(-.15+.008*sway, 1.15+.008*math.cos(2*phase), .20),
             rifle_rot=Ry(D(54+3*sway)) @ Rx(D(4+2*sway)) @ Rz(D(-10)),
             pole_r=(-.7, -.5, -.5), pole_l=(.7, -.7, -.1))
    return p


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

def pose_jump(t, T=.9):
    # In place: the game lifts the soldier, 4.5 m/s against 9.81 m/s2, and is at the top after 0.46 s.
    # Heights are those of the lowest point of each sole above the origin, which is never below it.
    hip, lean, right, right_z, right_pitch, left, left_z, left_pitch, arms = curve(t, [
        (0,   .845, 13, 0,   .11,   0, 0,   -.12, 14, 0),
        (.10, .950,  4, 0,   .02,  38, 0,   -.17, 50, .7),
        (.26, .955,  5, .25, .20,  22, .19, -.23, 54, 1),
        (.46, .945, 14, .39, .25,  10, .33, -.15, 40, .55),
        (.66, .935, 11, .25, .23,   2, .21, -.05, 22, .30),
        (.82, .915,  7, .05, .17,  -5, .04, -.04,  6, .10),
        (T,   .900,  8, 0,   .15,  -3, 0,   -.05,  3, 0)])
    frames = {}
    for leg, sign, clear, z, pitch in (("L", 1, left, left_z, left_pitch), ("R", -1, right, right_z, right_pitch)):
        turn = Ry(D(4*sign)) @ Rx(D(pitch))
        rest = -((SOLE[leg] - BIND_POS[B[leg + "_Foot"]]) @ turn.T)[:, 1].min()
        ankle = np.array([sign*.115, rest + clear, z])
        frames[leg] = stride_leg(ankle - np.array([sign*.11, hip-.03, 0]), D(4*sign), D(pitch))
    p = pose_idle(0)
    p.update(hips_off=(0, hip-.95, 0), leg_frames=frames,
             spine=Rx(D(lean)), chest=Rx(D(1+.5*lean)), neck=Rx(D(-1-.4*lean)), head=p["head"] @ Rx(D(-.7*lean)),
             rifle_pos=(-.15, 1.125+.055*arms, .19+.02*arms), rifle_rot=p["rifle_rot"] @ Rx(D(-16*arms)))
    return p

def pose_hit(t, T=.1):
    # Shoulders recoil first, then the helmet catches up. The legs stay planted.
    kick, lag = curve(t, [(0, 0, 0), (.024, .38, .10), (.039, .27, .41),
                          (.068, -.055, .06), (.083, -.015, -.035), (T, 0, 0)])

    p = pose_idle(0)
    p["spine"] = Ry(D(-9*kick)) @ Rz(D(5*kick)) @ Rx(D(2-11*kick))
    p["chest"] = Ry(D(-7*kick)) @ Rx(D(1-8*kick))
    p["neck"] = Rx(D(-1 + 7*kick - 9*lag))
    p["head"] = p["head"] @ Ry(D(9*lag)) @ Rz(D(-7*lag)) @ Rx(D(-7*lag))
    p["rifle_rot"] = p["rifle_rot"] @ Rx(D(-10*kick + 4*lag))
    p["rifle_pos"] = (-.15, 1.125 + .018*abs(kick-lag), .19 - .009*abs(kick-lag))
    return p

def pose_side_fall(t, T, side):
    # The outside knee folds first. The hips move over the planted boot,
    # then shoulder contact rolls the pack toward the ground.
    lean, squat, shift, curl, roll = curve(t, [
        (0, 0, 0, 0, 0, 0), (.11, 6, 8, .028, 5, 0),
        (.28, 14, 25, .115, 14, 6), (.47, 34, 39, .31, 20, 12),
        (.67, 71, 34, .61, 9, 22), (.76, 90, 26, .69, 4, 35),
        (.84, 87, 22, .71, 9, 42), (1.01, 92, 18, .74, 6, 52),
        (1.18, 91, 17, .74, 5, 49), (T, 91, 17, .74, 5, 49)])
    p = pose_idle(0)
    k = roll/49
    p.update(hips=Rz(D(-side*lean)) @ Ry(D(-side*roll)),
             hips_off=(side*shift, 0, -.09*k),
             spine=Rx(D(2+curl)) @ Rz(D(-side*curl*.45)),
             chest=Rx(D(1+curl*.55)) @ Ry(D(-side*roll*.33)),
             neck=Rx(D(-1+curl*.4)), head=p["head"] @ Rz(D(side*(curl*.7-11*k))),
             rifle_rot=Ry(D(16*k)) @ p["rifle_rot"] @ Rx(D(-12*k)),
             rifle_pos=(-.15, 1.125+.045*k, .19))
    for leg, sign in (("L", 1), ("R", -1)):
        fold = squat * (1.35 if sign == side else .70)
        p["leg"+leg] = tuple(map(D, (-2-fold, 5+1.82*fold, -3-.70*fold, sign*4,
                                     sign*(3+4*k) + side*curl*.5)))
    return p

def pose_fall_left(t, T=1.3):
    return pose_side_fall(t, T, 1)

def pose_fall_right(t, T=1.3):
    return pose_side_fall(t, T, -1)

def pose_fall_forward(t, T=1.4):
    # Knees first, then the forearms. Pull the weapon across the chest
    # so the barrel clears the ground as the torso tips forward.
    hip, thigh, knee, boot, shift, bend, roll = curve(t, [
        (0, 0, -2, 5, 0, 0, 0, 0), (.12, 6, -9, 21, 0, .01, 13, 0),
        (.34, 16, -27, 78, 25, .13, 21, 3), (.54, 32, -5, 100, 72, .39, 24, 5),
        (.62, 43, 10, 81, 78, .48, 18, 7), (.78, 72, 51, 55, 92, .69, 11, 13),
        (.89, 83, 82, 19, 91, .78, 1, 23), (.98, 80, 83, 16, 90, .79, 2, 30),
        (1.15, 78, 84, 11, 85, .81, 0, 36), (1.33, 77, 84, 12, 86, .81, 0, 35),
        (T, 77, 84, 12, 86, .81, 0, 35)])
    p = pose_idle(0)
    k = min(1., hip/72)
    p.update(hips=Rx(D(hip)) @ Ry(D(roll*.68)), hips_off=(0, 0, shift),
             spine=Rx(D(2+bend)), chest=Rx(D(1+6*k)),
             neck=Rx(D(-1+30*k)), head=p["head"] @ Ry(D(36*k)),
             rifle_rot=p["rifle_rot"] @ Rx(D(-20*k)),
             rifle_pos=(-.15, 1.125+.055*k, .19))
    for leg, sign in (("L", 1), ("R", -1)):
        p["leg"+leg] = tuple(map(D, (thigh-hip-sign*5*k, knee+sign*6*k, boot-thigh-knee,
                                     sign*4, sign*(3+9*k))))
    return p


def pose_death(t, T=1.5):
    # Absolute sagittal angles. Buckle at the knees, rock back over the
    # heels and settle on the pack. The left leg stays slightly flexed.
    hip, spine, chest, neck, twist, thigh, knee, foot, spread, slide = curve(t, [
        # time  hip spine chest neck turn thigh knee boot splay travel
        (0,       0,   2,   1,  -1,   0,   -2,   5,   0,  3,   0),
        (.10,    -3, -10,  -6,  -5, -12,  -10,  19,   0,  3,   0),
        (.24,    -6,   2,   4,   9,  -8,  -26,  42,   0,  3, -.07),
        (.42,   -17,   5,   6,  12,  -4,  -56,  76,   0,  4, -.20),
        (.60,   -41,   3,   7,  10,   4,  -95,  92, -10,  6, -.44),
        (.74,   -62,   4,   5,  13,   6, -125,  88, -34,  9, -.61),
        (.85,   -77,  -2,  -4,  11,   3, -119,  60, -70, 12, -.71),
        (.94,   -74,   1,  -1,  15,   2, -113,  44, -85, 15, -.74),
        (1.07,  -79,  -2,  -5,   3,   0, -104,  28, -77, 17, -.76),
        (1.24,  -78,  -2,  -4,   6,   0, -102,  24, -76, 17, -.76),
        (1.40,  -78,  -2,  -4,   5,   0, -102,  24, -76, 17, -.76),
        (T,     -78,  -2,  -4,   5,   0, -102,  24, -76, 17, -.76)])
    p = pose_idle(0)
    fall = (spread-3)/14
    settle, = curve(t, [(0, 0), (.66, 0), (.91, .36), (1.15, 1), (1.28, .94), (1.43, 1), (T, 1)])
    p.update(hips=Rx(D(hip)), hips_off=(0, 0, slide),
             spine=Rx(D(spine)), chest=Rx(D(chest)) @ Ry(D(twist)),
             neck=Rx(D(neck)), head=p["head"] @ Ry(D(-30*fall)) @ Rx(D(-6*fall - 21*settle)),
             rifle_rot=Ry(D(27*settle)) @ p["rifle_rot"] @ Rx(D(-14*fall + .6*twist + 12*settle)) @ Rz(D(-26*settle)),
             rifle_pos=(-.15-.035*settle, 1.125+.055*fall-.079*settle, .19+.018*settle))
    for side, sign in (("L", 1), ("R", -1)):
        a = thigh - sign*8*fall
        k = knee + sign*16*fall
        p["leg"+side] = tuple(map(D, (a-hip, k, foot-a-k, sign*(4+9*fall), sign*spread)))
    return p

def ground_fall(local, soldier, rifle):
    """Switch support from soles to armor as the body tips onto its back."""
    g = fk(local)
    palette = np.array(g) @ np.array(INV_BIND)
    heights = np.zeros(len(soldier.pos))
    for indices, weights in zip(soldier.bones4.T, soldier.weights4.T):
        if not weights.any():
            continue
        y = palette[indices, 1, :]
        heights += weights * (np.einsum("ij,ij->i", soldier.pos, y[:, :3]) + y[:, 3])
    socket = g[B["R_HandSocket"]]
    weapon_y = rifle.pos @ socket[1, :3] + socket[1, 3]
    local[B["Hips"]][1, 3] -= min(heights.min(), weapon_y.min())

def pose_shoot(t, T=.1):
    # The first sample is the sighted pose at discharge. The shoulders and
    # helmet follow the rifle with successively longer delays.
    kick, shoulder, head = curve(t, [
        (0, 0, 0, 0), (.018, .70, .19, .02), (.029, .81, .48, .18),
        (.044, .49, .69, .46), (.062, .13, .36, .62),
        (.080, -.046, .04, .12), (T, 0, 0, 0)])

    p = pose_aim(0)
    p["spine"] = p["spine"] @ Rx(D(-2.7*shoulder))
    p["chest"] = p["chest"] @ Ry(D(-2.5*shoulder)) @ Rx(D(-1.8*shoulder))
    p["neck"] = p["neck"] @ Rx(D(3.8*shoulder - 2*head))
    p["head"] = p["head"] @ Rx(D(1.5*head))
    p["rifle_pos"] = np.array(p["rifle_pos"]) + [.003*kick, .021*kick, -.054*kick]
    p["rifle_rot"] = p["rifle_rot"] @ Ry(D(1.25*kick)) @ Rx(D(-6.5*kick)) @ Rz(D(-2*kick))
    return p

# The loose magazine follows the left socket between these two contact keys.
MAG_OUT, MAG_IN = .45, 1.35
MAG_GRIP = np.array([0., -.061, .152])

def pose_reload(t, T=2.0):
    # Bring the rifle inboard, glance down, and roll the magazine well
    # towards the support hand. Keep both feet in their Aim transforms.
    lower, glance, seat = curve(t, [
        (0, 0, 0, 0), (.12, .14, .40, 0), (.34, .95, 1, 0),
        (.46, 1, .96, 0), (.84, .91, 1.12, 0), (1.12, 1, .98, 0),
        (1.30, 1, .92, 0), (MAG_IN, 1, .78, 1), (1.43, 1, .55, -.18),
        (1.56, .88, .2, 0), (1.77, .36, 0, 0), (1.94, .015, 0, 0), (T, 0, 0, 0)])
    p = pose_aim(0)
    p["spine"] = p["spine"] @ Ry(D(6*lower))
    p["chest"] = p["chest"] @ Ry(D(7*lower)) @ Rx(D(-3*lower))
    p["neck"] = p["neck"] @ Ry(D(-9*lower)) @ Rx(D(9*glance))
    p["head"] = p["head"] @ Rx(D(14*glance)) @ Rz(D(-4*glance))
    p["rifle_pos"] = np.array(p["rifle_pos"]) + [.04*lower, -.132*lower + .016*seat, -.113*lower]
    p["rifle_rot"] = Ry(D(46*lower)) @ Rx(D(-17*lower-2*seat)) @ p["rifle_rot"] @ Rz(D(21*lower))
    p["pole_l"] = (.3+.65*lower, -1+.67*lower, -.1-.18*lower)
    # Rifle-local hand path. Clear the foregrip before taking the magazine,
    # draw it down its axis, dip to the belt and push straight back up.
    x, y, z, roll = curve(t, [
        (0, *RIFLE_FOREGRIP, 0), (.15, *RIFLE_FOREGRIP, 0),
        (.26, .084, -.085, .25, -8), (.35, .069, -.096, .17, -5),
        (.42, *MAG_GRIP, 0), (MAG_OUT, *MAG_GRIP, 0),
        (.58, 0, -.197, .176, 0), (.69, .148, -.302, .144, -16),
        (.86, .267, -.393, .063, -30), (.96, .280, -.404, .047, -37),
        (1.09, .168, -.313, .117, -21), (1.21, 0, -.201, .177, 0),
        (1.27, 0, -.148, .167, 0), (MAG_IN, *MAG_GRIP, 0),
        (1.42, *MAG_GRIP, 0), (1.51, .082, -.090, .19, -8),
        (1.59, .068, -.065, .264, -5), (1.69, *RIFLE_FOREGRIP, 0),
        (T, *RIFLE_FOREGRIP, 0)])
    p["left_hold"] = (x, y, z)
    p["left_roll"] = D(roll)
    return p

def magazine_animation(clips):
    """Match the magazine to the baked hand sockets in rifle-local space."""
    identity = np.eye(4)
    bones = [("Root", -1, identity, identity, identity),
             ("Magazine", 0, identity, identity, identity)]
    name, start, end, poses = next(c for c in clips if c[0] == "Reload")
    keys = []
    for t, local in poses:
        mag = identity
        if MAG_OUT < t < MAG_IN:
            g = fk(local)
            left = np.linalg.inv(g[B["R_HandSocket"]]) @ g[B["L_HandSocket"]]
            mag = left @ TR(-MAG_GRIP)
        keys.append((t, [identity, mag]))
    return bones, [(name, start, end, keys)]

FALLS = {"Death", "DeathLeft", "DeathRight", "DeathForward"}
ONE_SHOTS = FALLS | {"HitReaction", "Shoot", "Reload", "Jump"}

CLIPS = [  # name, pose fn, duration (s), sample rate (Hz)
    ("Idle", pose_idle, 3.0, 15),
    ("Walk", pose_walk, GAITS["Walk"][1], 120),
    ("Run",  pose_run, GAITS["Run"][1], 120),
    ("Aim",  pose_aim,  2.0, 15),
    ("StrafeLeft", pose_strafe_left, GAITS["StrafeLeft"][1], 120),
    ("StrafeRight", pose_strafe_right, GAITS["StrafeRight"][1], 120),
    ("HitReaction", pose_hit, .1, 120),
    ("Death", pose_death, 1.5, 60),
    ("Shoot", pose_shoot, .1, 120),
    ("Reload", pose_reload, 2.0, 60),
    ("Sprint", pose_sprint, GAITS["Sprint"][1], 120),
    ("DeathLeft", pose_fall_left, 1.3, 60),
    ("DeathRight", pose_fall_right, 1.3, 60),
    ("DeathForward", pose_fall_forward, 1.4, 60),
    ("RunBackward", pose_run_backward, GAITS["RunBackward"][1], 120),
    ("Jump", pose_jump, .9, 60),
]

def sample_clip(name):
    for n, fn, dur, rate in CLIPS:
        if n != name: continue
        steps = int(round(dur * rate)); rep = []
        keys = []
        if name in FALLS:
            soldier, rifle = build_soldier(), build_rifle()
        for i in range(steps + 1):
            t = dur * i / steps
            phase = 0.0 if i == steps and name not in ONE_SHOTS else t
            local = make_pose(fn(phase, dur), rep)
            if name in FALLS:
                ground_fall(local, soldier, rifle)
            keys.append((t, local))
        return dur, keys, rep
    raise KeyError(name)
