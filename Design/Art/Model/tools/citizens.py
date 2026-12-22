"""The citizens: unarmed people for a city. Two bodies, eight outfits, three clips, and the checks on them.

Uses the soldier's conventions and mesh builder (rig.py): right-handed, +Y up, faces +Z, meters. The bones carry the
soldier's names, without the two hand sockets, at the places of a smaller body. Both bodies are modeled 1.80 m tall and
scaled at the end, so one set of poses serves them all.

    python citizens.py ../../Citizen     checks the clips and writes the models and preview.png into that directory
"""
import math
import sys
from pathlib import Path

import numpy as np

import rig
from cmo_io import read_cmo, write_cmo
from preview import sheet, studio, unit
from render import pose_globals, skinned
from rig import D, I3, TR, B, Rg, Rx, Ry, Rz, curve, nrm

NAMES = [bone[0] for bone in rig.BONES[:18]]
PARENT = rig.PARENT[:18]

# ---------------------------------------------------------------- the two bodies


class Body:
    def __init__(self, scale, shoulder, hip, chest, waist, seat, neck, arm, sway):
        self.scale = scale              # of a height of 1.80 m
        self.shoulder, self.hip = shoulder, hip
        self.chest, self.waist, self.seat = chest, waist, seat      # half width and half depth
        self.neck, self.arm = neck, arm
        self.sway = sway                # how far the hips swing, 1 for the man
        places = {"Root": (0, 0, 0), "Hips": (0, .96, 0), "Spine": (0, 1.08, 0), "Chest": (0, 1.24, 0), "Neck": (0, 1.48, 0),
                  "Head": (0, 1.55, 0)}
        for side, sign in (("L", 1), ("R", -1)):
            places |= {side + "_UpperArm": (sign*shoulder, 1.425, 0), side + "_LowerArm": (sign*shoulder, 1.145, 0),
                       side + "_Hand": (sign*shoulder, .895, 0), side + "_UpperLeg": (sign*hip, .93, 0),
                       side + "_LowerLeg": (sign*hip, .51, 0), side + "_Foot": (sign*hip, .09, 0)}
        self.place = np.array([places[name] for name in NAMES], float)
        self.offset = np.array([self.place[i] - (self.place[PARENT[i]] if PARENT[i] >= 0 else 0) for i in range(18)])


MAN = Body(1.0, .205, .092, (.178, .112), (.150, .100), (.160, .108), .056, 1.0, 1.0)
WOMAN = Body(.945, .175, .096, (.146, .104), (.112, .084), (.164, .112), .044, .86, 1.7)

# ---------------------------------------------------------------- materials
# A material is a place that the game gives a color, not a color. These are what an outfit wears when the game gives none.
STONE, SAND, CLAY, CHALK = (.56, .55, .53), (.66, .56, .45), (.55, .39, .32), (.79, .77, .73)
DUSK, INK, UMBER, ASH = (.37, .41, .46), (.17, .20, .25), (.30, .23, .19), (.40, .41, .43)
SKINS = [(.88, .69, .57), (.76, .55, .41), (.55, .37, .26), (.34, .22, .16)]
HAIRS = [(.09, .075, .07), (.25, .155, .10), (.52, .39, .24), (.62, .61, .59)]
CLOTH, SECOND, TROUSERS, SKIN, HAIR, BLACK = "Cloth", "ClothSecond", "Trousers", "Skin", "Hair", "Black"


def materials(cloth, second, trousers, skin, hair):
    return [(CLOTH, cloth, (0, 0, 0), (.045, .045, .045), 10.), (SECOND, second, (0, 0, 0), (.045, .045, .045), 10.),
            (TROUSERS, trousers, (0, 0, 0), (.040, .040, .040), 10.), (SKIN, skin, (0, 0, 0), (.090, .080, .075), 16.),
            (HAIR, hair, (0, 0, 0), (.100, .095, .090), 22.), rig.SOLDIER_MATS[3]]


# ---------------------------------------------------------------- geometry
def smooth(x):
    x = min(1., max(0., x))
    return x*x*(3 - 2*x)


class Figure(rig.Mesh):
    def __init__(self, name, body, mats):
        super().__init__(name, mats)
        self.body = body

    def drape(self, mat, rings, inside=BLACK):
        """The skirt of a coat or dress: rings of (height, half width, half depth, middle) from the waist down. Each half
        hangs on its own thigh, with a narrow fold between them, so that a leg that swings takes its cloth along."""
        points = []
        for y, hx, hz, cz in rings:
            c, fold = .42*min(hx, hz), .016
            outline = [(hx, -hz+c), (hx, hz-c), (hx-c, hz), (fold, hz), (-fold, hz), (-hx+c, hz), (-hx, hz-c), (-hx, -hz+c),
                       (-hx+c, -hz), (-fold, -hz), (fold, -hz), (hx-c, -hz)]
            points.append(np.array([(x, y, cz + z) for x, z in outline]))

        def hold(p):
            down = smooth((1.000 - p[1])/.13)
            left = smooth(.5 + p[0]/.036)
            return sorted(((1-down, "Hips"), (down*left, "L_UpperLeg"), (down*(1-left), "R_UpperLeg")), reverse=True)

        def face(corners, material):
            corners = np.array(corners)
            normal = nrm(np.cross(corners[1] - corners[0], corners[2] - corners[0]))
            tangent = nrm(corners[1] - corners[0])
            count = len(corners)
            bones, weights = np.zeros((count, 4), int), np.zeros((count, 4))
            for n, corner in enumerate(corners):
                for slot, (weight, bone) in enumerate(hold(corner)):
                    if weight > 0:
                        bones[n, slot], weights[n, slot] = B[bone], weight
            index = [i for k in range(1, count-1) for i in (0, k, k+1)]
            self.parts.append((corners, np.tile(normal, (count, 1)), np.tile(tangent, (count, 1)), np.zeros((count, 2)),
                               np.array(index), bones, weights, self._mat(material)))
        for upper, lower in zip(points, points[1:]):
            for i in range(12):
                j = (i + 1) % 12
                face([lower[i], upper[i], upper[j], lower[j]], mat)
        face(points[-1], inside)

    def trunk(self, mat, below):
        """From the seat to the neck in one skin. `below` is what the hips wear."""
        (cx, cz), (wx, wz), (sx, sz) = self.body.chest, self.body.waist, self.body.seat
        bust = .016 if self.body is WOMAN else .004
        self.loft([Rg(.835, .060, .060, .024, "Hips"), Rg(.880, sx-.012, sz-.006, .044, "Hips"), Rg(.945, sx, sz, .046, "Hips"),
                   Rg(1.020, (sx+wx)/2+.006, (sz+wz)/2, .042, {"Hips": .8, "Spine": .2}),
                   Rg(1.090, wx, wz, .038, {"Spine": .7, "Hips": .3}), Rg(1.170, wx+.008, wz+.004, .040, {"Spine": .6, "Chest": .4}),
                   Rg(1.270, cx-.006, cz, .044, "Chest", cz=bust), Rg(1.330, cx, cz+.004, .046, "Chest", cz=bust),
                   Rg(1.420, cx+.004, cz-.014, .046, "Chest"), Rg(1.462, cx-.030, cz-.030, .036, "Chest"),
                   Rg(1.500, .070, .066, .026, "Chest")], [below]*3 + [mat]*7)

    def neck(self):
        n = self.body.neck
        self.loft([Rg(1.470, n+.006, n+.008, .022, "Chest"), Rg(1.520, n, n+.004, .020, "Neck"), Rg(1.620, n, n+.004, .020, "Head", cz=.004)],
                  [SKIN]*2)

    def arms(self, upper_mat, lower_mat, cuff=None, bare=False):
        """Sleeves and hands. With `bare` the sleeve ends above the elbow."""
        k = self.body.arm
        for side, sign in (("L", 1), ("R", -1)):
            u, f, h = (side + part for part in ("_UpperArm", "_LowerArm", "_Hand"))
            x = sign*self.body.shoulder

            def ring(y, hx, hz, w, x=x):
                return Rg(y, hx*k, hz*k, .4*hx*k, w, cx=x)
            low = SKIN if bare else lower_mat
            slim = .84 if bare else 1.
            self.loft([ring(1.456, .034, .042, u, x - sign*.016), ring(1.436, .053, .060, u, x - sign*.006), ring(1.390, .060, .067, u),
                       ring(1.230, .053, .059, u), ring(1.205, .052*slim, .058*slim, u), ring(1.175, .050*slim, .056*slim, {u: .8, f: .2}),
                       ring(1.145, .050*slim, .056*slim, {u: .5, f: .5}), ring(1.115, .049*slim, .055*slim, {f: .8, u: .2}),
                       ring(1.030, .048*slim, .053*slim, f), ring(.915, .042*slim, .046*slim, f), ring(.900, .032, .036, f)],
                      [upper_mat]*4 + [low]*6)
            if cuff:
                self.loft([ring(.968, .046, .050, f), ring(.960, .051, .055, f), ring(.918, .049, .053, f), ring(.910, .042, .046, f)], [cuff]*3)
            # A flat hand with the fingers together, and a thumb.
            self.loft([ring(.915, .027, .031, f), ring(.880, .026, .036, h), ring(.815, .024, .043, h), ring(.755, .021, .036, h),
                       ring(.715, .014, .024, h)], [SKIN]*4)
            self.add(SKIN, h, (x - sign*.012*k, .822, .046*k), (.026*k, .072, .024*k), top=(.9, .9), bot=(.7, .7))

    def legs(self, mat, wide=1.):
        """Trousers or stockings down to the ankle."""
        for side, sign in (("L", 1), ("R", -1)):
            u, s, f = (side + part for part in ("_UpperLeg", "_LowerLeg", "_Foot"))
            x = sign*self.body.hip

            def ring(y, hx, hz, w, cz=0.):
                return Rg(y, hx*wide, hz*wide, .4*hx*wide, w, cx=x, cz=cz)
            self.loft([ring(.955, .062, .078, u), ring(.880, .080, .096, u), ring(.780, .079, .092, u), ring(.610, .066, .075, u),
                       ring(.550, .062, .070, {u: .8, s: .2}), ring(.510, .061, .070, {u: .5, s: .5}), ring(.470, .060, .068, {s: .8, u: .2}),
                       ring(.370, .061, .070, s, -.008), ring(.200, .052, .058, s, -.004), ring(.105, .049, .056, {s: .6, f: .4}),
                       ring(.075, .044, .050, f)], [mat]*10)

    def shoes(self, boot=False):
        for side, sign in (("L", 1), ("R", -1)):
            f, x = side + "_Foot", sign*self.body.hip
            slim = 1. if self.body is MAN else .88
            rings = [(y, hx*slim, hz, cz) for y, hx, hz, cz in SHOE]
            self.loft([Rg(y, hx, hz, .55*hx, f, cx=x, cz=cz) for y, hx, hz, cz in rings], [BLACK]*(len(rings)-1))
            if boot:
                s = side + "_LowerLeg"
                self.loft([Rg(.080, .052, .060, .022, {f: .6, s: .4}, cx=x), Rg(.120, .058, .066, .024, s, cx=x),
                           Rg(.290, .066, .074, .027, s, cx=x, cz=-.005), Rg(.305, .060, .068, .025, s, cx=x, cz=-.005)], [BLACK]*3)

    def head(self):
        """One faceted block with a jaw. Brow, nose and eyes are the only features, enough to see where it looks."""
        w = 1. if self.body is MAN else .94
        jaw = .062 if self.body is MAN else .050
        self.loft([Rg(1.562, jaw-.020, .052, .020, "Head", cz=.030), Rg(1.580, jaw, .076, .026, "Head", cz=.018),
                   Rg(1.625, .078*w, .096, .032, "Head", cz=.010), Rg(1.690, .084*w, .102, .034, "Head", cz=.006),
                   Rg(1.752, .083*w, .100, .034, "Head", cz=.002), Rg(1.788, .060*w, .072, .028, "Head", cz=-.004)], [SKIN]*5)
        self.add(SKIN, "Head", (0, 1.662, .113), (.026, .052, .030), top=(.55, .30), bot=(1, 1))
        for sign in (1, -1):
            self.add(BLACK, "Head", (sign*.033*w, 1.690, .1070), (.022, .013, .006))
            self.add(HAIR, "Head", (sign*.034*w, 1.710, .1075), (.036, .008 if self.body is MAN else .006, .010))
            self.cbox(SKIN, "Head", (sign*.086*w, 1.672, .000), (.014, .044, .030), .004)
        self.add(BLACK if self.body is MAN else HAIR, "Head", (0, 1.622, .1055), (.034, .005, .004))

    def hair(self, style):
        w = 1. if self.body is MAN else .94

        def cap(low, top=1.806, out=.008):
            """Covers the skull, with the front edge at the hairline and the back down to `low`."""
            self.loft([Rg(1.728, .083*w+out, .088, .034, "Head", cz=-.018), Rg(1.760, .083*w+out, .102, .036, "Head", cz=-.004),
                       Rg(1.790, .072*w+out, .086, .034, "Head", cz=-.006), Rg(top, .046, .058, .024, "Head", cz=-.010)], [HAIR]*3)
            self.loft([Rg(low, .056*w+out, .030, .016, "Head", cz=-.070), Rg(low+.030, .076*w+out, .038, .020, "Head", cz=-.068),
                       Rg(1.745, .083*w+out, .044, .022, "Head", cz=-.064)], [HAIR]*2)
        if style == "Short":
            cap(1.640)
        elif style == "Swept":
            cap(1.630, 1.812)
            self.cbox(HAIR, "Head", (.018, 1.788, .062), (.130, .036, .066), .012)
        elif style == "Beard":
            cap(1.640)
            self.loft([Rg(1.540, .034, .034, .014, "Head", cz=.068), Rg(1.568, .058, .062, .022, "Head", cz=.052),
                       Rg(1.612, .081, .070, .028, "Head", cz=.042), Rg(1.622, .081, .066, .028, "Head", cz=.040)], [HAIR]*3)
        elif style == "Bald":
            self.loft([Rg(1.628, .070, .030, .016, "Head", cz=-.066), Rg(1.650, .088, .046, .022, "Head", cz=-.056),
                       Rg(1.715, .090, .050, .022, "Head", cz=-.054), Rg(1.725, .080, .044, .020, "Head", cz=-.054)], [HAIR]*3)
        elif style == "Bun":
            cap(1.640)
            self.loft([Rg(1.722, .026, .030, .012, "Head", cz=-.122), Rg(1.742, .044, .042, .018, "Head", cz=-.128),
                       Rg(1.782, .044, .042, .018, "Head", cz=-.128), Rg(1.802, .026, .028, .012, "Head", cz=-.122)], [HAIR]*3)
        elif style == "Bob":
            cap(1.570, out=.012)
            for sign in (1, -1):
                self.loft([Rg(1.572, .012, .046, .006, "Head", cx=sign*.084, cz=-.014), Rg(1.600, .017, .060, .008, "Head", cx=sign*.086, cz=-.010),
                           Rg(1.745, .015, .062, .008, "Head", cx=sign*.082, cz=-.010)], [HAIR]*2)
            self.cbox(HAIR, "Head", (0, 1.752, .080), (.140, .046, .044), .010)
        elif style == "Tail":
            cap(1.650)
            start = len(self.parts)
            self.loft([Rg(-.215, .012, .012, .005, "Head"), Rg(-.150, .030, .028, .012, "Head"), Rg(-.030, .032, .030, .013, "Head"),
                       Rg(.000, .020, .020, .008, "Head")], [HAIR]*3)
            for pos, normal, tangent, *_ in self.parts[start:]:
                for v in (pos, normal, tangent):
                    v[:] = v @ Rx(D(16)).T
                pos += (0, 1.758, -.112)
        elif style == "Scarf":
            # A headscarf: it frames the face, and its folds lie around the neck.
            self.loft([Rg(1.540, .070, .076, .030, "Head", cz=-.022), Rg(1.600, .091, .088, .036, "Head", cz=-.026),
                       Rg(1.725, .096, .094, .038, "Head", cz=-.024), Rg(1.770, .092, .112, .040, "Head", cz=-.004),
                       Rg(1.800, .074, .088, .034, "Head", cz=-.008), Rg(1.818, .044, .054, .022, "Head", cz=-.012)], [SECOND]*5)
        else:
            raise ValueError(style)

    def band(self, mat, y, high, hx, hz, bone, cz=0.):
        self.loft([Rg(y-high/2, hx, hz, .044, bone, cz=cz), Rg(y+high/2, hx, hz, .044, bone, cz=cz)], [mat])

    def collar(self, mat, high=.05, wide=0.):
        n = self.body.neck
        self.loft([Rg(1.478, n+.034+wide, n+.034+wide, .030, "Chest", cz=-.002), Rg(1.492+high, n+.024+wide, n+.026+wide, .026, "Chest", cz=-.006)], [mat])

    def lapel(self, mat, low, wide=.030):
        """A strip down the front, following the chest: what is worn below an open coat, or a row of fastenings."""
        depth = {1.10: self.body.waist[1]+.004, 1.29: self.body.chest[1]+(.020 if self.body is WOMAN else .008), 1.40: self.body.chest[1]-.006,
                 1.478: .070}
        heights = [y for y in depth if y >= low]
        self.loft([Rg(y, wide, .014, .006, {1.10: "Spine"}.get(y, "Chest"), cz=depth[y]-.004) for y in heights], [mat]*(len(heights)-1))


SHOE = [(.000, .040, .128, .056), (.010, .046, .134, .056), (.036, .047, .130, .054), (.066, .045, .094, .024), (.112, .046, .056, .000)]
OUTFITS = {}


def outfit(name, body, hair, *colors):
    def register(dress):
        OUTFITS[name] = (body, hair, colors, dress)
        return dress
    return register


@outfit("CitizenManCoat", MAN, "Short", DUSK, CHALK, INK, SKINS[0], HAIRS[1])
def man_coat(m):
    m.trunk(CLOTH, CLOTH)
    m.drape(CLOTH, [(1.055, .163, .112, 0), (.940, .178, .128, 0), (.800, .192, .144, 0), (.545, .206, .162, -.004)])
    m.lapel(SECOND, 1.29)
    m.collar(CLOTH, .045, .010)
    m.arms(CLOTH, CLOTH, CLOTH)
    m.legs(TROUSERS, .93)
    m.shoes()


@outfit("CitizenManWorker", MAN, "Beard", CLAY, SAND, UMBER, SKINS[1], HAIRS[0])
def man_worker(m):
    m.trunk(CLOTH, TROUSERS)
    m.band(CLOTH, 1.015, .075, .168, .116, "Hips")
    m.band(BLACK, .966, .034, .166, .114, "Hips")
    m.collar(SECOND, .012)
    # A yoke over the shoulders, and pockets on the thighs.
    m.loft([Rg(1.375, .190, .118, .048, "Chest", cz=.002), Rg(1.425, .188, .106, .046, "Chest"), Rg(1.474, .138, .088, .036, "Chest")], [SECOND]*2)
    for side, sign in (("L", 1), ("R", -1)):
        m.cbox(TROUSERS, side + "_UpperLeg", (sign*.176, .725, 0), (.030, .150, .110), .006)
    m.arms(CLOTH, CLOTH, SECOND)
    m.legs(TROUSERS, 1.06)
    m.shoes(boot=True)


@outfit("CitizenManTunic", MAN, "Bald", STONE, INK, ASH, SKINS[3], HAIRS[3])
def man_tunic(m):
    m.trunk(CLOTH, CLOTH)
    m.drape(CLOTH, [(1.050, .158, .108, 0), (.940, .174, .124, 0), (.750, .188, .140, 0)])
    m.band(SECOND, 1.062, .060, .160, .110, "Spine")
    m.lapel(SECOND, 1.10, .016)
    m.collar(SECOND, .035)
    m.arms(CLOTH, CLOTH, SECOND)
    m.legs(TROUSERS, .93)
    m.shoes()


@outfit("CitizenManVest", MAN, "Swept", INK, CHALK, STONE, SKINS[2], HAIRS[0])
def man_vest(m):
    m.trunk(CLOTH, TROUSERS)
    m.band(CLOTH, 1.000, .070, .166, .114, "Hips")
    m.lapel(SECOND, 1.29, .040)
    m.collar(SECOND, .020)
    m.arms(SECOND, SECOND, bare=True)
    m.legs(TROUSERS)
    m.shoes()


@outfit("CitizenWomanCoat", WOMAN, "Bun", SAND, CLAY, INK, SKINS[2], HAIRS[0])
def woman_coat(m):
    m.trunk(CLOTH, CLOTH)
    m.drape(CLOTH, [(1.090, .120, .092, 0), (.950, .180, .130, 0), (.780, .206, .156, 0), (.500, .240, .190, -.006)])
    m.band(SECOND, 1.092, .044, .122, .094, "Spine")
    m.lapel(SECOND, 1.29, .026)
    m.collar(CLOTH, .050, .012)
    m.arms(CLOTH, CLOTH, SECOND)
    m.legs(TROUSERS, .90)
    m.shoes(boot=True)


@outfit("CitizenWomanDress", WOMAN, "Bob", CHALK, DUSK, DUSK, SKINS[0], HAIRS[2])
def woman_dress(m):
    m.trunk(CLOTH, CLOTH)
    m.drape(CLOTH, [(1.090, .118, .090, 0), (.960, .176, .126, 0), (.800, .196, .148, 0), (.560, .222, .174, 0), (.500, .228, .180, 0)])
    m.band(SECOND, 1.094, .070, .121, .093, "Spine")
    m.arms(CLOTH, CLOTH, bare=True)
    m.legs(TROUSERS, .80)
    m.shoes()


@outfit("CitizenWomanWorker", WOMAN, "Tail", DUSK, STONE, UMBER, SKINS[1], HAIRS[1])
def woman_worker(m):
    m.trunk(CLOTH, TROUSERS)
    m.band(CLOTH, 1.055, .055, .134, .100, "Hips")
    m.loft([Rg(1.385, .154, .108, .046, "Chest", cz=.006), Rg(1.425, .157, .098, .046, "Chest"), Rg(1.474, .108, .080, .036, "Chest")], [SECOND]*2)
    m.collar(SECOND, .022)
    m.arms(CLOTH, CLOTH, SECOND)
    m.legs(TROUSERS, .96)
    m.shoes(boot=True)


@outfit("CitizenWomanShawl", WOMAN, "Scarf", ASH, CLAY, INK, SKINS[3], HAIRS[0])
def woman_shawl(m):
    m.trunk(CLOTH, CLOTH)
    m.drape(CLOTH, [(1.080, .120, .092, 0), (.950, .178, .128, 0), (.720, .198, .150, 0)])
    # The shawl lies on the shoulders and hangs lower in front than the arms begin.
    m.loft([Rg(1.300, .170, .136, .058, "Chest", cz=.008), Rg(1.330, .176, .140, .060, "Chest", cz=.008), Rg(1.440, .170, .112, .056, "Chest"),
            Rg(1.500, .088, .086, .034, "Chest"), Rg(1.545, .070, .072, .028, "Chest", cz=-.004)], [SECOND]*4)
    m.arms(CLOTH, CLOTH, SECOND)
    m.legs(TROUSERS, .92)
    m.shoes()


def build(name):
    body, hair, colors, dress = OUTFITS[name]
    m = Figure(name, body, materials(*colors))
    dress(m)
    m.neck()
    m.head()
    m.hair(hair)
    m.bake()
    m.pos = m.pos*body.scale
    return m


# ---------------------------------------------------------------- posing
TOE, HEEL = SHOE[0][3] + SHOE[0][2], SHOE[0][3] - SHOE[0][2]
SOLE = np.array([(sx*hx, y - .09, cz + sz*hz) for y, hx, hz, cz in SHOE[:3] for sx in (1, -1) for sz in (1, -1)])


def planted(z, pitch):
    """The ankle over a sole that would lie flat with the ankle at z, rolled over its heel or toe by pitch."""
    turn = Rx(pitch)
    pivot = np.array([0, -.09, TOE if pitch > 0 else HEEL])
    return -(SOLE @ turn.T)[:, 1].min(), z + pivot[2] - (turn @ pivot)[2]


def leg(hip, ankle, yaw, pitch):
    """Turns of thigh, shin and foot in the world of the hips' parent, and what the leg falls short."""
    way = Ry(-yaw) @ (ankle - hip)
    far = np.linalg.norm(way)
    reach = min(far, .8395)
    thigh = Ry(yaw) @ Rz(math.atan2(way[0], -way[1])) @ Rx(-math.asin(way[2]/far) - math.acos(reach/.84))
    shin = Rx(2*math.acos(reach/.84))
    return thigh, shin, (thigh @ shin).T @ Ry(yaw) @ Rx(pitch), far - reach


def pose(body, lift, drift, hips, spine, chest, neck, head, arms, feet, misses):
    turn = {"Hips": hips, "Spine": spine, "Chest": chest, "Neck": neck, "Head": head}
    middle = body.place[B["Hips"]] + [drift, lift, 0]
    for side, (ankle, yaw, pitch, down) in feet.items():
        hip = middle + hips @ body.offset[B[side + "_UpperLeg"]]
        thigh, shin, foot, miss = leg(hip, np.array(ankle), yaw, pitch)
        turn |= {side + "_UpperLeg": hips.T @ thigh, side + "_LowerLeg": shin, side + "_Foot": foot}
        misses.append(miss if down else 0.)       # in the air a foot that is held a little shorter is still right
    for side, (shoulder, elbow, wrist) in arms.items():
        turn |= {side + "_UpperArm": shoulder, side + "_LowerArm": elbow, side + "_Hand": wrist}
    joints = []
    for i, name in enumerate(NAMES):
        place = body.offset[i] + ([drift, lift, 0] if name == "Hips" else 0)
        joints.append(TR(place*body.scale, turn.get(name, I3)))
    return joints


# speed in m/s, seconds for two steps, share of it that a foot is on the ground, where the middle of that lies before the
# hips, lowest hips, rise, how high a foot swings
GAITS = {"Walk": (1.3, 1.0, .62, -.055, -.065, .045, .030), "Run": (3.6, .65, .32, -.11, -.088, .045, .10)}
ROLL = {  # pitch of the foot over the cycle: heel first, flat, up onto the toe, and through the air
    "Walk": [(0, -17), (.09, 0), (.33, 0), (.62, 52), (.70, 58), (.88, -6), (1, -17)],
    "Run": [(0, -8), (.05, 0), (.13, 0), (.32, 50), (.50, 74), (.86, 4), (1, -8)]}


def step(body, gait, u):
    """A foot at share u of its cycle, which starts when it lands: along the ground, ankle height, pitch."""
    speed, period, contact, middle, *_, high = GAITS[gait]
    stride = speed*period/body.scale
    pitch = D(curve(u, ROLL[gait])[0])
    half = stride*contact/2
    if u <= contact:
        z, lift = middle + half - stride*u, 0.
    else:
        v = (u - contact)/(1 - contact)
        z = middle - half - stride*(u - contact) + stride*v*v*(3 - 2*v)
        lift = high*math.sin(math.pi*v)**2
    y, z = planted(z, pitch)
    return z, y + lift, pitch


def stride(body, gait, t, misses):
    speed, period, contact, middle, low, rise, _ = GAITS[gait]
    run = gait == "Run"
    u = t/period
    turn = math.cos(2*math.pi*u)                     # 1 with the left foot landing in front
    over = math.sin(2*math.pi*(u - contact/2 + .25))  # 1 with the weight over the left foot
    # A walk is highest over the standing leg, and a run in the air between two steps.
    top = math.cos(4*math.pi*(u - contact/2 - middle*body.scale/(speed*period)))*(-1 if run else 1)
    feet = {}
    for side, sign, share in (("L", 1, u % 1), ("R", -1, (u + .5) % 1)):
        z, y, pitch = step(body, gait, share)
        feet[side] = ((sign*(.045 if run else .070), y, z), D(sign*(3 if run else 6)), pitch, share <= contact)
    arms = {}
    for side, sign in (("L", 1), ("R", -1)):
        ahead = -sign*math.cos(2*math.pi*(u - .03))  # 1 with this arm in front, opposite its leg
        if run:
            shoulder = Ry(D(-sign*8)) @ Rz(D(sign*9)) @ Rx(D(8 - 34*ahead))
            arms[side] = shoulder, Rx(D(-84 - 14*ahead)), Rx(D(-6))
        else:
            shoulder = Rz(D(sign*(8 if body is MAN else 9))) @ Rx(D(1 - 19*ahead))
            arms[side] = shoulder, Rz(D(-sign*3)) @ Rx(D(-17 - 11*ahead)), Rx(D(-4)) @ Rz(D(-sign*3))
    yaw, roll, lean = (7, 3, 9) if run else (5, 2.6*body.sway, 1.5)
    hips = Ry(D(-yaw*turn)) @ Rz(D(roll*over)) @ Rx(D(lean/2))
    spine = Rz(D(-.8*roll*over)) @ Ry(D(yaw*turn)) @ Rx(D(lean/2))
    chest = Ry(D(.9*yaw*turn)) @ Rz(D(-.2*roll*over))
    return pose(body, low + rise*(top + 1)/2, .016*body.sway**.5*over, hips, spine, chest, Rx(D(-.4*lean)), Ry(D(-.9*yaw*turn)) @ Rx(D(-.5*lean)),
                arms, feet, misses)


IDLE_SECONDS = 8.


def idle(body, t, misses):
    """Stands on the left leg, looks to one side, shifts to the right leg and looks to the other."""
    lean, look, nod = curve(t, [(0, 1, 0, 0), (1.0, 1, 0, 0), (1.7, .94, 32, 1), (3.0, 1, 34, 2), (3.9, 0, 6, 5), (4.6, -1, 0, 1), (5.3, -.94, -24, 0),
                                (6.5, -1, -27, 0), (7.3, 0, -5, 4), (8, 1, 0, 0)])
    breath = math.sin(2*math.pi*t/4)
    hips = Ry(D(-3*lean)) @ Rz(D(3.2*body.sway**.6*lean))
    feet = {"L": ((.098, .09, .012), D(9), 0., True), "R": ((-.098, .09, -.012), D(-9), 0., True)}
    arms = {}
    for side, sign in (("L", 1), ("R", -1)):
        shoulder = Rz(D(sign*(7 + .5*breath) - 1.5*lean)) @ Rx(D(1 + 2*sign*lean))
        arms[side] = shoulder, Rz(D(-sign*3)) @ Rx(D(-14 - 2*breath)), Rx(D(-5))
    return pose(body, -.022 - .004*abs(lean), .034*lean, hips, Rz(D(-3.6*body.sway**.6*lean)) @ Rx(D(.8*breath)), Ry(D(.12*look)) @ Rx(D(-.6*breath)),
                Ry(D(.35*look)), Ry(D(.53*look)) @ Rx(D(nod)), arms, feet, misses)


CLIPS = [("Idle", idle, IDLE_SECONDS, 15), ("Walk", lambda b, t, m: stride(b, "Walk", t, m), GAITS["Walk"][1], 60),
         ("Run", lambda b, t, m: stride(b, "Run", t, m), GAITS["Run"][1], 60)]


def sample(body):
    """Every clip loops, so the last key is the first."""
    clips, misses = [], {}
    for name, fn, length, rate in CLIPS:
        steps, short = round(length*rate), []
        keys = [(length*n/steps, fn(body, length*(n % steps)/steps, short)) for n in range(steps + 1)]
        clips.append((name, 0., length, keys))
        misses[name] = max(short)*body.scale
    return clips, misses


# ---------------------------------------------------------------- checks, on the files as written
SHOT_BOX = .35          # half the width of the block that a soldier is hit in
MOST_TRIANGLES = 3000


def check(name, mesh, misses):
    """Returns one line for each thing that is off."""
    wrong = []
    triangles = sum(row[4] for row in mesh["submeshes"])
    if triangles > MOST_TRIANGLES or len(mesh["submeshes"]) > 6:
        wrong.append(f"{triangles} triangles, {len(mesh['submeshes'])} materials")
    for clip, short in misses.items():
        if short > .004:
            wrong.append(f"{clip}: a foot ends {short:.3f} m short")
    bones = mesh["skin"][0]["i"][:, 0]
    whole = mesh["skin"][0]["w"][:, 0] > .99
    for clip in mesh["clips"]:
        times = np.unique(clip["keys"]["t"])
        points = np.array([skinned(mesh, pose_globals(mesh, clip["name"], n))[0] for n in range(len(times))])
        if points[..., 1].min() < -.004:
            wrong.append(f"{clip['name']}: {-points[..., 1].min():.3f} m below the ground")
        if np.abs(points[..., 0]).max() > SHOT_BOX + .02:
            wrong.append(f"{clip['name']}: {np.abs(points[..., 0]).max():.3f} m to the side")
        if np.abs(points[0] - points[-1]).max() > 1e-5:
            wrong.append(f"{clip['name']}: does not close")
        if clip["name"] not in GAITS:
            continue
        speed, _, contact, *_ = GAITS[clip["name"]]
        steps = len(times) - 1
        for foot, late in (("L_Foot", 0.), ("R_Foot", .5)):
            sole = points[:, (bones == B[foot]) & whole]
            slip = 0.
            for n in range(steps):
                if (n/steps + late) % 1 + 1/steps > contact:
                    continue                          # in the air
                corner = sole[n, :, 1].argmin()       # the one that carries the weight has to stay where it is
                moved = (sole[n+1, corner] - sole[n, corner])/(times[n+1] - times[n]) + [0, 0, speed]
                slip = max(slip, np.abs(moved[[0, 2]]).max())
            if slip > .09:
                wrong.append(f"{clip['name']}: {foot} slips by {slip:.2f} m/s")
    return wrong


# ---------------------------------------------------------------- output
def picture(mesh, clip, key, yaw, pitch=7, size=(300, 440), scale=215, center=(0, .91, 0), colors=None):
    points, normals = skinned(mesh, pose_globals(mesh, clip, key))
    groups, looks = [], []
    for mat, _, _, start, count in mesh["submeshes"]:
        index = mesh["ibs"][0][start:start + 3*count].reshape(-1, 3).astype(int)
        groups.append((points[index], unit(normals)[index]))
        look = dict(mesh["materials"][mat])
        # The preview lights in linear light, as the game does with the colors of the file.
        color = np.array((colors or {}).get(look["name"], look["diffuse"][:3]))
        look["diffuse"] = np.array([*color**2.2, 1])
        look["specular"] = np.array([*look["specular"][:3]**2.2, 1])
        looks.append(look)
    return studio(groups, looks, yaw, pitch, *size, scale, center)


# Colors to give the materials by name. The first row of clothes is the outfit's own.
CLOTHES = [None, (STONE, INK, UMBER), (CLAY, CHALK, INK), (INK, STONE, ASH), (CHALK, CLAY, DUSK), (DUSK, SAND, ASH), (SAND, UMBER, INK)]


def colors_of(clothes, skin, hair):
    worn = dict(zip((CLOTH, SECOND, TROUSERS), CLOTHES[clothes])) if clothes else {}
    return worn | {SKIN: SKINS[skin], HAIR: HAIRS[hair]}


def preview(models, soldier, path):
    names = list(models)

    def row(title, clip, key, yaw, **view):
        return [(title(name), picture(models[name], clip, key, yaw, **view)) for name in names]
    man, woman = models["CitizenManCoat"], models["CitizenWomanDress"]
    rows = [row(lambda name: name.removeprefix("Citizen").upper(), "Idle", 0, -24), row(lambda name: "BACK", "Idle", 0, 156)]
    for clip, keys in (("Walk", 60), ("Run", 39)):
        rows.append([(f"{clip.upper()}   /   {k*keys//4/60:.2f} S", picture(mesh, clip, k*keys//4, 74)) for mesh in (man, woman) for k in range(4)])
    rows.append([(f"COLORS {n+1}", picture(models[names[(3*n) % 8]], "Walk", 9*n, -30, colors=colors_of(1 + n % 6, (n+1) % 4, (3*n+2) % 4))) for n in range(8)])
    scale = [("SOLDIER, FOR SCALE", soldier)] + [(name.removeprefix("Citizen").upper(), models[name]) for name in names[:1] + names[4:5]]
    faces = [(name.removeprefix("Citizen").upper(), picture(models[name], "Idle", 0, -28, 4, scale=900, center=(0, 1.62 if n < 2 else 1.53, 0)))
             for n, name in enumerate(names) if n in (1, 3, 5, 6, 7)]
    rows.append([(title, picture(mesh, "Idle", 0, 0)) for title, mesh in scale] + faces)
    sheet(rows, path)


if __name__ == "__main__":
    out = Path(sys.argv[1] if len(sys.argv) > 1 else "out")
    out.mkdir(parents=True, exist_ok=True)
    clips = {body: sample(body) for body in (MAN, WOMAN)}
    models = {}
    for name, (body, *_) in OUTFITS.items():
        mesh = build(name)
        bind = [TR(place*body.scale) for place in body.place]
        skeleton = [(NAMES[i], PARENT[i], TR(-body.place[i]*body.scale), bind[i], TR(body.offset[i]*body.scale)) for i in range(18)]
        moves, misses = clips[body]
        size = write_cmo(out/f"{name}.cmo", mesh, skeleton, moves)
        models[name] = read_cmo(out/f"{name}.cmo")[0]
        print(f"{name}.cmo: {size} bytes, {len(mesh.pos)} vertices, {len(mesh.idx)//3} triangles, {mesh.pos[:, 1].max():.2f} m tall")
        for line in check(name, models[name], misses) or ["  everything is as the brief asks"]:
            print("  " + line.strip())
    preview(models, read_cmo(Path(__file__).parent.parent/"soldier.cmo")[0], out/"preview.png")
