"""Mesh finalisation for HOLOSPHERE VIRTUAL (needs a full editor session: editor subsystems are not available in
commandlets). Run after import_content.py:

  UnrealEditor-Cmd.exe HoloSphereVirtual.uproject -ExecutePythonScript="Tools/Unreal/finalize_meshes.py" -nullrhi -unattended

For every mesh imported from Art/Models it imports the authored LOD1/LOD2 FBX files and adds simple box collision
(walkable floor, blocking walls/consoles, traceable instruments). The overhead chamber ring and the transparent
visualisation volume get no collision. Results: Saved/HoloSphere/finalize_report.json.
"""
import glob
import json
import os
import traceback

import unreal

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
NO_COLLISION = ("SM_HV_Chamber_Ring_01", "SM_HV_Chamber_VisVolume_01", "SM_HV_Env_Trim4m_01")
REPORT = {"meshes": [], "errors": []}


def main():
    sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    if sub is None:
        REPORT["errors"].append("StaticMeshEditorSubsystem unavailable: run with -ExecutePythonScript, not -run=pythonscript")
        return
    for meta_path in sorted(glob.glob(os.path.join(ROOT, "Art", "Models", "*", "metadata.json"))):
        folder = os.path.dirname(meta_path)
        with open(meta_path, "r", encoding="utf-8") as f:
            meta = json.load(f)
        dest_dir = (meta.get("ue_asset_path") or "").rsplit("/", 1)[0]
        for fbx in sorted(glob.glob(os.path.join(folder, "*.fbx"))):
            name = os.path.splitext(os.path.basename(fbx))[0]
            if "_LOD" in name:
                continue
            mesh = unreal.load_asset(dest_dir + "/" + name)
            if not isinstance(mesh, unreal.StaticMesh):
                REPORT["errors"].append("missing mesh " + dest_dir + "/" + name)
                continue
            entry = {"mesh": mesh.get_path_name(), "lods": [], "collision": None}
            # Authored LODs (replace any previous custom LODs so the script is idempotent).
            if mesh.get_num_lods() > 1:
                sub.remove_lods(mesh)
            for lod in (1, 2):
                path = os.path.join(folder, "%s_LOD%d.fbx" % (name, lod))
                if os.path.exists(path):
                    entry["lods"].append(sub.import_lod(mesh, lod, path))
            # Simple collision.
            sub.remove_collisions(mesh)
            if name not in NO_COLLISION:
                sub.add_simple_collisions(mesh, unreal.ScriptCollisionShapeType.BOX)
            entry["collision"] = sub.get_simple_collision_count(mesh)
            entry["num_lods"] = mesh.get_num_lods()
            entry["lod_screen_sizes"] = [round(x, 3) for x in sub.get_lod_screen_sizes(mesh)]
            unreal.EditorAssetLibrary.save_loaded_asset(mesh)
            REPORT["meshes"].append(entry)


try:
    main()
except Exception:
    REPORT["errors"].append(traceback.format_exc())
out = os.path.join(ROOT, "Saved", "HoloSphere", "finalize_report.json")
os.makedirs(os.path.dirname(out), exist_ok=True)
with open(out, "w", encoding="utf-8") as f:
    json.dump(REPORT, f, indent=2)
unreal.SystemLibrary.quit_editor()
