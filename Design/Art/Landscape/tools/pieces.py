"""What is modeled for the first outing, in numbers: sizes, layouts, budgets and materials (Design/Art/ArtBrief.md).

This is the one place a size is written down for the tools. The plans, the landscape sketch, and the guides and checks in
Blender all read it. After a change here run kits.py, press "Set up piece" again in Blender, and correct the brief.

It needs nothing but Python, because Blender loads it too. Lengths are meters: width, depth, height.
"""

PIECES = {
    "LowWall": (6.0, 1.2, 1.2), "HighBlock": (4.0, 4.0, 2.6), "GuardHut": (6.0, 4.0, 4.0), "LightTower": (4.0, 4.0, 22.0),
    "RelayHouse": (8.0, 8.0, 6.0), "DepotHall": (14.0, 6.0, 4.5), "Fabricator": (8.0, 6.0, 5.0),
    "PrintHall": (26.0, 16.0, 34.0), "Workshop": (20.0, 8.0, 5.0), "Pylon": (3.0, 3.0, 9.0), "Terminal": (1.2, 0.8, 2.1),
    "Generator": (3.2, 3.2, 5.6), "JumpGate": (10.0, 3.0, 8.0),
}

# What stops people and shots, where that is not one block of the piece's size: width, depth, from, to, middle X, middle Y.
# A part that starts above the ground may lean, and its size is the one halfway up. The style guide keeps the bottom 2.5 m upright.
SOLIDS = {
    "GuardHut": [(6.0, 4.0, 0.0, 2.5, 0, 0), (5.7, 3.7, 2.5, 4.0, 0, 0)],
    "LightTower": [(4.0, 4.0, 0.0, 2.5, 0, 0), (3.0, 3.0, 2.5, 9.0, 0, 0), (2.1, 2.1, 9.0, 17.0, 0, 0), (4.6, 4.6, 17.0, 20.4, 0, 0)],
    "RelayHouse": [(8.0, 8.0, 0.0, 2.5, 0, 0), (7.4, 7.4, 2.5, 6.0, 0, 0)],
    "DepotHall": [(14.0, 6.0, 0.0, 2.5, 0, 0), (13.6, 5.6, 2.5, 4.5, 0, 0)],
    "Fabricator": [(8.0, 6.0, 0.0, 2.5, 0, 0), (7.6, 5.6, 2.5, 4.4, 0, 0), (2.0, 5.1, 4.4, 5.0, 2.5, 0)],
    "PrintHall": [(26.0, 16.0, 0.0, 4.0, 0, 0), (18.0, 13.2, 4.0, 13.0, 0, -0.6), (1.2, 1.2, 13.0, 19.0, -6.9, 4.1), (1.2, 1.2, 13.0, 19.0, 6.9, 4.1),
                  (9.5, 9.7, 13.0, 17.0, 0, -0.45), (8.1, 7.2, 17.0, 23.0, 0, 0), (5.6, 5.6, 23.0, 27.0, 0, 0)],
    "Workshop": [(20.0, 8.0, 0.0, 2.5, 0, 0), (19.5, 7.5, 2.5, 5.0, 0, 0), (11.0, 4.2, 5.0, 7.6, -3.5, 0.6),
                 (1.2, 1.2, 5.0, 9.4, 3.9, 0.9), (1.2, 1.2, 5.0, 11.2, 5.9, 0.9), (1.2, 1.2, 5.0, 11.2, 7.9, 0.9)],
    "Pylon": [(3.0, 3.0, 0.0, 2.5, 0, 0), (2.05, 2.05, 2.5, 9.0, 0, 0)],
    # A closed foot, and the claws over it that hold the core.
    "Generator": [(3.2, 3.2, 0.0, 2.5, 0, 0), (2.4, 2.4, 2.5, 5.6, 0, 0)],
    # Two piers with a lintel between them. The way through is 4.4 m wide and 4.4 m high.
    "JumpGate": [(2.8, 3.0, 0.0, 2.5, -3.6, 0), (2.8, 3.0, 0.0, 2.5, 3.6, 0), (4.4, 1.65, 4.4, 6.2, 0, 0),
                 (2.3, 2.25, 2.5, 8.0, -3.35, 0), (2.3, 2.25, 2.5, 8.0, 3.35, 0)],
}

# Pieces that stop nothing: the space they have to stay inside, as lowest and highest corner in Blender's axes.
SPACES = {
    "Case": ((-0.3, -0.125, 0.0), (0.3, 0.125, 0.45)),
    "Lamp": ((-0.35, -0.175, -0.5), (0.35, 0.175, 0.5)),
    "Emblem": ((-0.4, -0.05, 0.0), (0.4, 0.0, 1.1)), "EmblemBroken": ((-0.4, -0.05, 0.0), (0.4, 0.0, 1.1)),
    "JumpField": ((-2.1, -0.8, -2.1), (2.1, 0.8, 2.1)),  # around the middle of the opening, about which it turns
    "GeneratorCore": ((-0.75, -0.75, -1.1), (0.75, 0.75, 1.1)),  # around its own middle, about which it turns
    **{name: ((-0.46, -0.12, 0.0), (0.46, 0.12, 0.75)) for name in ("SignOrders", "SignMarket", "SignWorks")},
    "Plaza": ((-34.0, -34.0, -0.1), (34.0, 34.0, 0.03)),
    "MarksmanRifle": ((-0.12, -0.9, -0.25), (0.12, 0.35, 0.3)),
    "River": ((-257.0, -257.0, -10.0), (257.0, 257.0, 60.0)),
    "FallRock": ((-257.0, -257.0, -10.0), (257.0, 257.0, 60.0)),  # what is solid of it is in the pack (ADR-105)
    "FarLand": ((-6000.0, -6000.0, -60.0), (6000.0, 6000.0, 600.0)), "Capital": ((-330.0, -330.0, -10.0), (330.0, 330.0, 370.0)),
}

# Plants, all in Design/Art/Nature (style guide, section 9). The Canon repeats one tree, the grown ones differ, and the
# misprinted ones are errors.
TREES = ("TreeOrchard", "TreeTallA", "TreeTallB", "TreeTallC", "TreeWideA", "TreeWideB", "TreeWideC",
         "TreeMisprintA", "TreeMisprintB", "TreeMisprintC")
FAR_TREES = ("TreeFarTall", "TreeFarWide")  # for hills that nobody walks on, 250 m away and more
UNDERGROWTH = ("GrassA", "GrassB")
TRUNK = 0.45  # half the width of the block around a trunk; the only thing below the crown, and what will stop shots
CROWN_METERS = 3.0  # nothing but the trunk stands lower
UNDERGROWTH_METERS = 0.3
SPACES |= {name: ((-4.6, -4.6, -0.5), (4.6, 4.6, 15.0)) for name in TREES + FAR_TREES}
SPACES |= {name: ((-0.7, -0.7, -0.1), (0.7, 0.7, UNDERGROWTH_METERS)) for name in UNDERGROWTH}

# The highest point, where something that stops nothing stands on the solid: a dish, a mast, a chimney.
HIGHEST = {"RelayHouse": 13.0, "DepotHall": 4.6, "Fabricator": 7.4, "Workshop": 11.2, "LightTower": 26.0, "PrintHall": 34.0}

TRIANGLES = {
    "LowWall": 300, "HighBlock": 400, "GuardHut": 2000, "LightTower": 1500, "RelayHouse": 4000, "DepotHall": 4000, "Fabricator": 4000,
    "PrintHall": 10000, "Workshop": 4000, "Pylon": 500, "Terminal": 400, "Case": 400, "Lamp": 100, "Plaza": 1500, "MarksmanRifle": 3000,
    "Emblem": 200, "EmblemBroken": 200, "FarLand": 22000, "River": 2000, "FallRock": 6000, "Capital": 6000,
    "JumpGate": 2000, "JumpField": 400, "Generator": 1500, "GeneratorCore": 100, "SignOrders": 400, "SignMarket": 400, "SignWorks": 400,
}

TRIANGLES |= {name: 400 for name in TREES} | {name: 50 for name in FAR_TREES} | {name: 40 for name in UNDERGROWTH}

# How many materials a piece may use, from the style guide: each one is a draw of its own.
MOST_MATERIALS = {
    "LowWall": 3, "HighBlock": 3, "GuardHut": 5, "LightTower": 3, "RelayHouse": 5, "DepotHall": 5, "Fabricator": 5, "PrintHall": 5,
    "Workshop": 5, "Pylon": 3, "Terminal": 3, "Case": 3, "Lamp": 3, "Plaza": 3, "MarksmanRifle": 4, "Emblem": 1, "EmblemBroken": 1, "FarLand": 9, "River": 4, "FallRock": 2, "Capital": 5,
    "JumpGate": 5, "JumpField": 1, "Generator": 4, "GeneratorCore": 1, "SignOrders": 3, "SignMarket": 3, "SignWorks": 3,
}

MOST_MATERIALS |= {name: 4 for name in TREES} | {name: 3 for name in FAR_TREES} | {name: 2 for name in UNDERGROWTH}

# Base color, emission or None, specular, and how tight the highlight is. Colors are sRGB and are the style guide's palette.
MATERIALS = {
    "Slab": ("#4A5560", None, 0.16, 24.0), "SlabLight": ("#758187", None, 0.22, 30.0), "SlabDeep": ("#2B343E", None, 0.05, 10.0),
    "Pavement": ("#3A4759", None, 0.30, 40.0), "Glow": ("#6ED914", "#8CFF1F", 0.0, 1.0), "Lamp": ("#F0B040", "#F0B040", 0.0, 1.0),
    "Screen": ("#2B343E", "#483513", 0.3, 60.0), "Rock": ("#8F8C88", None, 0.05, 10.0), "Sea": ("#3E5568", None, 0.3, 40.0),
    "DarkRock": ("#454A53", None, 0.05, 10.0), "WetRock": ("#31353D", None, 0.3, 40.0),
    "River": ("#4A7488", None, 0.3, 40.0), "RiverLight": ("#8FB0BC", None, 0.3, 40.0),
    "WhiteWater": ("#DDE7EA", None, 0.1, 10.0), "WhiteWaterShade": ("#A9C0CB", None, 0.1, 10.0),
    "Bark": ("#5E5A58", None, 0.05, 10.0), "Leaf": ("#658A80", None, 0.05, 10.0),
    "LeafLight": ("#86A79A", None, 0.05, 10.0), "LeafDeep": ("#4B6E68", None, 0.05, 10.0),
    "Gunmetal": ("#161C27", None, 0.5, 56.0), "Polymer": ("#05070A", None, 0.1, 20.0),
    "Archive": ("#46C8FF", "#46C8FF", 0.0, 1.0), "Lens": ("#AD4706", "#2B0D01", 0.9, 96.0),
}

# A placement is a piece, where its middle stands from the middle of the pad, and how many quarter turns to the right it
# is turned. +X is right and +Z is up the plan, and a piece that is not turned has its front toward +Z.
KITS = {
    "Relay": ([("RelayHouse", 0, 8, 2), ("LightTower", -11, 10, 0), ("GuardHut", 12, 5, 3), ("LowWall", -8, -1, 0),
               ("LowWall", 4, -4, 0), ("LowWall", -3, -12, 1), ("HighBlock", -13, -7, 0), ("LowWall", 11, -8, 1)], (0, 1.5)),
    "Depot": ([("DepotHall", -2, 11, 2), ("LightTower", 11, 9, 0), ("HighBlock", -13, 2, 0), ("HighBlock", -5, -8, 0),
               ("LowWall", 4, 1, 0), ("LowWall", 11, -5, 1), ("LowWall", -5, 0, 1), ("LowWall", 3, -13, 0)], (0, 5.5)),
    "Outpost": ([("LightTower", 0, 0, 0), ("GuardHut", -10, 10, 2), ("GuardHut", 10, -10, 0), ("LowWall", 8, 9, 0),
                 ("LowWall", -8, -9, 0), ("LowWall", 0, 14, 0), ("LowWall", -15, 0, 1), ("LowWall", 15, 1, 1),
                 ("HighBlock", 0, -14, 0)], (-5, 3)),
    # Where misprints come from: an abandoned fabricator and what is left of a site around it. No tower, because nobody holds it.
    "Nest": ([("Fabricator", 0, 6, 2), ("HighBlock", -12, 3, 0), ("HighBlock", 11, 8, 0), ("HighBlock", -3, 14.5, 0),
              ("LowWall", 8, -4, 0), ("LowWall", -7, -6, 1), ("LowWall", 2, -13, 0)], (0, 0)),
}
# A generator and the cover around it, on an island whose gate it feeds. It is placed as a kit is.
GENERATOR = [("Generator", 0, 0, 0), ("LowWall", -6, 1.5, 1), ("LowWall", 6, -1.5, 1), ("HighBlock", 1.5, 6.5, 0)]
HUB = [("PrintHall", 0, -21, 0), ("Workshop", 26, 2, 3), ("Pylon", -9, 27, 0), ("Pylon", 9, 27, 0), ("Terminal", -10, -5, 1),
       ("DepotHall", -27, -5, 1), ("RelayHouse", -19.5, 18.5, 2), ("LightTower", -18, -22, 0),
       ("JumpGate", 14, 2, 1)]
# The lamps of the hub: where each stands and its quarter turns.
HUB_LAMPS = [(-6.5, 6, 0), (6.5, 6, 0), (-6.5, 12, 0), (6.5, 12, 0), (-6.5, 18, 0), (6.5, 18, 0), (-6.5, 24, 0),
             (6.5, 24, 0), (-6, -11, 0), (6, -11, 0), (-22.25, 13.25, 0), (-16.75, 13.25, 0), (-22.5, 3, 1), (-22.5, -13, 1),
             (19.5, 13.5, 1), (19.5, -9.5, 1), (-14, 28.5, 0), (14, 28.5, 0), (20.5, 24, 0), (26, 18, 1), (-30.5, 8, 1),
             (-25.5, -17.5, 1), (27, -15.5, 1), (21.5, -23, 0), (17, -15, 1)]


def solids(name):
    """The blocks of a piece that stop people and shots, or none."""
    if name in SOLIDS:
        return SOLIDS[name]
    if name in PIECES:
        width, depth, height = PIECES[name]
        return [(width, depth, 0.0, height, 0, 0)]
    return []
