"""Makes Landscape.blend, the file the sculpting starts from: the sketched ground, the markers, and the buildings on them.

    blender -b --factory-startup --python make_landscape.py -- [path of the new file]

It refuses to replace a file that is there, because that file may hold hours of sculpting.
"""

import math
import sys
from pathlib import Path

import bpy
import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parent / "Landscape" / "tools"))
sys.dont_write_bytecode = True

import landform as land  # noqa: E402
import vectordawn  # noqa: E402


def ground_mesh():
    """One vertex for each height, and the two triangles of a cell split the way the game splits them (ADR-008)."""
    count = land.CELLS + 1
    axis = np.linspace(-land.HALF, land.HALF, count)
    x, y = np.meshgrid(axis, axis)
    points = np.stack([x, y, land.HEIGHTS], axis=-1).reshape(-1, 3)
    corner = (np.arange(land.CELLS)[:, None] * count + np.arange(land.CELLS)).ravel()
    a, b, c, d = corner, corner + 1, corner + count, corner + count + 1
    faces = np.concatenate([np.stack([a, b, d], 1), np.stack([a, d, c], 1)])
    mesh = bpy.data.meshes.new("Ground")
    mesh.vertices.add(len(points))
    mesh.vertices.foreach_set("co", points.astype(np.float32).ravel())
    mesh.loops.add(faces.size)
    mesh.loops.foreach_set("vertex_index", faces.astype(np.int32).ravel())
    mesh.polygons.add(len(faces))
    mesh.polygons.foreach_set("loop_start", np.arange(0, faces.size, 3, dtype=np.int32))
    mesh.update(calc_edges=True)
    mesh.shade_flat()
    return mesh


def marker(name, x, z, radius, turns, target):
    level = float(land.surface(np.array([x]), np.array([z]))[0][0])
    thing = bpy.data.objects.new(name, None)
    thing.empty_display_type = "SINGLE_ARROW" if radius is None else "ARROWS"
    thing.empty_display_size = 8.0
    thing.location = (x, z, level)
    # The front of a marker is its -Y. North is +Y, so a marker without quarter turns stands half a turn round.
    thing.rotation_euler.z = math.pi - turns * math.pi / 2
    thing.show_name = True
    thing.show_in_front = True
    target.objects.link(thing)


def ring(name, x, z, radius, target):
    level = float(land.surface(np.array([x]), np.array([z]))[0][0]) + 0.1
    corners = [(x + radius * math.cos(n * math.tau / 64), z + radius * math.sin(n * math.tau / 64), level) for n in range(64)]
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(corners, [(n, (n + 1) % 64) for n in range(64)], [])
    thing = bpy.data.objects.new(name, mesh)
    thing.hide_select = True
    thing.show_in_front = True
    target.objects.link(thing)


def main():
    words = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    path = Path(words[0]).resolve() if words else HERE.parent / "Landscape" / "Landscape.blend"
    if path.exists():
        raise SystemExit(f"{path} exists and is left alone")
    for thing in list(bpy.data.objects):
        bpy.data.objects.remove(thing, do_unlink=True)
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    vectordawn.make_materials({"Rock": ("#8F8C88", None, 0.05, 10.0)})
    ground = bpy.data.objects.new("Ground", ground_mesh())
    ground.data.materials.append(bpy.data.materials["Rock"])
    ground.lock_location = ground.lock_rotation = ground.lock_scale = (True, True, True)
    ground.use_mesh_mirror_x = False
    scene.collection.objects.link(ground)
    bpy.context.view_layer.objects.active = ground
    ground.select_set(True)

    places, guide = vectordawn.collection("Markers"), vectordawn.collection("Guide")
    vectordawn.collection("Reference")
    hub_x, hub_z, hub_radius = land.HUB
    marker("Hub", hub_x, hub_z, hub_radius, 0, places)
    ring("Guide hub", hub_x, hub_z, hub_radius, guide)
    for number, (x, z, radius) in enumerate(land.PADS, 1):
        marker(f"Pad.{number:03}", x, z, radius, 0, places)
        ring(f"Guide pad {number}", x, z, 22.0, guide)
    for number, (x, z, turns) in enumerate(land.FABRICATORS, 1):
        marker(f"Fabricator.{number:03}", x, z, None, turns, places)
        ring(f"Guide fabricator {number}", x, z, land.FABRICATOR_RADIUS, guide)

    # Sculpting only moves the ground up and down.
    bpy.ops.object.mode_set(mode="SCULPT")
    sculpt = scene.tool_settings.sculpt
    sculpt.lock_x = sculpt.lock_y = True
    ground.data.use_mirror_x = False
    bpy.ops.object.mode_set(mode="OBJECT")
    count, missing = vectordawn.show_buildings()
    print(f"{count} pieces shown, {len(missing)} without a model: {', '.join(missing) or 'none'}")
    for screen in bpy.data.screens:
        for area in screen.areas:
            if area.type == "VIEW_3D":
                area.spaces[0].clip_end = 5000.0
                area.spaces[0].region_3d.view_distance = 600.0
    path.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.wm.save_as_mainfile(filepath=str(path), compress=True)
    print(f"made {path}")


if __name__ == "__main__":
    main()
