"""Model-import fixtures: one asymmetric test part exported with several real exporter settings.

Run headless (from the repository root):
  "C:\\Program Files\\Blender Foundation\\Blender 5.3\\blender.exe" -b --factory-startup -P Tools/Blender/make_import_fixtures.py

Writes Tests/Fixtures/Models/*. The part is built in Blender's Z-up metre frame with the component convention
(+X optical axis, origin at the mount base), under a parent empty and with object-level scale/rotation, so a reader
only gets the expected bounds if it applies the hierarchy, the unit and the axis system correctly:
  X [0, 0.040], Y [-0.010, 0.015], Z [0, 0.020] metres, 36 triangles (three boxes).
Original work of the project (Project-Original); see expected.json.
"""
import json
import math
import os

import bpy

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(ROOT, "Tests", "Fixtures", "Models")


def box(verts, faces, x0, x1, y0, y1, z0, z1):
    b = len(verts)
    for z in (z0, z1):
        for (x, y) in ((x0, y0), (x1, y0), (x1, y1), (x0, y1)):
            verts.append((x, y, z))
    faces += [(b + 0, b + 3, b + 2, b + 1), (b + 4, b + 5, b + 6, b + 7), (b + 0, b + 1, b + 5, b + 4),
              (b + 1, b + 2, b + 6, b + 5), (b + 2, b + 3, b + 7, b + 6), (b + 3, b + 0, b + 4, b + 7)]


def build():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 1.0
    verts, faces = [], []
    # Target frame, metres: base plate, upright at -X... built at 2x scale and rotated -90 deg about Z in mesh data;
    # the object then carries scale 0.5 and rotation +90 deg about Z, and a parent empty carries the translation.
    parts = [(0.000, 0.040, -0.010, 0.015, 0.000, 0.004),   # base plate
             (0.000, 0.004, -0.010, 0.015, 0.004, 0.020),   # upright
             (0.030, 0.034, 0.006, 0.010, 0.004, 0.008)]    # marker on the +X/+Y side
    off = (0.10, -0.05, 0.02)  # undone by the parent empty
    for (x0, x1, y0, y1, z0, z1) in parts:
        box(verts, faces, x0 - off[0], x1 - off[0], y0 - off[1], y1 - off[1], z0 - off[2], z1 - off[2])
    # Mesh data: undo the object transform (scale 0.5, rot +90 Z): v_mesh = R(-90) * (v / 0.5)
    c, s = math.cos(-math.pi / 2), math.sin(-math.pi / 2)
    mesh_verts = [((x * c - y * s) * 2.0, (x * s + y * c) * 2.0, z * 2.0) for (x, y, z) in verts]
    me = bpy.data.meshes.new("SM_ImportFixture")
    me.from_pydata(mesh_verts, [], faces)
    me.validate()
    me.update()
    part = bpy.data.objects.new("ImportFixture", me)
    part.scale = (0.5, 0.5, 0.5)
    part.rotation_euler = (0.0, 0.0, math.pi / 2)
    parent = bpy.data.objects.new("FixtureRoot", None)
    parent.location = off
    scene.collection.objects.link(parent)
    scene.collection.objects.link(part)
    part.parent = parent
    bpy.context.view_layer.update()
    for o in (parent, part):
        o.select_set(True)
    bpy.context.view_layer.objects.active = part
    return part


def main():
    os.makedirs(OUT, exist_ok=True)
    part = build()
    world = [part.matrix_world @ v.co for v in part.data.vertices]
    lo = [min(v[i] for v in world) for i in range(3)]
    hi = [max(v[i] for v in world) for i in range(3)]
    files = {}
    p = os.path.join(OUT, "fixture_fbx_default.fbx")
    bpy.ops.export_scene.fbx(filepath=p, use_selection=True, add_leaf_bones=False, bake_anim=False)
    files["fixture_fbx_default.fbx"] = "Blender FBX defaults (forward -Z, up Y, FBX_SCALE_NONE)"
    p = os.path.join(OUT, "fixture_fbx_zup_scale_all.fbx")
    bpy.ops.export_scene.fbx(filepath=p, use_selection=True, add_leaf_bones=False, bake_anim=False,
                             axis_forward="Y", axis_up="Z", apply_scale_options="FBX_SCALE_ALL")
    files["fixture_fbx_zup_scale_all.fbx"] = "FBX, forward Y, up Z, FBX_SCALE_ALL"
    p = os.path.join(OUT, "fixture_fbx_baked.fbx")
    bpy.ops.export_scene.fbx(filepath=p, use_selection=True, add_leaf_bones=False, bake_anim=False,
                             bake_space_transform=True)
    files["fixture_fbx_baked.fbx"] = "FBX, space transform baked into the vertices"
    p = os.path.join(OUT, "fixture.glb")
    bpy.ops.export_scene.gltf(filepath=p, export_format="GLB", use_selection=True, export_yup=True)
    files["fixture.glb"] = "glTF binary, +Y up (Blender default)"
    p = os.path.join(OUT, "fixture_separate.gltf")
    bpy.ops.export_scene.gltf(filepath=p, export_format="GLTF_SEPARATE", use_selection=True, export_yup=True)
    files["fixture_separate.gltf"] = "glTF JSON + external .bin"
    p = os.path.join(OUT, "fixture.obj")
    bpy.ops.wm.obj_export(filepath=p, export_selected_objects=True, forward_axis="Y", up_axis="Z", export_materials=False)
    files["fixture.obj"] = "OBJ, forward Y, up Z (the OBJ import convention)"
    exp = {
        "description": "Expected component-frame bounds (metres) of every fixture; original work of the HOLOSPHERE VIRTUAL project.",
        "licence": "Project-Original",
        "generator": "Tools/Blender/make_import_fixtures.py",
        "blender": bpy.app.version_string,
        "triangles": 36,
        "bounds_min": [round(v, 6) for v in lo],
        "bounds_max": [round(v, 6) for v in hi],
        "files": files,
    }
    with open(os.path.join(OUT, "expected.json"), "w", encoding="utf-8") as f:
        json.dump(exp, f, indent=2)
    print("FIXTURES", json.dumps(exp))


main()
