"""Headless content import for HOLOSPHERE VIRTUAL (run inside the Unreal Editor's Python commandlet).

Creates the laboratory map asset and imports the original generated content:
  * Art/Audio/<Category>/<ID>.wav       -> /Game/Audio/<Category>/<ID>          (looping flag from the manifest)
  * Art/Models/<ASSET_ID>/*.fbx         -> path from metadata.json "ue_asset_path" (LOD0 + UCX collision)
Writes Saved/HoloSphere/import_report.json. Idempotent: existing assets are re-imported in place.

Usage (see Tools/Unreal/import_content.ps1):
  UnrealEditor-Cmd.exe HoloSphereVirtual.uproject -run=pythonscript -script="Tools/Unreal/import_content.py" -nullrhi -unattended
"""
import glob
import json
import os
import sys
import traceback

import unreal

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
REPORT = {"map": None, "audio": [], "models": [], "errors": []}


def log(msg):
    unreal.log("[holo-import] " + msg)


def ensure_map():
    path = "/Game/Maps/HoloLab"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        REPORT["map"] = {"path": path, "created": False}
        return
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    world = tools.create_asset("HoloLab", "/Game/Maps", unreal.World, unreal.WorldFactory())
    if world is None:
        raise RuntimeError("could not create /Game/Maps/HoloLab")
    unreal.EditorAssetLibrary.save_loaded_asset(world)
    REPORT["map"] = {"path": path, "created": True}
    log("created map " + path)


def import_audio():
    manifest_path = os.path.join(ROOT, "Art", "Audio", "audio_manifest.json")
    loops = set()
    if os.path.exists(manifest_path):
        with open(manifest_path, "r", encoding="utf-8") as f:
            data = json.load(f)
        entries = data.get("assets", data.get("audio", data if isinstance(data, list) else []))
        for e in entries:
            if isinstance(e, dict) and e.get("looping"):
                loops.add(e.get("asset_id"))
    tasks = []
    for wav in sorted(glob.glob(os.path.join(ROOT, "Art", "Audio", "*", "*.wav"))):
        category = os.path.basename(os.path.dirname(wav))
        if category == "Voice":
            continue  # bundled narration is staged as plain WAV files (HoloSphereVirtual.Build.cs), not imported
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", wav)
        task.set_editor_property("destination_path", "/Game/Audio/" + category)
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("save", False)
        tasks.append(task)
    if not tasks:
        REPORT["errors"].append("no WAV files under Art/Audio")
        return
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    for task in tasks:
        paths = list(task.get_editor_property("imported_object_paths"))
        asset_id = os.path.splitext(os.path.basename(task.get_editor_property("filename")))[0]
        if not paths:
            REPORT["errors"].append("audio import failed: " + asset_id)
            continue
        wave = unreal.load_asset(paths[0])
        looping = asset_id in loops
        if isinstance(wave, unreal.SoundWave):
            wave.set_editor_property("looping", looping)
            unreal.EditorAssetLibrary.save_loaded_asset(wave)
        REPORT["audio"].append({"id": asset_id, "path": paths[0], "looping": looping})
    log("imported %d sounds" % len(REPORT["audio"]))


def _fbx_options():
    options = unreal.FbxImportUI()
    options.set_editor_property("import_mesh", True)
    options.set_editor_property("import_as_skeletal", False)
    options.set_editor_property("import_materials", True)
    options.set_editor_property("import_textures", False)
    options.set_editor_property("import_animations", False)
    options.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    smd = options.get_editor_property("static_mesh_import_data")
    smd.set_editor_property("combine_meshes", True)
    smd.set_editor_property("auto_generate_collision", False)
    smd.set_editor_property("import_uniform_scale", 1.0)
    smd.set_editor_property("generate_lightmap_u_vs", True)
    return options


def _import_lods(mesh, fbx_lod0):
    stem = os.path.splitext(fbx_lod0)[0]
    imported = []
    try:
        sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    except Exception:
        sub = None
    for lod in (1, 2):
        path = "%s_LOD%d.fbx" % (stem, lod)
        if not os.path.exists(path) or sub is None:
            continue
        try:
            index = sub.import_lod(mesh, lod, path)
            imported.append(index)
        except Exception as exc:  # report, do not fail the whole import
            REPORT["errors"].append("LOD%d import failed for %s: %s" % (lod, mesh.get_name(), exc))
    return imported


def import_models():
    for meta_path in sorted(glob.glob(os.path.join(ROOT, "Art", "Models", "*", "metadata.json"))):
        folder = os.path.dirname(meta_path)
        with open(meta_path, "r", encoding="utf-8") as f:
            meta = json.load(f)
        ue_path = meta.get("ue_asset_path") or ""
        if not ue_path.startswith("/Game/"):
            REPORT["errors"].append("no ue_asset_path in " + meta_path)
            continue
        dest_dir = ue_path.rsplit("/", 1)[0]
        for fbx in sorted(glob.glob(os.path.join(folder, "*.fbx"))):
            if "_LOD" in os.path.basename(fbx):
                continue
            asset_name = os.path.splitext(os.path.basename(fbx))[0]
            task = unreal.AssetImportTask()
            task.set_editor_property("filename", fbx)
            task.set_editor_property("destination_path", dest_dir)
            task.set_editor_property("destination_name", asset_name)
            task.set_editor_property("automated", True)
            task.set_editor_property("replace_existing", True)
            task.set_editor_property("save", False)
            task.set_editor_property("options", _fbx_options())
            unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
            paths = list(task.get_editor_property("imported_object_paths"))
            mesh = None
            for p in paths:
                obj = unreal.load_asset(p)
                if isinstance(obj, unreal.StaticMesh):
                    mesh = obj
            if mesh is None:
                REPORT["errors"].append("mesh import failed: " + fbx)
                continue
            lods = _import_lods(mesh, fbx)
            bounds = mesh.get_bounding_box()
            size_cm = [round(bounds.max.x - bounds.min.x, 2), round(bounds.max.y - bounds.min.y, 2), round(bounds.max.z - bounds.min.z, 2)]
            body = mesh.get_editor_property("body_setup")
            hulls = 0
            if body is not None:
                try:
                    hulls = len(body.get_editor_property("agg_geom").get_editor_property("convex_elems"))
                except Exception:
                    hulls = -1
            for p in paths:
                unreal.EditorAssetLibrary.save_asset(p, only_if_is_dirty=False)
            unreal.EditorAssetLibrary.save_loaded_asset(mesh)
            REPORT["models"].append({"asset_id": meta.get("asset_id"), "mesh": mesh.get_path_name(), "size_cm_xyz": size_cm,
                                     "bounds_min_cm": [round(bounds.min.x, 2), round(bounds.min.y, 2), round(bounds.min.z, 2)],
                                     "materials": len(mesh.get_editor_property("static_materials")),
                                     "convex_hulls": hulls, "lods_imported": lods, "num_lods": mesh.get_num_lods()})
    log("imported %d meshes" % len(REPORT["models"]))


def main():
    steps = sys.argv[1:] if len(sys.argv) > 1 else ["map", "audio", "models"]
    try:
        if "map" in steps:
            ensure_map()
        if "audio" in steps:
            import_audio()
        if "models" in steps:
            import_models()
    except Exception:
        REPORT["errors"].append(traceback.format_exc())
    out = os.path.join(ROOT, "Saved", "HoloSphere", "import_report.json")
    os.makedirs(os.path.dirname(out), exist_ok=True)
    with open(out, "w", encoding="utf-8") as f:
        json.dump(REPORT, f, indent=2)
    log("report written to " + out)
    if REPORT["errors"]:
        unreal.log_error("[holo-import] errors: %d" % len(REPORT["errors"]))


main()
