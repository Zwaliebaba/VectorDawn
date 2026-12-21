"""CMO writer and an independent reader (layout per VSD3DStarter CMO.h).
File matrices are XMFLOAT4X4 row-major, row-vector convention (v' = v * M),
i.e. the transpose of the column-vector matrices used in rig.py."""
import struct
import numpy as np

def _wstr(s):
    if not s: return struct.pack("<I", 0)
    return struct.pack("<I", len(s) + 1) + (s + "\0").encode("utf-16-le")
def _m44(M):
    return np.asarray(M, np.float32).T.astype("<f4").tobytes()   # column conv -> row conv, row-major

def write_cmo(path, mesh, bones=None, clips=None):
    """mesh: rig.Mesh (baked). bones: list of (name, parent, invbind, bind, local) column-conv 4x4.
    clips: list of (name, start, end, [(time, [local 4x4 per bone])])."""
    o = bytearray()
    o += struct.pack("<I", 1)
    o += _wstr(mesh.name)
    o += struct.pack("<I", len(mesh.materials))
    for name, dif, emi, spec, power in mesh.materials:
        o += _wstr(name)
        amb = tuple(0.25 * c for c in dif)
        o += struct.pack("<4f4f4ff4f", *amb, 1.0, *dif, 1.0, *spec, 1.0, power, *emi, 1.0)
        o += _m44(np.eye(4))
        o += _wstr("Phong.dgsl")
        for _ in range(8): o += _wstr("")
    skinned = bones is not None
    o += struct.pack("<B", 1 if skinned else 0)
    o += struct.pack("<I", len(mesh.subs))
    for mat, start, prims in mesh.subs:
        o += struct.pack("<5I", mat, 0, 0, start, prims)
    o += struct.pack("<I", 1) + struct.pack("<I", len(mesh.idx)) + mesh.idx.astype("<u2").tobytes()
    nv = len(mesh.pos)
    vb = np.zeros(nv, dtype=[("p", "<f4", 3), ("n", "<f4", 3), ("t", "<f4", 4), ("c", "<u4"), ("uv", "<f4", 2)])
    vb["p"] = mesh.pos; vb["n"] = mesh.nor; vb["t"][:, :3] = mesh.tan; vb["t"][:, 3] = 1.0
    vb["c"] = 0xFFFFFFFF; vb["uv"] = mesh.uv
    assert vb.dtype.itemsize == 52
    o += struct.pack("<I", 1) + struct.pack("<I", nv) + vb.tobytes()
    if skinned:
        sk = np.zeros(nv, dtype=[("i", "<u4", 4), ("w", "<f4", 4)])
        sk["i"] = mesh.bones4; sk["w"] = mesh.weights4
        assert sk.dtype.itemsize == 32
        o += struct.pack("<I", 1) + struct.pack("<I", nv) + sk.tobytes()
    else:
        o += struct.pack("<I", 0)
    lo = mesh.pos.min(0); hi = mesh.pos.max(0); c = (lo + hi) / 2
    r = float(np.linalg.norm(mesh.pos - c, axis=1).max())
    o += struct.pack("<10f", *c, r, *lo, *hi)
    if skinned:
        o += struct.pack("<I", len(bones))
        for name, parent, inv, bind, local in bones:
            o += _wstr(name) + struct.pack("<i", parent) + _m44(inv) + _m44(bind) + _m44(local)
        clips = clips or []
        o += struct.pack("<I", len(clips))
        for name, start, end, keys in clips:
            o += _wstr(name) + struct.pack("<ffI", start, end, len(keys) * len(bones))
            for t, locs in keys:                      # sorted by time, then bone index
                for b, M in enumerate(locs):
                    o += struct.pack("<If", b, t) + _m44(M)
    with open(path, "wb") as f: f.write(o)
    return len(o)

class _R:
    def __init__(self, d): self.d = d; self.o = 0
    def u32(self): v = struct.unpack_from("<I", self.d, self.o)[0]; self.o += 4; return v
    def raw(self, n): v = self.d[self.o:self.o + n]; assert len(v) == n, "EOF"; self.o += n; return v
    def wstr(self):
        n = self.u32(); return self.raw(2 * n).decode("utf-16-le").rstrip("\0")
    def arr(self, dt, n): return np.frombuffer(self.raw(np.dtype(dt).itemsize * n), dtype=dt, count=n)
    def m44(self): return self.arr("<f4", 16).reshape(4, 4)     # row-vector convention, as stored

def read_cmo(path):
    r = _R(open(path, "rb").read()); meshes = []
    for _ in range(r.u32()):
        m = {"name": r.wstr(), "materials": []}
        for _ in range(r.u32()):
            name = r.wstr(); f = r.arr("<f4", 17); uvx = r.m44(); ps = r.wstr(); tex = [r.wstr() for _ in range(8)]
            m["materials"].append(dict(name=name, ambient=f[0:4], diffuse=f[4:8], specular=f[8:12], power=f[12],
                                       emissive=f[13:17], uv=uvx, ps=ps, tex=tex))
        skel = r.raw(1)[0]
        m["submeshes"] = r.arr("<u4", 5 * r.u32()).reshape(-1, 5)
        m["ibs"] = [r.arr("<u2", r.u32()) for _ in range(r.u32())]
        vdt = [("p", "<f4", 3), ("n", "<f4", 3), ("t", "<f4", 4), ("c", "<u4"), ("uv", "<f4", 2)]
        m["vbs"] = [r.arr(vdt, r.u32()) for _ in range(r.u32())]
        m["skin"] = [r.arr([("i", "<u4", 4), ("w", "<f4", 4)], r.u32()) for _ in range(r.u32())]
        m["extents"] = r.arr("<f4", 10)
        m["bones"] = []; m["clips"] = []
        if skel:
            for _ in range(r.u32()):
                name = r.wstr(); parent = struct.unpack("<i", r.raw(4))[0]
                m["bones"].append(dict(name=name, parent=parent, inv=r.m44(), bind=r.m44(), local=r.m44()))
            for _ in range(r.u32()):
                name = r.wstr(); st, en = r.arr("<f4", 2); nk = r.u32()
                keys = r.arr([("b", "<u4"), ("t", "<f4"), ("m", "<f4", (4, 4))], nk)
                m["clips"].append(dict(name=name, start=float(st), end=float(en), keys=keys))
        meshes.append(m)
    assert r.o == len(r.d), f"trailing bytes: {len(r.d) - r.o}"
    return meshes
