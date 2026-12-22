import sys, numpy as np, rig
from cmo_io import write_cmo, read_cmo
# The soldier in the repository is newer than the one made here, so it is written only when asked for.
with_soldier = "--soldier" in sys.argv
places = [word for word in sys.argv[1:] if word != "--soldier"]
out = places[0] if places else "out"
import os; os.makedirs(out, exist_ok=True)
soldier = rig.build_soldier(); rifle = rig.build_rifle()
bones = [(rig.BONES[i][0], rig.PARENT[i], rig.INV_BIND[i], rig.BIND_G[i], rig.BIND_L[i]) for i in range(rig.NB)]
clips = []
for name, fn, dur, rate in rig.CLIPS:
    d, keys, rep = rig.sample_clip(name)
    er = max(e[0] for e in rep); el = max(e[1] for e in rep)
    print(f"{name:5s} dur={d:.4f}s keys={len(keys)}x{rig.NB} ik-miss right={er*1000:.2f}mm left={el*1000:.2f}mm")
    clips.append((name, 0.0, d, keys))
if with_soldier:
    n1 = write_cmo(f"{out}/soldier.cmo", soldier, bones, clips)
n2 = write_cmo(f"{out}/rifle.cmo", rifle)
rifle_bones, rifle_clips = rig.magazine_animation(clips)
write_cmo(f"{out}/rifle_animated.cmo", rifle, rifle_bones, rifle_clips)
autorifle = rig.build_autorifle()
n3 = write_cmo(f"{out}/autorifle.cmo", autorifle, rifle_bones, rifle_clips)
if with_soldier:
    print("soldier.cmo", n1, "bytes, verts", len(soldier.pos), "tris", len(soldier.idx)//3, "submeshes", len(soldier.subs))
print("rifle.cmo  ", n2, "bytes, verts", len(rifle.pos), "tris", len(rifle.idx)//3, "submeshes", len(rifle.subs))
print("autorifle.cmo", n3, "bytes, verts", len(autorifle.pos), "tris", len(autorifle.idx)//3, "submeshes", len(autorifle.subs))
for f in (*(["soldier"] if with_soldier else []), "rifle", "rifle_animated", "autorifle"):
    m = read_cmo(f"{out}/{f}.cmo")[0]
    print(f, "re-read ok:", m["name"], [x["name"] for x in m["materials"]], "bones", len(m["bones"]), "clips", [(c["name"], len(c["keys"])) for c in m["clips"]])
