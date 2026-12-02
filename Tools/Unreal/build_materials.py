"""Builds the HOLOSPHERE material library and assigns it to every imported mesh (full editor session):

  UnrealEditor-Cmd.exe HoloSphereVirtual.uproject -ExecutePythonScript="Tools/Unreal/build_materials.py" -nullrhi -unattended

* /Game/Materials/M_HV_Master_Opaque   BaseColor, Metallic, Roughness, EmissiveColor x EmissiveStrength
* /Game/Materials/M_HV_Master_Glass    translucent: the same parameters + Opacity, plus an optional Fresnel rim
                                       (RimOpacity, RimGlow; 0 by default) and per-pixel surface lighting
* /Game/Materials/M_HV_Master_Hologram additive, unlit, two-sided glow with a Fresnel rim, scan lines and a faint
                                       flicker (Motion = 0 stops both): the chamber's 3D hologram display (HV_FAUNA_001)
* /Game/Materials/M_HV_Master_Textured opaque + world-aligned (triplanar) mask/normal textures from Art/Textures
                                       (imported to /Game/Textures first); used by the TEXTURED surfaces below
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
REPORT = {"materials": [], "textures": [], "slots_assigned": 0, "duplicates_deleted": 0, "errors": []}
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


def set_usage(m):
    """Explicit usage flags: the laboratory draws floors, walls and ceilings as instanced static meshes and spawns
    procedural meshes for user models. Without the flag a game session falls back to the engine's default material."""
    for usage in ("MATUSAGE_INSTANCED_STATIC_MESHES", "MATUSAGE_STATIC_LIGHTING"):
        try:
            mel.set_material_usage(m, getattr(unreal.MaterialUsage, usage))
        except Exception as e:  # noqa: BLE001 - optional usage on older engines
            REPORT["errors"].append("usage %s on %s: %s" % (usage, m.get_name(), e))
    m.set_editor_property("used_with_instanced_static_meshes", True)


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
    set_usage(m)
    mel.recompile_material(m)
    unreal.EditorAssetLibrary.save_loaded_asset(m)
    return m


# --- textures (Art/Textures, Tools/Textures/generate_textures.py) -------------------------------------------------
# Surfaces that get world-aligned detail: palette material -> texture set and parameters.
#   tile: texture repeat in cm; normal: normal-map strength; rough: roughness variation (+/-);
#   mask/mask_color/mask_rough: feature mask (holes, flecks) amount, colour and roughness; cavity: darkening amount;
#   up_only: features only on upward faces (breadboard holes on the top, not on the slab edges).
TEXTURED = {
    "M_HV_FloorResin": dict(set="ResinFloor", tile=200.0, normal=0.5, rough=0.12, mask=0.55, mask_color="#3A4652", mask_rough=0.40, cavity=1.0),
    "M_HV_WallComposite": dict(set="WallComposite", tile=120.0, normal=0.6, rough=0.10, cavity=1.0),
    "M_HV_GraphiteAnodized": dict(set="BrushedMetal", tile=20.0, normal=0.35, rough=0.08),
    "M_HV_InstrumentGray": dict(set="BrushedMetal", tile=20.0, normal=0.4, rough=0.10),
    "M_HV_MattePolymer": dict(set="Polymer", tile=8.0, normal=0.5, rough=0.08, cavity=1.0),
    "M_HV_Rubber": dict(set="Polymer", tile=5.0, normal=0.6, rough=0.05, cavity=1.0),
    "M_HV_Fabric": dict(set="Fabric", tile=4.0, normal=1.0, rough=0.03, cavity=1.0),
    "M_HV_Breadboard": dict(set="Breadboard", tile=10.0, normal=1.0, rough=0.06, mask=1.0, mask_color="#08090B", mask_rough=0.9, cavity=1.0, up_only=1.0),
}

# Triplanar sampling (whiteout blend for normals, after B. Golus, "Normal Mapping for a Triplanar Shader").
HLSL_PREAMBLE = """
float3 n = normalize(N);
float3 w = pow(abs(n), Sharp);
w /= max(w.x + w.y + w.z, 1e-5);
float3 s = sign(n); s += (s == 0);
float2 uvX = P.zy / Tile; uvX.x *= s.x;
float2 uvY = P.xz / Tile; uvY.x *= s.y;
float2 uvZ = P.xy / Tile; uvZ.x *= -s.z;
float up = lerp(1.0, saturate((n.z - 0.6) / 0.3), UpOnly);
"""
HLSL_MASK = HLSL_PREAMBLE + """
float4 m = Texture2DSample(Tex, TexSampler, uvX) * w.x + Texture2DSample(Tex, TexSampler, uvY) * w.y + Texture2DSample(Tex, TexSampler, uvZ) * w.z;
m.r *= up;
return m;
"""
HLSL_NORMAL = HLSL_PREAMBLE + """
float side = 1.0 - UpOnly;
float3 tX, tY, tZ;
tX.xy = (Texture2DSample(Tex, TexSampler, uvX).xy * 2 - 1) * Strength * side;
tY.xy = (Texture2DSample(Tex, TexSampler, uvY).xy * 2 - 1) * Strength * side;
tZ.xy = (Texture2DSample(Tex, TexSampler, uvZ).xy * 2 - 1) * Strength * lerp(1.0, up, UpOnly);
tX.x *= s.x; tY.x *= s.y; tZ.x *= -s.z;
tX.z = sqrt(saturate(1 - dot(tX.xy, tX.xy)));
tY.z = sqrt(saturate(1 - dot(tY.xy, tY.xy)));
tZ.z = sqrt(saturate(1 - dot(tZ.xy, tZ.xy)));
tX = float3(tX.xy + n.zy, abs(tX.z) * n.x);
tY = float3(tY.xy + n.xz, abs(tY.z) * n.y);
tZ = float3(tZ.xy + n.xy, abs(tZ.z) * n.z);
return normalize(tX.zyx * w.x + tY.xzy * w.y + tZ.xyz * w.z);
"""
HLSL_BASE = """
float3 c = BaseColor * lerp(1.0, M.b, Cavity);
return lerp(c, MaskColor, saturate(M.r * MaskAmount));
"""
HLSL_ROUGH = """
float r = Roughness + (M.g - 0.5) * 2.0 * RoughVar;
return clamp(lerp(r, MaskRoughness, saturate(M.r * MaskAmount)), 0.02, 1.0);
"""
HLSL_METAL = """
return lerp(Metallic, 0.0, saturate(M.r * MaskAmount));
"""


def import_textures():
    """Imports Art/Textures/*.png into /Game/Textures: *_M as linear masks, *_N as normal maps."""
    folder = os.path.join(ROOT, "Art", "Textures")
    tasks = []
    for name in sorted(os.listdir(folder)):
        if not name.endswith(".png"):
            continue
        t = unreal.AssetImportTask()
        t.set_editor_property("filename", os.path.join(folder, name))
        t.set_editor_property("destination_path", "/Game/Textures")
        t.set_editor_property("replace_existing", True)
        t.set_editor_property("automated", True)
        t.set_editor_property("save", False)
        tasks.append(t)
    tools.import_asset_tasks(tasks)
    out = {}
    for t in tasks:
        for path in t.get_editor_property("imported_object_paths"):
            tex = unreal.load_asset(path)
            if not isinstance(tex, unreal.Texture2D):
                continue
            name = tex.get_name()
            if name.endswith("_N"):
                tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
                tex.set_editor_property("srgb", False)
                tex.set_editor_property("flip_green_channel", False)
            else:
                tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
                tex.set_editor_property("srgb", False)
            unreal.EditorAssetLibrary.save_loaded_asset(tex)
            out[name] = tex
    REPORT["textures"] = sorted(out)
    return out


def textured_master(textures):
    """M_HV_Master_Textured: the opaque parameters plus world-aligned (triplanar) mask and normal textures."""
    name = "M_HV_Master_Textured"
    path = "/Game/Materials/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    m = tools.create_asset(name, "/Game/Materials", unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("tangent_space_normal", False)  # the triplanar node outputs a world-space normal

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

    def texparam(param, x, y, tex, sampler):
        e = mel.create_material_expression(m, unreal.MaterialExpressionTextureObjectParameter, x, y)
        e.set_editor_property("parameter_name", param)
        e.set_editor_property("texture", tex)
        e.set_editor_property("sampler_type", sampler)
        return e

    def custom(code, out_type, inputs, x, y):
        c = mel.create_material_expression(m, unreal.MaterialExpressionCustom, x, y)
        c.set_editor_property("code", code)
        c.set_editor_property("output_type", out_type)
        pins = []
        for k, _ in inputs:
            pin = unreal.CustomInput()
            pin.set_editor_property("input_name", k)
            pins.append(pin)
        c.set_editor_property("inputs", pins)
        for k, src in inputs:
            mel.connect_material_expressions(src, "", c, k)
        return c

    pos = mel.create_material_expression(m, unreal.MaterialExpressionWorldPosition, -1600, 0)
    nrm = mel.create_material_expression(m, unreal.MaterialExpressionVertexNormalWS, -1600, 150)
    tile = scalar("TileSizeCm", -1600, 300, 20.0)
    sharp = scalar("Sharpness", -1600, 400, 4.0)
    up = scalar("FeatureUpOnly", -1600, 500, 0.0)
    mask_tex = texparam("MaskTexture", -1600, -300, textures["T_HV_BrushedMetal_M"], unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    norm_tex = texparam("NormalTexture", -1600, 650, textures["T_HV_BrushedMetal_N"], unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    common = [("P", pos), ("N", nrm), ("Tile", tile), ("Sharp", sharp), ("UpOnly", up)]
    mask = custom(HLSL_MASK, unreal.CustomMaterialOutputType.CMOT_FLOAT4, [("Tex", mask_tex)] + common, -1200, -200)
    normal = custom(HLSL_NORMAL, unreal.CustomMaterialOutputType.CMOT_FLOAT3,
                    [("Tex", norm_tex)] + common + [("Strength", scalar("NormalStrength", -1600, 800, 0.5))], -1200, 600)
    mask_amount = scalar("MaskAmount", -900, 200, 0.0)
    base = custom(HLSL_BASE, unreal.CustomMaterialOutputType.CMOT_FLOAT3,
                  [("BaseColor", vec("BaseColor", -900, -400, (0.5, 0.5, 0.5, 1.0))), ("MaskColor", vec("MaskColor", -900, -250, (0.0, 0.0, 0.0, 1.0))),
                   ("M", mask), ("MaskAmount", mask_amount), ("Cavity", scalar("Cavity", -900, -100, 0.0))], -500, -300)
    rough = custom(HLSL_ROUGH, unreal.CustomMaterialOutputType.CMOT_FLOAT1,
                   [("Roughness", scalar("Roughness", -900, 0, 0.5)), ("MaskRoughness", scalar("MaskRoughness", -900, 100, 0.8)),
                    ("M", mask), ("RoughVar", scalar("RoughnessVariation", -900, 300, 0.1)), ("MaskAmount", mask_amount)], -500, 0)
    metal = custom(HLSL_METAL, unreal.CustomMaterialOutputType.CMOT_FLOAT1,
                   [("Metallic", scalar("Metallic", -900, 400, 0.0)), ("M", mask), ("MaskAmount", mask_amount)], -500, 150)
    mel.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(metal, "", unreal.MaterialProperty.MP_METALLIC)
    mel.connect_material_property(normal, "", unreal.MaterialProperty.MP_NORMAL)
    mul = mel.create_material_expression(m, unreal.MaterialExpressionMultiply, -500, 400)
    mel.connect_material_expressions(vec("EmissiveColor", -800, 450, (0.0, 0.0, 0.0, 1.0)), "", mul, "A")
    mel.connect_material_expressions(scalar("EmissiveStrength", -800, 600, 0.0), "", mul, "B")
    mel.connect_material_property(mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    set_usage(m)
    mel.recompile_material(m)
    unreal.EditorAssetLibrary.save_loaded_asset(m)
    return m


# Hologram display materials (HV_FAUNA_001): palette material -> (strength, rim, scan lines per cm, scan amount).
HOLOGRAM = {
    "M_HV_HoloFauna": (1.7, 3.4, 0.45, 0.4),
    "M_HV_HoloFlora": (1.1, 2.8, 0.45, 0.35),
    "M_HV_HoloTerrain": (0.14, 1.6, 0.3, 0.3),   # dim, so the animals stand out against the island
}
HLSL_HOLOGRAM = """
float3 n = normalize(N);
float3 v = normalize(V);
float fres = pow(1.0 - saturate(abs(dot(n, v))), 2.0);
float scan = 0.5 + 0.5 * sin(P.z * Scan * 6.2831853 - T * 2.5 * Motion);
float lines = lerp(1.0, 0.55 + 0.45 * scan, ScanAmount);
float flick = 1.0 - 0.18 * Motion * step(0.93, frac(sin(floor(T * 6.0)) * 43758.5453));
return Color * Strength * (0.22 + Rim * fres) * lines * flick;
"""


def hologram_master():
    name = "M_HV_Master_Hologram"
    path = "/Game/Materials/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    m = tools.create_asset(name, "/Game/Materials", unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property("two_sided", True)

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

    c = mel.create_material_expression(m, unreal.MaterialExpressionCustom, -400, 0)
    c.set_editor_property("code", HLSL_HOLOGRAM)
    c.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    inputs = [("Color", vec("EmissiveColor", -900, -300, (0.33, 0.9, 0.95, 1.0))),
              ("Strength", scalar("EmissiveStrength", -900, -150, 1.0)),
              ("Rim", scalar("RimGlow", -900, -50, 3.0)),
              ("Scan", scalar("ScanLinesPerCm", -900, 50, 0.45)),
              ("ScanAmount", scalar("ScanAmount", -900, 150, 0.45)),
              ("Motion", scalar("Motion", -900, 250, 1.0)),
              ("P", mel.create_material_expression(m, unreal.MaterialExpressionWorldPosition, -900, 350)),
              ("N", mel.create_material_expression(m, unreal.MaterialExpressionVertexNormalWS, -900, 450)),
              ("V", mel.create_material_expression(m, unreal.MaterialExpressionCameraVectorWS, -900, 550)),
              ("T", mel.create_material_expression(m, unreal.MaterialExpressionTime, -900, 650))]
    pins = []
    for k, _ in inputs:
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", k)
        pins.append(pin)
    c.set_editor_property("inputs", pins)
    for k, src in inputs:
        mel.connect_material_expressions(src, "", c, k)
    mel.connect_material_property(c, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    set_usage(m)
    mel.recompile_material(m)
    unreal.EditorAssetLibrary.save_loaded_asset(m)
    return m


def apply_texture_params(mi, spec, textures):
    mel.set_material_instance_texture_parameter_value(mi, "MaskTexture", textures["T_HV_%s_M" % spec["set"]])
    mel.set_material_instance_texture_parameter_value(mi, "NormalTexture", textures["T_HV_%s_N" % spec["set"]])
    mel.set_material_instance_scalar_parameter_value(mi, "TileSizeCm", float(spec["tile"]))
    mel.set_material_instance_scalar_parameter_value(mi, "NormalStrength", float(spec.get("normal", 0.5)))
    mel.set_material_instance_scalar_parameter_value(mi, "RoughnessVariation", float(spec.get("rough", 0.1)))
    mel.set_material_instance_scalar_parameter_value(mi, "MaskAmount", float(spec.get("mask", 0.0)))
    mel.set_material_instance_scalar_parameter_value(mi, "MaskRoughness", float(spec.get("mask_rough", 0.8)))
    mel.set_material_instance_scalar_parameter_value(mi, "Cavity", float(spec.get("cavity", 0.0)))
    mel.set_material_instance_scalar_parameter_value(mi, "FeatureUpOnly", float(spec.get("up_only", 0.0)))
    if "mask_color" in spec:
        r, g, b = srgb_to_linear(spec["mask_color"])
        mel.set_material_instance_vector_parameter_value(mi, "MaskColor", unreal.LinearColor(r, g, b, 1.0))


def instance(name, parent, values, textures=None):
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
    if name in TEXTURED and textures:
        apply_texture_params(mi, TEXTURED[name], textures)
    if name in HOLOGRAM:
        strength, rim, scan, amount = HOLOGRAM[name]
        er, eg, eb = srgb_to_linear(values.get("emission", values.get("color", "#55E6F2")))
        mel.set_material_instance_vector_parameter_value(mi, "EmissiveColor", unreal.LinearColor(er, eg, eb, 1.0))
        mel.set_material_instance_scalar_parameter_value(mi, "EmissiveStrength", strength)
        mel.set_material_instance_scalar_parameter_value(mi, "RimGlow", rim)
        mel.set_material_instance_scalar_parameter_value(mi, "ScanLinesPerCm", scan)
        mel.set_material_instance_scalar_parameter_value(mi, "ScanAmount", amount)
    unreal.EditorAssetLibrary.save_loaded_asset(mi)
    REPORT["materials"].append({"name": mi_name, "parent": parent.get_name()})
    return mi


def main():
    pal = palette()
    textures = import_textures()
    opaque = master("M_HV_Master_Opaque", False)
    glass = master("M_HV_Master_Glass", True)
    textured = textured_master(textures)
    hologram = hologram_master()
    instances = {name: instance(name, glass if name in GLASS else hologram if name in HOLOGRAM else textured if name in TEXTURED else opaque, values, textures)
                 for name, values in pal.items()}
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
