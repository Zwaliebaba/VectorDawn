"""The runner: a soldier's print gone wrong. Geometry, clips and checks.

Uses the soldier's conventions and mesh builder (rig.py): right-handed, +Y up, faces +Z, meters. The body is modeled
standing, as the soldier is, and every clip bends it down onto its hands. The bones carry the soldier's names, without
the two hand sockets.

    python runner.py ..     checks the clips and writes runner.cmo and runner_preview.png into the Model directory
"""
import math
import sys
from pathlib import Path

import numpy as np

import rig
from cmo_io import write_cmo
from preview import sheet, studio, unit
from rig import D, I3, TR, B, Rg, Rx, Ry, Rz, curve, nrm

# ---------------------------------------------------------------- skeleton
PLACES = {
    "Root": (0, 0, 0), "Hips": (0, .95, 0), "Spine": (0, 1.10, 0), "Chest": (0, 1.32, 0),
    "Neck": (0, 1.60, 0), "Head": (0, 1.67, 0),
    # The left arm is a third longer than the right.
    "L_UpperArm": (.27, 1.50, 0), "L_LowerArm": (.27, 1.10, 0), "L_Hand": (.27, .727, 0),
    "R_UpperArm": (-.27, 1.50, 0), "R_LowerArm": (-.27, 1.20, 0), "R_Hand": (-.27, .92, 0),
    "L_UpperLeg": (.13, .92, 0), "L_LowerLeg": (.13, .52, 0), "L_Foot": (.13, .10, 0),
    "R_UpperLeg": (-.13, .92, 0), "R_LowerLeg": (-.13, .52, 0), "R_Foot": (-.13, .10, 0),
}
NAMES = [bone[0] for bone in rig.BONES[:18]]
PARENT = rig.PARENT[:18]
PLACE = np.array([PLACES[name] for name in NAMES], float)
BIND = [TR(place) for place in PLACE]
INV_BIND = [TR(-place) for place in PLACE]
OFFSET = [PLACE[i] - (PLACE[PARENT[i]] if PARENT[i] >= 0 else 0) for i in range(18)]
LIMBS = {  # root, middle and end of each limb, with the side its middle joint bends to
    "HL": ("L_UpperArm", "L_LowerArm", "L_Hand", 1), "HR": ("R_UpperArm", "R_LowerArm", "R_Hand", 1),
    "FL": ("L_UpperLeg", "L_LowerLeg", "L_Foot", -1), "FR": ("R_UpperLeg", "R_LowerLeg", "R_Foot", -1),
}

# ---------------------------------------------------------------- geometry
SLAB, LIGHT, DEEP, GLOW = "Slab", "SlabLight", "SlabDeep", "Glow"
MATERIALS = [
    (SLAB, (.290, .333, .376), (0, 0, 0), (.16, .16, .16), 24.0),
    (LIGHT, (.459, .506, .529), (0, 0, 0), (.22, .22, .22), 30.0),
    (DEEP, (.169, .204, .243), (0, 0, 0), (.05, .05, .05), 10.0),
    (GLOW, (.910, .925, .941), (.910, .925, .941), (0, 0, 0), 1.0),  # the misprint's white: no faction's color is in this file
]


def build_runner():
    m = rig.Mesh("Runner", MATERIALS)

    def turned(place, turn, make):
        """Runs make(), which models around the origin, and moves what it made."""
        start = len(m.parts)
        make()
        for pos, normal, tangent, *_ in m.parts[start:]:
            for v in (pos, normal, tangent):
                v[:] = v @ turn.T
            pos += place

    def plate(mat, bone, place, size, turn=I3, bevel=.006):
        turned(place, turn, lambda: m.cbox(mat, bone, (0, 0, 0), size, bevel))

    def blade(mat, bone, place, size, turn=I3, tip=(.12, .30)):
        """A plate that runs out into an edge at its lower end."""
        turned(place, turn, lambda: m.add(mat, bone, (0, -size[1]/2, 0), size, bot=tip))

    # Trunk. Every slab is closed and hangs on one bone, so that the body can come apart along its layers.
    m.loft([Rg(.850, .100, .080, .030, "Hips"), Rg(.900, .165, .110, .042, "Hips"), Rg(.985, .185, .128, .046, "Hips"),
            Rg(1.045, .185, .128, .046, "Hips"), Rg(1.065, .150, .100, .040, "Hips")], [DEEP, SLAB, SLAB, DEEP])
    m.loft([Rg(1.020, .118, .078, .030, "Spine"), Rg(1.330, .118, .078, .030, "Spine")], [DEEP])
    # The waist was printed three times over, each time a little further off.
    for n, (y, dx, dz) in enumerate(((1.092, .012, 0), (1.156, -.014, -.012), (1.220, .020, -.022))):
        m.loft([Rg(y, .138, .094, .036, "Spine", cx=dx, cz=dz), Rg(y+.012, .160, .110, .040, "Spine", cx=dx, cz=dz),
                Rg(y+.036, .160, .110, .040, "Spine", cx=dx, cz=dz), Rg(y+.048, .142, .098, .036, "Spine", cx=dx, cz=dz)],
               [DEEP, (SLAB, LIGHT, SLAB)[n], DEEP])
    m.loft([Rg(1.275, .170, .108, .042, "Chest"), Rg(1.300, .200, .128, .048, "Chest"), Rg(1.360, .218, .140, .050, "Chest"),
            Rg(1.500, .230, .146, .052, "Chest"), Rg(1.560, .212, .132, .050, "Chest"), Rg(1.600, .140, .110, .040, "Chest"),
            Rg(1.620, .100, .090, .030, "Chest")], [DEEP, SLAB, SLAB, SLAB, DEEP, DEEP])
    # The breastplate came out as two halves that do not meet.
    plate(LIGHT, "Chest", (.095, 1.445, .140), (.165, .190, .036), Rz(D(-3)))
    plate(SLAB, "Chest", (-.100, 1.405, .146), (.160, .190, .036), Rz(D(5)))
    # The pack: sunk into the back, upside down and askew. The light that the soldier has twice is left out once.
    askew = Rz(D(172))
    turned((.030, 1.425, -.150), askew, lambda: (
        m.loft([Rg(-.165, .100, .040, .020, "Chest"), Rg(-.115, .150, .066, .030, "Chest"), Rg(.105, .150, .066, .030, "Chest"),
                Rg(.165, .112, .046, .022, "Chest")], [DEEP, SLAB, LIGHT]),
        m.cbox(SLAB, "Chest", (.090, -.010, -.050), (.082, .240, .064), .012),
        m.cbox(DEEP, "Chest", (-.080, .015, -.052), (.090, .200, .050), .012),
        m.cbox(GLOW, "Chest", (.090, .010, -.084), (.018, .105, .006), .002)))
    # Neck and helmet. Where the visor belongs the shell simply closes.
    m.loft([Rg(1.585, .060, .064, .022, "Neck"), Rg(1.735, .060, .064, .022, "Neck")], [DEEP])
    m.loft([Rg(1.585, .134, .104, .044, "Chest"), Rg(1.625, .145, .110, .045, "Chest"), Rg(1.650, .116, .092, .037, "Chest")],
           [DEEP, SLAB])
    m.loft([Rg(1.680, .080, .096, .030, "Head", cz=.008), Rg(1.728, .116, .130, .040, "Head", cz=.012),
            Rg(1.775, .134, .152, .048, "Head", cz=.012), Rg(1.860, .140, .154, .050, "Head", cz=.011),
            Rg(1.875, .150, .164, .046, "Head", cz=.009), Rg(1.915, .140, .145, .045, "Head", cz=.005),
            Rg(1.942, .112, .102, .036, "Head", cz=-.012)], [DEEP, SLAB, SLAB, DEEP, LIGHT, LIGHT])
    # One half of the brow slipped down over the face, and the crest runs off to the side.
    plate(LIGHT, "Head", (.050, 1.842, .158), (.150, .050, .034), Rz(D(-11)))
    plate(DEEP, "Head", (-.055, 1.745, .150), (.110, .055, .034), Rz(D(8)))
    plate(DEEP, "Head", (.030, 1.940, -.015), (.075, .032, .190), Ry(D(13)))
    for x, y, long, slant in ((-.042, 1.822, .115, 9), (.030, 1.788, .140, -7), (-.052, 1.783, .052, 24)):
        plate(GLOW, "Head", (x, y, .168), (long, .0085, .010), Rz(D(slant)), .002)
    plate(SLAB, "Head", (.146, 1.815, -.010), (.036, .165, .125))                       # one ear plate; the other is missing

    for side, sign in (("L", 1), ("R", -1)):
        upper, lower, hand = (side + part for part in ("_UpperArm", "_LowerArm", "_Hand"))
        x, top, elbow, wrist = sign*.27, *(PLACES[bone][1] for bone in (upper, lower, hand))
        # Arm from shoulder to wrist in one skin.
        m.loft([Rg(top+.035, .046, .052, .018, upper, cx=x), Rg(top-.050, .064, .070, .024, upper, cx=x),
                Rg(elbow+.110, .062, .068, .024, upper, cx=x), Rg(elbow+.095, .050, .056, .020, upper, cx=x),
                Rg(elbow+.030, .050, .056, .020, {upper: .8, lower: .2}, cx=x), Rg(elbow, .053, .059, .020, {upper: .5, lower: .5}, cx=x),
                Rg(elbow-.030, .050, .056, .020, {lower: .8, upper: .2}, cx=x), Rg(elbow-.060, .050, .056, .020, lower, cx=x),
                Rg(elbow-.075, .070, .076, .026, lower, cx=x), Rg(wrist+.060, .062, .068, .022, lower, cx=x),
                Rg(wrist+.045, .046, .050, .018, lower, cx=x), Rg(wrist-.020, .044, .048, .018, hand, cx=x)],
               [DEEP, SLAB, DEEP, DEEP, DEEP, DEEP, DEEP, DEEP, SLAB, DEEP, DEEP])
        plate(DEEP, lower, (x, elbow-.005, -.058), (.078, .078, .032))
        # Leg from hip to ankle in one skin, as the soldier's, with heavier thighs.
        upper, lower, foot = (side + part for part in ("_UpperLeg", "_LowerLeg", "_Foot"))
        x = sign*.13
        m.loft([Rg(.965, .064, .070, .024, upper, cx=x), Rg(.880, .088, .100, .032, upper, cx=x),
                Rg(.720, .094, .108, .034, upper, cx=x, cz=.004), Rg(.610, .082, .094, .030, upper, cx=x, cz=.004),
                Rg(.595, .068, .076, .025, upper, cx=x), Rg(.550, .066, .074, .025, {upper: .8, lower: .2}, cx=x),
                Rg(.520, .068, .076, .025, {upper: .5, lower: .5}, cx=x), Rg(.490, .066, .074, .025, {lower: .8, upper: .2}, cx=x),
                Rg(.450, .068, .076, .025, lower, cx=x), Rg(.435, .084, .094, .030, lower, cx=x),
                Rg(.300, .086, .096, .031, lower, cx=x, cz=-.004), Rg(.165, .070, .078, .026, lower, cx=x),
                Rg(.150, .058, .064, .022, lower, cx=x), Rg(.080, .056, .062, .022, foot, cx=x)],
               [DEEP, SLAB, SLAB, DEEP, DEEP, DEEP, DEEP, DEEP, DEEP, SLAB, SLAB, DEEP, DEEP])
        boot = [Rg(.000, .074, .150, .030, foot, cx=x, cz=.040), Rg(.014, .080, .156, .030, foot, cx=x, cz=.040),
                Rg(.075, .078, .146, .038, foot, cx=x, cz=.034), Rg(.112, .072, .094, .030, foot, cx=x), Rg(.150, .064, .074, .025, foot, cx=x)]
        m.loft(boot, [DEEP, SLAB, DEEP, DEEP])
    # Knees: one plate on the left, and on the right the same plate twice.
    plate(LIGHT, "L_LowerLeg", (.13, .500, .096), (.130, .140, .044))
    plate(LIGHT, "R_LowerLeg", (-.13, .505, .096), (.130, .130, .040))
    plate(SLAB, "R_LowerLeg", (-.150, .425, .110), (.130, .130, .040), Rz(D(6)))
    plate(LIGHT, "L_UpperLeg", (.226, .800, .010), (.034, .200, .140), Rz(D(3)))        # a thigh plate, on one leg only

    # Right shoulder: the same plate three times, 6 cm further each time. None is green, because green is the Canon's.
    step = np.array([-.036, .012, -.0465])
    for n, mat in enumerate((SLAB, LIGHT, DEEP)):
        turned(np.array([-.292, 1.500, .012]) + n*step, Rz(D(4*n)), lambda mat=mat: m.loft(
            [Rg(-.085, .078, .092, .030, "R_UpperArm"), Rg(-.065, .090, .105, .034, "R_UpperArm"), Rg(.030, .090, .105, .036, "R_UpperArm"),
             Rg(.070, .055, .066, .022, "R_UpperArm")], [DEEP, mat, mat]))
    m.loft([Rg(1.425, .076, .092, .030, "L_UpperArm", cx=.292), Rg(1.440, .088, .104, .034, "L_UpperArm", cx=.292),
            Rg(1.535, .086, .100, .034, "L_UpperArm", cx=.292), Rg(1.575, .054, .064, .020, "L_UpperArm", cx=.292)], [DEEP, SLAB, SLAB])
    # Right hand: a fist whose fingers never came apart.
    m.loft([Rg(.930, .040, .048, .016, "R_Hand", cx=-.27), Rg(.895, .056, .066, .020, "R_Hand", cx=-.27),
            Rg(.815, .056, .066, .020, "R_Hand", cx=-.27), Rg(.790, .040, .050, .016, "R_Hand", cx=-.27)], [SLAB, SLAB, DEEP])
    # Left forearm: plates laid over each other like shingles, and past the wrist only their edges are left.
    for n, (y, dx, long) in enumerate(((.985, .062, .170), (.900, .070, .190), (.815, .076, .210))):
        blade((SLAB, LIGHT, SLAB)[n], "L_LowerArm", (.27+dx, y+.03, 0), (.030, long, .150), Rz(D(7)), (.20, .55))
    m.loft([Rg(.745, .044, .050, .016, "L_Hand", cx=.27), Rg(.720, .056, .074, .020, "L_Hand", cx=.27),
            Rg(.660, .056, .074, .020, "L_Hand", cx=.27), Rg(.640, .040, .056, .016, "L_Hand", cx=.27)], [DEEP, SLAB, DEEP])
    for n, (dx, dz, long, lean) in enumerate(((-.040, .030, .185, -4), (-.012, .008, .250, -1), (.018, -.014, .215, 3), (.048, -.036, .150, 7))):
        blade((LIGHT, SLAB)[n % 2], "L_Hand", (.27+dx, .690, dz), (.018, long, .118), Rz(D(lean)))
    return m.bake()


MESH = build_runner()
END_POINTS = {}
for _limb, (_, _, _end, _) in LIMBS.items():
    _near = (MESH.bones4[:, 0] == B[_end]) & (MESH.weights4[:, 0] > .99)
    END_POINTS[_limb] = MESH.pos[_near] - PLACE[B[_end]]

# ---------------------------------------------------------------- posing


def bend(limb, start, end, pole):
    """Two-bone reach from start to end. Returns the turns of both bones and what it fell short."""
    first, second, last, side = LIMBS[limb]
    a = np.linalg.norm(OFFSET[B[second]])
    b = np.linalg.norm(OFFSET[B[last]])
    way = end - start
    far = np.linalg.norm(way)
    reach = min(max(far, abs(a-b) + .02), a+b - .002)
    way = way/far
    along = (a*a - b*b + reach*reach)/(2*reach)
    out = math.sqrt(max(a*a - along*along, 0))
    joint = start + along*way + out*nrm(pole - pole @ way*way)
    u, f = nrm(joint - start), nrm(start + reach*way - joint)
    hinge = side*nrm(np.cross(f, u))

    def frame(axis):
        return np.column_stack([hinge, -axis, np.cross(hinge, -axis)])
    return frame(u), frame(f), abs(far - reach)


class Pose:
    """The trunk as turns, hands and feet as places in the world."""

    def __init__(self, hips, turn, spine=I3, chest=I3, neck=I3, head=I3, **limbs):
        self.hips = np.array(hips, float)
        self.turn, self.spine, self.chest, self.neck, self.head = turn, spine, chest, neck, head
        self.limbs = limbs          # limb: (x, height above the ground, z, turn, pole)

    def world(self, misses=None):
        g = [None]*18
        g[0] = np.eye(4)
        g[B["Hips"]] = TR(self.hips, self.turn)
        for bone, turn in (("Spine", self.spine), ("Chest", self.chest), ("Neck", self.neck), ("Head", self.head)):
            g[B[bone]] = g[PARENT[B[bone]]] @ TR(OFFSET[B[bone]], turn)
        for limb, (x, lift, z, turn, pole) in self.limbs.items():
            first, second, last, _ = (B.get(part, part) for part in LIMBS[limb])
            start = (g[PARENT[first]] @ np.append(OFFSET[first], 1))[:3]
            rest = -(END_POINTS[limb] @ turn.T)[:, 1].min()          # so that the lowest corner touches the ground
            end = np.array([x, rest + lift, z])
            upper, lower, miss = bend(limb, start, end, np.array(pole, float))
            g[first] = TR(start, upper)
            g[second] = g[first] @ TR(OFFSET[second])
            g[second][:3, :3] = lower
            g[last] = g[second] @ TR(OFFSET[last])
            g[last][:3, :3] = turn
            if misses is not None:
                misses.append((limb, miss))
        return g


def local(g):
    return [g[i] if PARENT[i] < 0 else np.linalg.inv(g[PARENT[i]]) @ g[i] for i in range(18)]


def skin(g):
    points = np.zeros_like(MESH.pos)
    home = np.c_[MESH.pos, np.ones(len(MESH.pos))]
    palette = np.array([g[i] @ INV_BIND[i] for i in range(18)])
    for bones, weights in zip(MESH.bones4.T, MESH.weights4.T, strict=True):
        points += weights[:, None]*np.einsum("nij,nj->ni", palette[bones], home)[:, :3]
    return points


# ---------------------------------------------------------------- clips
SPEED, STRIDE = 8.5, .4
# On the ground from, for how long, middle of the contact, distance from the middle line, how high it swings
GALLOP = {"FL": (0/60, 5/60, -.20, .16, .09), "FR": (2/60, 5/60, -.19, .15, .08),
          "HR": (12/60, 4/60, .15, .25, .08), "HL": (15/60, 6/60, .17, .29, .05)}
KNEE = {"FL": (.35, .25, 1), "FR": (-.35, .25, 1), "HL": (1, .45, -.35), "HR": (-1, .35, -.45)}


def swing(t, limb):
    """Where a hand or foot is: along the ground, above it, and how far through the air it is, 0 while planted."""
    start, contact, middle, _, lift = GALLOP[limb]
    t = (t - start) % STRIDE
    half = SPEED*contact/2
    if t <= contact + 1e-9:
        return middle + half - SPEED*t, 0., 0.
    air = STRIDE - contact
    u = (t - contact)/air
    # Leaves and lands at the speed of the ground, as the soldier's stride does.
    travel = -half - SPEED*(t - contact) + SPEED*STRIDE*u*u*(3 - 2*u)
    arc = math.sin(math.pi*u)
    return middle + travel, lift*arc*(1 + .25*math.sin(2*math.pi*u)), arc


def run(t):
    wave = 2*math.pi*t/STRIDE
    stretch = math.cos(wave - 2*math.pi*.165/STRIDE)        # 1 with the legs stretched out, -1 with them gathered
    pitch = math.sin(wave - 2*math.pi*.02/STRIDE)           # 1 with the rump up, over the planted feet
    limbs = {}
    for limb, (_, _, _, x, _) in GALLOP.items():
        z, lift, air = swing(t, limb)
        side = 1 if limb[1] == "L" else -1
        if limb[0] == "F":
            turn = Ry(D(4*side)) @ Rx(D(34 + 24*air))
        else:
            turn = Ry(D(5*side)) @ Rx(D((-28 if limb == "HL" else -12) + 58*air))
        limbs[limb] = (side*x, lift, z, turn, KNEE[limb])
    flex = -9*stretch
    return Pose((0, .512 + .018*pitch, -.40 + .015*stretch), Ry(D(2.5*pitch)) @ Rx(D(83 + 5*pitch - flex)),
                Rx(D(6 + flex)), Rx(D(2 + flex)), Rx(D(-34 - 3*pitch)), Rx(D(-37 - 2*pitch - flex)) @ Rz(D(6)), **limbs)


def crouch(sink=0., lean=0., head=0., jerk=0.):
    limbs = {
        "FL": (.23, 0, -.34, Ry(D(14)) @ Rx(D(18)), (.6, .3, 1)), "FR": (-.22, 0, -.48, Ry(D(-10)) @ Rx(D(26)), (-.6, .3, 1)),
        "HL": (.34, 0, .44, Ry(D(8)) @ Rx(D(-32)), (.7, .35, -1)), "HR": (-.27, 0, .22, Rx(D(-6)), (-.8, .2, -1))}
    return Pose((.012*lean, .455 - .02*sink, -.40), Ry(D(-3*lean)) @ Rx(D(78 + 2*sink)), Rx(D(12 - sink)), Rx(D(-2 - sink)) @ Rz(D(4*jerk)),
                Rx(D(-34)), Ry(D(14*head)) @ Rx(D(-34 - 3*sink)) @ Rz(D(6 + 13*jerk)), **limbs)


def idle(t):
    # The same jerk comes twice, half a second apart, exactly alike: a print that sticks.
    jerk = 0.
    for start in (.60, 1.10):
        jerk += curve(min(max(t - start, 0), .30), [(0, 0), (.05, 1), (.10, .55), (.15, .80), (.30, 0)])[0]
    breath = math.sin(math.pi*t)
    return crouch(breath, .4*jerk, math.sin(math.pi*t + 1) - math.sin(1) - .8*jerk, jerk)


def blend(a, b, k):
    """A pose between two others."""
    def turn(p, q):
        r = p.T @ q
        angle = math.acos(min(1., max(-1., (np.trace(r) - 1)/2)))
        if angle < 1e-6:
            return p
        axis = np.array([r[2, 1] - r[1, 2], r[0, 2] - r[2, 0], r[1, 0] - r[0, 1]])/(2*math.sin(angle))
        x, y, z = axis
        cross = np.array([[0, -z, y], [z, 0, -x], [-y, x, 0]])
        return p @ (I3 + math.sin(k*angle)*cross + (1 - math.cos(k*angle))*cross @ cross)

    def mix(p, q):
        return (1-k)*np.array(p, float) + k*np.array(q, float)
    limbs = {}
    for limb in a.limbs:
        p, q = a.limbs[limb], b.limbs[limb]
        limbs[limb] = (*mix(p[:3], q[:3]), turn(p[3], q[3]), mix(p[4], q[4]))
    return Pose(mix(a.hips, b.hips), *(turn(getattr(a, n), getattr(b, n)) for n in ("turn", "spine", "chest", "neck", "head")), **limbs)


HIT = .4


def strike(t):
    rest = crouch()
    # Reared up on its haunches, the long arm back and high.
    up = Pose((.03, .29, -.37), Ry(D(24)) @ Rx(D(66)), Rx(D(4)), Ry(D(10)) @ Rx(D(-2)), Rx(D(-20)), Ry(D(-26)) @ Rx(D(-22)) @ Rz(D(10)),
              FL=(.30, 0, -.20, Ry(D(24)) @ Rx(D(6)), (.8, .4, 1)), FR=(-.26, 0, -.44, Ry(D(-6)) @ Rx(D(14)), (-.8, .4, 1)),
              HL=(.64, .92, -.12, Rz(D(-14)) @ Rx(D(166)), (.9, -.2, -.5)), HR=(-.36, .06, .40, Rx(D(-30)), (-.8, .1, -1)))
    # Down on the long arm with everything it has.
    down = Pose((-.03, .46, -.36), Ry(D(-16)) @ Rx(D(88)), Rx(D(10)), Ry(D(-12)) @ Rx(D(8)), Rx(D(-32)), Ry(D(18)) @ Rx(D(-44)) @ Rz(D(-6)),
                FL=(.24, 0, -.40, Ry(D(14)) @ Rx(D(36)), (.6, .3, 1)), FR=(-.22, 0, -.62, Ry(D(-10)) @ Rx(D(44)), (-.6, .3, 1)),
                HL=(.12, .26, .61, Ry(D(-10)) @ Rx(D(-80)), (.8, .5, -.4)), HR=(-.32, 0, .14, Rx(D(6)), (-.8, .2, -1)))
    if t <= HIT:
        rear, fall = curve(t, [(0, 0, 0), (.20, .88, 0), (.29, 1, 0), (.34, 1, .22), (HIT, 1, 1)])
        return blend(blend(rest, up, rear), down, fall)
    back, = curve(t, [(HIT, 0), (.46, -.04), (.56, .05), (.85, .92), (1., 1)])
    return blend(down, rest, back)


def flinch(t):
    kick, = curve(t, [(0, 0), (.033, 1), (.067, .62), (.10, -.14), (.15, 0)])
    p = run(0)
    p.hips = p.hips + kick*np.array([.05, -.05, -.05])
    p.turn = Ry(D(-9*kick)) @ Rz(D(8*kick)) @ p.turn
    p.spine = p.spine @ Rx(D(12*kick))
    p.chest = p.chest @ Ry(D(12*kick)) @ Rx(D(-10*kick))
    p.neck = p.neck @ Rx(D(16*kick))
    p.head = p.head @ Ry(D(-24*kick)) @ Rz(D(20*kick))
    for limb, (x, lift, z, turn, pole) in p.limbs.items():
        if lift > 0:
            p.limbs[limb] = (x*(1 + .25*kick), lift + .04*kick, z - .08*kick, turn, pole)
    return p


# Pieces that the body comes apart into: where each ends up, how it lies, and when it lets go and comes to rest.
REMAINS = {
    "Hips": ((-.22, -.50), Ry(D(18)) @ Rx(D(88)) @ Ry(D(-68)), .00, .62),
    "Spine": ((-.50, -.16), Ry(D(-24)) @ Rx(D(94)) @ Ry(D(-80)), .05, .66),
    "Chest": ((-.62, .16), Ry(D(-22)) @ Rx(D(94)) @ Ry(D(-24)), .00, .58),
    "Neck": ((-.92, .66), Ry(D(-64)) @ Rx(D(84)) @ Ry(D(-96)), .10, .76),
    "L_UpperArm": ((-.12, .40), Ry(D(48)) @ Rx(D(-88)) @ Ry(D(80)), .04, .82),
    "R_UpperArm": ((-1.10, .16), Ry(D(-150)) @ Rx(D(-92)) @ Ry(D(-70)), .02, .60),
    "L_UpperLeg": ((.10, -.42), Ry(D(20)) @ Rx(D(-86)) @ Ry(D(82)), .06, .74),
    "R_UpperLeg": ((-.60, -.60), Ry(D(-160)) @ Rx(D(-88)) @ Ry(D(-84)), .00, .60),
}
LIMP = {"Head": Rx(D(-14)) @ Rz(D(12)), "L_LowerArm": Rx(D(-24)), "L_Hand": Rx(D(-10)), "R_LowerArm": Rx(D(-52)), "R_Hand": Rx(D(-12)),
        "L_LowerLeg": Rx(D(58)), "L_Foot": Rx(D(22)), "R_LowerLeg": Rx(D(84)), "R_Foot": Rx(D(16))}


def spin(p, q, k):
    a = Pose((0, 0, 0), p)
    b = Pose((0, 0, 0), q)
    return blend(a, b, k).turn


def owner(i):
    while NAMES[i] not in REMAINS and PARENT[i] >= 0:
        i = PARENT[i]
    return i


OWNER = [owner(i) for i in range(18)]


def death(t):
    first = run(0).world()
    joints = local(first)
    g = [np.eye(4)]*18
    for i in range(1, 18):
        name = NAMES[i]
        if name in REMAINS:
            (x, z), turn, start, end = REMAINS[name]
            u = min(1., max(0., (t - start)/(end - start)))
            slide = u*(2 - u)
            place = first[i][:3, 3]*(1 - slide) + np.array([x, 0, z])*slide
            place[1] = first[i][1, 3]*(1 - u*u)
            g[i] = TR(place, spin(first[i][:3, :3], turn, u*u*(3 - 2*u)))
        else:
            k, = curve(min(t, .7), [(0, 0), (.7, 1)])
            joint = joints[i].copy()
            joint[:3, :3] = spin(joint[:3, :3], LIMP[name], k)
            g[i] = g[PARENT[i]] @ joint
    # No piece sinks into the ground, and each jumps once when it has landed.
    points = skin(g)
    for piece in set(OWNER[1:]):
        members = [i for i in range(18) if OWNER[i] == piece]
        low = points[np.isin(MESH.bones4[:, 0], members), 1].min()
        since = min(1., max(0., (t - REMAINS[NAMES[piece]][3])/.14))
        for i in members:
            g[i] = TR((0, max(-low, 0) + .05*math.sin(math.pi*since), 0)) @ g[i]
    return g


CLIPS = [("Idle", idle, 2.0, True), ("Run", run, STRIDE, True), ("Strike", strike, 1.0, False), ("Flinch", flinch, .15, False),
         ("Death", death, 1.0, False)]
RATE = 60


def sample(name):
    fn, length, loops = next(row[1:] for row in CLIPS if row[0] == name)
    steps = round(length*RATE)
    keys, misses = [], []
    for n in range(steps + 1):
        t = 0. if loops and n == steps else length*n/steps
        pose = fn(t)
        keys.append((length*n/steps, pose.world(misses) if isinstance(pose, Pose) else pose))
    return keys, misses


# ---------------------------------------------------------------- checks and output
TRUNK = [B[name] for name in ("Hips", "Spine", "Chest", "Neck", "Head")]
SOLID = np.array([[-.6, -.001, -.6], [.6, .9, .6]])      # the block that shots hit
LIMIT = SOLID + np.array([[-.3, 0, -.3], [.3, .35, .3]])  # hands and feet may leave it by 30 cm, and the raised arm by a little more


def check(clips):
    """Holds the clips against the brief. Returns one line for each thing that is off."""
    wrong = []
    triangles = len(MESH.idx)//3
    if triangles > 5000 or len(MESH.subs) > 6:
        wrong.append(f"{triangles} triangles and {len(MESH.subs)} materials")
    trunk = np.isin(MESH.bones4[:, 0], TRUNK)
    for name, (keys, misses) in clips.items():
        points = np.array([skin(g) for _, g in keys])
        if points[:, :, 1].min() < -.001:
            wrong.append(f"{name} sinks {-points[:, :, 1].min():.3f} m into the ground")
        if name != "Death":
            for what, part, room in (("trunk", points[:, trunk], SOLID), ("hands and feet", points[:, ~trunk], LIMIT)):
                over = max((room[0] - part.min((0, 1))).max(), (part.max((0, 1)) - room[1]).max())
                if over > .005:
                    wrong.append(f"{name}: {what} {over:.3f} m outside their room")
        short = max((miss for _, miss in misses), default=0)
        if short > .03:
            wrong.append(f"{name}: a hand or foot ends {short:.3f} m short")
    run_keys = [g for _, g in clips["Run"][0]]
    steps = len(run_keys) - 1
    for limb, (start, contact, *_) in GALLOP.items():
        bone = B[LIMBS[limb][2]]
        track = np.array([run_keys[(round(start*RATE) + n) % steps][bone][:3, 3] for n in range(round(contact*RATE) + 1)])
        slip = np.abs(np.diff(track, axis=0)*RATE - [0, 0, -SPEED]).max()
        if slip > .01:
            wrong.append(f"Run: {limb} slips by {slip:.2f} m/s")
    for name, (keys, _) in clips.items():
        # A knee or an elbow that flips over goes much faster than anything that runs.
        jump = max(np.linalg.norm(b[i][:3, 3] - a[i][:3, 3]) for (_, a), (_, b) in zip(keys, keys[1:]) for i in range(18))
        if jump*RATE > 24:
            wrong.append(f"{name}: a joint moves at {jump*RATE:.0f} m/s")
    first = np.array(run_keys[0])
    for name, at in (("Run", -1), ("Flinch", 0), ("Flinch", -1), ("Death", 0)):
        if np.abs(np.array(clips[name][0][at][1]) - first).max() > 1e-6:
            wrong.append(f"{name}: key {at} is not the first frame of Run")
    return wrong


def picture(g, yaw, pitch=9, size=(420, 330), scale=205, center=(0, .45, 0)):
    """The preview shows the light in the white that the game gives it, and the colors as the screen does."""
    points = skin(g)
    turns = np.array([bone[:3, :3] for bone in g])
    normals = unit(np.einsum("nij,nj->ni", turns[MESH.bones4[:, 0]], MESH.nor))
    groups, looks = [], []
    for mat, start, count in MESH.subs:
        index = MESH.idx[start:start + 3*count].reshape(-1, 3)
        groups.append((points[index], normals[index]))
        name, diffuse, _, specular, power = MESH.materials[mat]
        looks.append(dict(diffuse=np.array([*np.array(diffuse)**2.2, 1]), specular=np.array([*specular, 1]), power=power,
                          emissive=np.array([.70, .72, .74, 1]) if name == GLOW else np.zeros(4)))
    return studio(groups, looks, yaw, pitch, *size, scale, center)


def preview(clips, path):
    def at(name, key, yaw, **view):
        return picture(clips[name][0][key][1], yaw, **view)
    heap = dict(pitch=26, scale=165, center=(-.4, .25, 0))
    sheet([[("AS PRINTED   /   " + title, picture(BIND, yaw, 7, (420, 520), 252, (0, .98, 0))) for title, yaw in
            (("FRONT", 0), ("THREE-QUARTER", -38), ("SIDE", 90), ("BACK", 152))],
           [(f"RUN   /   {key/RATE:.2f} S", at("Run", key, 90)) for key in (0, 6, 12, 18)],
           [("IDLE", at("Idle", 0, 35)), ("IDLE   /   JERK", at("Idle", 39, 35)), ("RUN   /   FRONT", at("Run", 8, 14)),
            ("RUN   /   BACK", at("Run", 14, 155, pitch=24))],
           [(f"STRIKE   /   {key/RATE:.2f} S", at("Strike", key, 48)) for key in (8, 18, 24, 42)],
           [("FLINCH", at("Flinch", 2, 35)), *((f"DEATH   /   {key/RATE:.2f} S", at("Death", key, 25, **heap)) for key in (14, 28, 60))]], path)


if __name__ == "__main__":
    out = Path(sys.argv[1] if len(sys.argv) > 1 else "out")
    out.mkdir(parents=True, exist_ok=True)
    made = {name: sample(name) for name, *_ in CLIPS}
    for line in check(made) or ["everything is as the brief asks"]:
        print(line)
    joints = local(BIND)
    skeleton = [(NAMES[i], PARENT[i], INV_BIND[i], BIND[i], joints[i]) for i in range(18)]
    size = write_cmo(out/"runner.cmo", MESH, skeleton,
                     [(name, 0., keys[-1][0], [(t, local(g)) for t, g in keys]) for name, (keys, _) in made.items()])
    preview(made, out/"runner_preview.png")
    print(f"runner.cmo: {size} bytes, {len(MESH.pos)} vertices, {len(MESH.idx)//3} triangles, {len(MESH.subs)} materials")
