"""Deletes the per-mesh duplicate materials left by the FBX importer once build_materials.py has re-pointed every mesh
slot to the /Game/Materials library. Only unreferenced assets are deleted. Run in a fresh full-editor session:

  UnrealEditor-Cmd.exe HoloSphereVirtual.uproject -ExecutePythonScript="Tools/Unreal/cleanup_materials.py" -nullrhi -unattended
"""
import json
import os
import traceback

import unreal

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
REPORT = {"deleted": [], "kept_referenced": [], "errors": []}

try:
    for folder in ("/Game/OpticalComponents", "/Game/Environments"):
        for object_path in unreal.EditorAssetLibrary.list_assets(folder, recursive=True, include_folder=False):
            path = object_path.split(".")[0]
            if not path.rsplit("/", 1)[-1].startswith("M_HV_"):
                continue
            if not isinstance(unreal.load_asset(path), unreal.MaterialInterface):
                continue
            refs = unreal.EditorAssetLibrary.find_package_referencers_for_asset(path, False)
            if refs:
                REPORT["kept_referenced"].append({"asset": path, "referencers": [str(r) for r in refs]})
            elif unreal.EditorAssetLibrary.delete_asset(path):
                REPORT["deleted"].append(path)
except Exception:
    REPORT["errors"].append(traceback.format_exc())
out = os.path.join(ROOT, "Saved", "HoloSphere", "cleanup_materials_report.json")
with open(out, "w", encoding="utf-8") as f:
    json.dump(REPORT, f, indent=2)
unreal.SystemLibrary.quit_editor()
