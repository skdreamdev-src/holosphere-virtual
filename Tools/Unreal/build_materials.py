"""Builds the HOLOSPHERE material library and assigns it to every imported mesh (full editor session):

  UnrealEditor-Cmd.exe HoloSphereVirtual.uproject -ExecutePythonScript="Tools/Unreal/build_materials.py" -nullrhi -unattended

* /Game/Materials/M_HV_Master_Opaque   BaseColor, Metallic, Roughness, EmissiveColor x EmissiveStrength
* /Game/Materials/M_HV_Master_Glass    translucent: the same parameters + Opacity, plus an optional Fresnel rim
                                       (RimOpacity, RimGlow; 0 by default) and per-pixel surface lighting
* /Game/Materials/MI_HV_<Name>         one instance per Blender material (values parsed from Tools/Blender/hv_lib.py
                                       PALETTE, the single source of truth)
Mesh material slots named M_HV_<Name> are re-pointed to MI_HV_<Name>; the per-mesh duplicate materials created by
the FBX importer are deleted once unreferenced. Report: Saved/HoloSphere/materials_report.json.
"""
import ast
import json
import os
import traceback

import unreal

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
REPORT = {"materials": [], "slots_assigned": 0, "duplicates_deleted": 0, "errors": []}
GLASS = {"M_HV_CoatedGlass": 0.18, "M_HV_SplitterCoating": 0.45, "M_HV_HoloVolume": 0.08, "M_HV_ChamberGlass": 0.04}
# Fresnel rim for glass that must read as a shape while staying clear in the middle: (RimOpacity, RimGlow, rim colour)
RIM = {"M_HV_ChamberGlass": (0.22, 0.5, "#7FD8F0")}
mel = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()


def palette():
    """Parses PALETTE = {name: dict(...)} from hv_lib.py without importing bpy."""
    with open(os.path.join(ROOT, "Tools", "Blender", "hv_lib.py"), "r", encoding="utf-8") as f:
        tree = ast.parse(f.read())
    for node in tree.body:
        targets = node.targets if isinstance(node, ast.Assign) else ([node.target] if isinstance(node, ast.AnnAssign) else [])
        if any(getattr(t, "id", None) == "MATERIALS" for t in targets) and isinstance(node.value, ast.Dict):
            out = {}
            for k, v in zip(node.value.keys, node.value.values):
                if isinstance(v, ast.Call):  # entries are dict(...) calls; ignore anything else
                    out[ast.literal_eval(k)] = {kw.arg: ast.literal_eval(kw.value) for kw in v.keywords}
            return out
    raise RuntimeError("PALETTE not found in hv_lib.py")


def srgb_to_linear(hex_color):
    h = hex_color.lstrip("#")
    c = [int(h[i:i + 2], 16) / 255.0 for i in (0, 2, 4)]
    return [x / 12.92 if x <= 0.04045 else ((x + 0.055) / 1.055) ** 2.4 for x in c]


def master(name, translucent):
    path = "/Game/Materials/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    m = tools.create_asset(name, "/Game/Materials", unreal.Material, unreal.MaterialFactoryNew())
    if translucent:
        m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
        m.set_editor_property("two_sided", True)
        try:  # specular highlights on glass ("Surface ForwardShading")
            m.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
        except Exception as e:  # noqa: BLE001 - optional quality setting
            REPORT["errors"].append("translucency lighting mode not set: %s" % e)
    def vec(param, x, y, default):
        e = mel.create_material_expression(m, unreal.MaterialExpressionVectorParameter, x, y)
        e.set_editor_property("parameter_name", param)
        e.set_editor_property("default_value", unreal.LinearColor(*default))
        return e
    def scalar(param, x, y, default):
        e = mel.create_material_expression(m, unreal.MaterialExpressionScalarParameter, x, y)
        e.set_editor_property("parameter_name", param)
        e.set_editor_property("default_value", default)
        return e
    base = vec("BaseColor", -600, -200, (0.5, 0.5, 0.5, 1.0))
    mel.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(scalar("Metallic", -600, 0, 0.0), "", unreal.MaterialProperty.MP_METALLIC)
    mel.connect_material_property(scalar("Roughness", -600, 100, 0.5), "", unreal.MaterialProperty.MP_ROUGHNESS)
    emissive = vec("EmissiveColor", -800, 250, (0.0, 0.0, 0.0, 1.0))
    strength = scalar("EmissiveStrength", -800, 400, 0.0)
    mul = mel.create_material_expression(m, unreal.MaterialExpressionMultiply, -500, 300)
    mel.connect_material_expressions(emissive, "", mul, "A")
    if translucent:
        # Emissive = EmissiveColor * (EmissiveStrength + Fresnel * RimGlow); Opacity = Opacity + Fresnel * RimOpacity
        fres = mel.create_material_expression(m, unreal.MaterialExpressionFresnel, -1100, 600)
        fres.set_editor_property("exponent", 3.0)
        fres.set_editor_property("base_reflect_fraction", 0.0)
        glow = mel.create_material_expression(m, unreal.MaterialExpressionMultiply, -800, 520)
        mel.connect_material_expressions(fres, "", glow, "A")
        mel.connect_material_expressions(scalar("RimGlow", -1100, 520, 0.0), "", glow, "B")
        s_add = mel.create_material_expression(m, unreal.MaterialExpressionAdd, -650, 420)
        mel.connect_material_expressions(strength, "", s_add, "A")
        mel.connect_material_expressions(glow, "", s_add, "B")
        mel.connect_material_expressions(s_add, "", mul, "B")
        rim = mel.create_material_expression(m, unreal.MaterialExpressionMultiply, -800, 700)
        mel.connect_material_expressions(fres, "", rim, "A")
        mel.connect_material_expressions(scalar("RimOpacity", -1100, 760, 0.0), "", rim, "B")
        o_add = mel.create_material_expression(m, unreal.MaterialExpressionAdd, -500, 650)
        mel.connect_material_expressions(scalar("Opacity", -800, 600, 0.2), "", o_add, "A")
        mel.connect_material_expressions(rim, "", o_add, "B")
        mel.connect_material_property(o_add, "", unreal.MaterialProperty.MP_OPACITY)
    else:
        mel.connect_material_expressions(strength, "", mul, "B")
    mel.connect_material_property(mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(m)
    unreal.EditorAssetLibrary.save_loaded_asset(m)
    return m


def instance(name, parent, values):
    mi_name = "MI_" + name[2:]  # M_HV_X -> MI_HV_X
    path = "/Game/Materials/" + mi_name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    mi = tools.create_asset(mi_name, "/Game/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, parent)
    r, g, b = srgb_to_linear(values.get("color", "#808080"))
    mel.set_material_instance_vector_parameter_value(mi, "BaseColor", unreal.LinearColor(r, g, b, 1.0))
    mel.set_material_instance_scalar_parameter_value(mi, "Metallic", float(values.get("metallic", 0.0)))
    mel.set_material_instance_scalar_parameter_value(mi, "Roughness", float(values.get("roughness", 0.5)))
    if "emission" in values:
        er, eg, eb = srgb_to_linear(values["emission"])
        mel.set_material_instance_vector_parameter_value(mi, "EmissiveColor", unreal.LinearColor(er, eg, eb, 1.0))
        mel.set_material_instance_scalar_parameter_value(mi, "EmissiveStrength", float(values.get("strength", 1.0)))
    if name in GLASS:
        mel.set_material_instance_scalar_parameter_value(mi, "Opacity", GLASS[name])
    if name in RIM:
        rim_opacity, rim_glow, rim_color = RIM[name]
        mel.set_material_instance_scalar_parameter_value(mi, "RimOpacity", rim_opacity)
        mel.set_material_instance_scalar_parameter_value(mi, "RimGlow", rim_glow)
        if "emission" not in values:
            cr, cg, cb = srgb_to_linear(rim_color)
            mel.set_material_instance_vector_parameter_value(mi, "EmissiveColor", unreal.LinearColor(cr, cg, cb, 1.0))
    unreal.EditorAssetLibrary.save_loaded_asset(mi)
    REPORT["materials"].append({"name": mi_name, "parent": parent.get_name()})
    return mi


def main():
    pal = palette()
    opaque = master("M_HV_Master_Opaque", False)
    glass = master("M_HV_Master_Glass", True)
    instances = {name: instance(name, glass if name in GLASS else opaque, values) for name, values in pal.items()}
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    duplicates = set()
    for folder in ("/Game/OpticalComponents", "/Game/Environments"):
        for data in registry.get_assets_by_path(folder, recursive=True):
            obj_path = str(data.package_name)
            asset = unreal.load_asset(obj_path)
            if isinstance(asset, unreal.StaticMesh):
                for i, slot in enumerate(asset.get_editor_property("static_materials")):
                    slot_name = str(slot.get_editor_property("material_slot_name"))
                    key = slot_name if slot_name in instances else None
                    if key is None:
                        current = slot.get_editor_property("material_interface")
                        key = current.get_name() if current and current.get_name() in instances else None
                    if key is None:
                        REPORT["errors"].append("%s slot %d (%s): no library material" % (asset.get_name(), i, slot_name))
                        continue
                    asset.set_material(i, instances[key])
                    REPORT["slots_assigned"] += 1
                unreal.EditorAssetLibrary.save_loaded_asset(asset)
            elif isinstance(asset, unreal.Material) and asset.get_name().startswith("M_HV_"):
                duplicates.add(obj_path)
    for path in sorted(duplicates):
        if not registry.get_referencers(path, unreal.AssetRegistryDependencyOptions()):
            if unreal.EditorAssetLibrary.delete_asset(path):
                REPORT["duplicates_deleted"] += 1


try:
    main()
except Exception:
    REPORT["errors"].append(traceback.format_exc())
out = os.path.join(ROOT, "Saved", "HoloSphere", "materials_report.json")
os.makedirs(os.path.dirname(out), exist_ok=True)
with open(out, "w", encoding="utf-8") as f:
    json.dump(REPORT, f, indent=2)
unreal.SystemLibrary.quit_editor()
