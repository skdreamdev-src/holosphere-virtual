"""HOLOSPHERE VIRTUAL - shared Blender (bpy) library for original, procedural 3D assets.

Every asset in Art/Models is produced by a generator in Tools/Blender/assets/ that imports this module.
Nothing is downloaded; all geometry is built from code (ADR-009: original assets only).

Conventions (see Documentation/Assets/BLENDER_PIPELINE.md):
  * 1 Blender unit = 1 m, scene unit scale 1.0. +Z up. Bench instruments have their optical axis along +X
    at z = 0.125 m above the base plane. Pivot = functional attachment point.
  * Objects/meshes SM_HV_<Category>_<Name>_01, LODs ..._LOD1/_LOD2, collision UCX_<mesh>_NN,
    sockets SOCKET_<Name>, materials M_HV_<Name>.
  * Authored LODs (ADR-002: no Nanite dependence): each generator is called once per LOD with a Ctx whose
    detail level drives segment counts, bevels and fine details.

Run a generator headless:
  blender -b --factory-startup --python-exit-code 1 -P Tools/Blender/assets/hv_opt_003.py -- [--no-previews]
"""
from __future__ import annotations

import bmesh
import bpy
import datetime
import hashlib
import json
import math
import os
import re
import shutil
import sys
import time
import traceback
from dataclasses import dataclass, field
from pathlib import Path
from typing import Callable, Iterable

from mathutils import Matrix, Vector

LIB_VERSION = "1.0.0"
MIN_BLENDER = (5, 3, 0)
TOOLS_DIR = Path(__file__).resolve().parent
REPO_ROOT = TOOLS_DIR.parent.parent
ART_ROOT = REPO_ROOT / "Art" / "Models"
CREATOR = "HOLOSPHERE VIRTUAL project (procedural Blender script)"
LICENSE_ID = "Project-Original"
BENCH_AXIS_HEIGHT = 0.125  # m, optical axis above the instrument base plane

# --------------------------------------------------------------------------------------------------
# Palette and materials (VISUAL_DIRECTION.md tokens). Simple Principled BSDF values only; no textures.
# --------------------------------------------------------------------------------------------------
PALETTE = {
    "graphite": "#111820", "deep_navy": "#0B1724", "instrument_gray": "#66727D", "cool_white": "#EAF2F5",
    "cyan": "#48D8E8", "teal": "#36B6A5", "amber": "#FFB454", "warning_red": "#E56A6F",
}

MATERIALS: dict[str, dict] = {
    "M_HV_GraphiteAnodized": dict(color="#1E262F", metallic=1.0, roughness=0.36,
                                  note="Dark anodised aluminium. Palette token graphite #111820; PBR base lifted to "
                                       "#1E262F so specular reflectance (~2%) stays plausible for anodised metal."),
    "M_HV_InstrumentGray": dict(color="#66727D", metallic=1.0, roughness=0.42,
                                note="Bead-blasted anodised aluminium (palette instrument gray)."),
    "M_HV_CoolWhiteCeramic": dict(color="#EAF2F5", metallic=0.0, roughness=0.32, coat=0.3, coat_roughness=0.12,
                                  note="Technical ceramic / coated composite (palette cool white)."),
    "M_HV_CoatedGlass": dict(color="#F4FAFC", metallic=0.0, roughness=0.02, ior=1.517, transmission=1.0,
                             note="Optical glass, n_d=1.517, AR-coated. Preview only; author the UE material."),
    "M_HV_MattePolymer": dict(color="#1B232C", metallic=0.0, roughness=0.70, note="Matte engineering polymer."),
    "M_HV_Rubber": dict(color="#0C0F12", metallic=0.0, roughness=0.92, note="Grip rubber."),
    "M_HV_MarkingWhite": dict(color="#EAF2F5", metallic=0.0, roughness=0.60, note="Paint fill of engraved marks on dark parts."),
    "M_HV_MarkingDark": dict(color="#0B1724", metallic=0.0, roughness=0.60, note="Paint fill of engraved marks on light parts."),
    "M_HV_MarkingAmber": dict(color="#FFB454", metallic=0.0, roughness=0.50, note="Amber index paint (non-emissive)."),
    "M_HV_EmissiveCyan": dict(color="#48D8E8", emission="#48D8E8", strength=6.0, roughness=0.35,
                              note="Cyan status light (ready/normal)."),
    "M_HV_EmissiveAmber": dict(color="#FFB454", emission="#FFB454", strength=6.0, roughness=0.35,
                               note="Amber status light (attention / emission active)."),
    "M_HV_EmissiveWhite": dict(color="#EAF2F5", emission="#D6E9FF", strength=2.0, roughness=0.50,
                               note="Architectural light diffuser."),
    "M_HV_MirrorCoating": dict(color="#E8EEF2", metallic=1.0, roughness=0.03, note="Front-surface metallic mirror coating."),
    "M_HV_OpticalBlack": dict(color="#050608", metallic=0.0, roughness=0.95, note="Light-absorbing interior finish."),
    "M_HV_SplitterCoating": dict(color="#BFEFF4", metallic=0.0, roughness=0.04, transmission=0.6, ior=1.6,
                                 thin_film=380.0, note="Beam-splitter hypotenuse coating; thin film is a Blender preview cue."),
    "M_HV_GratingSurface": dict(color="#B8C2CC", metallic=1.0, roughness=0.12, thin_film=550.0,
                                note="Grating face; thin-film iridescence is a Blender preview cue, not a diffraction model."),
    "M_HV_SLMActiveArea": dict(color="#2C323C", metallic=0.85, roughness=0.06,
                               note="SLM active area. UV0 spans 0-1 so UE can display a phase-mask render target."),
    "M_HV_SensorDie": dict(color="#1A2238", metallic=0.6, roughness=0.18,
                           note="Sensor active area. UV0 spans 0-1 so UE can display captured data."),
    "M_HV_ObservationScreen": dict(color="#F2F6F8", metallic=0.0, roughness=0.90,
                                   note="Diffuse observation surface. UV0 spans 0-1 for the simulated intensity texture."),
    "M_HV_Screen": dict(color="#0B1724", metallic=0.0, roughness=0.06,
                        note="Display face. UV0 spans 0-1 per screen for a UI render target."),
    "M_HV_HoloVolume": dict(color="#E6FAFC", metallic=0.0, roughness=0.02, transmission=1.0, ior=1.02,
                            emission="#48D8E8", strength=0.12,
                            note="Visualisation volume (clear, faint cyan glow). Preview only; UE uses its own "
                                 "translucent material."),
    "M_HV_FloorResin": dict(color="#1C242C", metallic=0.0, roughness=0.45, note="Dark resin floor."),
    "M_HV_Breadboard": dict(color="#8C969E", metallic=1.0, roughness=0.38,
                            note="Stainless optical breadboard top (laboratory table, spawned in C++; texture adds the M6 hole grid)."),
    "M_HV_HoloFauna": dict(color="#55E6F2", metallic=0.0, roughness=0.4, emission="#55E6F2", strength=1.5,
                           note="Hologram display, animals (HV_FAUNA_001; rendered with the hologram master in UE)."),
    "M_HV_HoloFlora": dict(color="#62F0A6", metallic=0.0, roughness=0.5, emission="#62F0A6", strength=1.2,
                           note="Hologram display, plants."),
    "M_HV_HoloTerrain": dict(color="#3D8BFF", metallic=0.0, roughness=0.6, emission="#3D8BFF", strength=0.8,
                             note="Hologram display, terrain island and volcano."),
    "M_HV_WallComposite": dict(color="#1D2836", metallic=0.0, roughness=0.55,
                               note="Matte architectural composite, deep navy (art direction from the master concept "
                                    "board, 2026-12-01; was cool grey #C9D3D9)."),
    "M_HV_ChamberGlass": dict(color="#D8F2FF", metallic=0.0, roughness=0.03, ior=1.5, transmission=1.0,
                              note="Presentation-sphere glass (decorative). UE: translucent with a Fresnel rim."),
    "M_HV_Fabric": dict(color="#22303D", metallic=0.0, roughness=0.95, note="Seat upholstery."),
}

# Materials whose faces receive a planar 0-1 UV per connected face group (render-target surfaces).
SCREEN_MATERIALS = {"M_HV_Screen", "M_HV_SLMActiveArea", "M_HV_SensorDie", "M_HV_ObservationScreen"}

# Exact exporter arguments (documented in BLENDER_PIPELINE.md). Scene unit scale 1.0 (metres):
#   apply_unit_scale + FBX_SCALE_NONE  -> geometry written in centimetres, UnitScaleFactor 1 (cm) => 1 m = 100 UE units.
#   bake_space_transform               -> axis conversion and unit scale baked into vertices; node transforms identity.
#   axis_forward='-Z', axis_up='Y'     -> exporter default; UE converts the declared axis system on import, so
#                                         Blender +X -> UE +X, +Z -> +Z, +Y -> -Y (handedness change).
FBX_EXPORT_ARGS = dict(
    use_selection=True, use_visible=False, use_active_collection=False,
    object_types={"MESH", "EMPTY"}, global_scale=1.0, apply_unit_scale=True,
    apply_scale_options="FBX_SCALE_NONE", use_space_transform=True, bake_space_transform=True,
    axis_forward="-Z", axis_up="Y", use_mesh_modifiers=True, use_mesh_modifiers_render=True,
    mesh_smooth_type="FACE", colors_type="NONE", use_subsurf=False, use_mesh_edges=False,
    use_tspace=False, use_triangles=True, use_custom_props=False, add_leaf_bones=False,
    bake_anim=False, path_mode="AUTO", embed_textures=False, batch_mode="OFF", use_metadata=True,
)
GLTF_EXPORT_ARGS = dict(
    export_format="GLB", use_selection=True, export_apply=True, export_yup=True,
    export_materials="EXPORT", export_cameras=False, export_lights=False, export_extras=False,
    export_texcoords=True, export_normals=True, export_animations=False,
)


def log(msg: str) -> None:
    print(f"[hv] {msg}", flush=True)


def utc_now() -> str:
    return datetime.datetime.now(datetime.timezone.utc).replace(microsecond=0).isoformat().replace("+00:00", "Z")


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def rel(path: Path) -> str:
    """Repository-relative POSIX path (outputs must never embed absolute local paths)."""
    try:
        return Path(path).resolve().relative_to(REPO_ROOT).as_posix()
    except ValueError:
        return Path(path).name


# --------------------------------------------------------------------------------------------------
# Detail context (authored LODs)
# --------------------------------------------------------------------------------------------------
class Ctx:
    """Detail level for one LOD build. lod 0 = full detail, 1 = medium, 2 = far."""

    def __init__(self, lod: int):
        self.lod = lod

    def seg(self, n: int, minimum: int = 8) -> int:
        """Segment count for curved surfaces, halved per LOD, kept even and >= minimum."""
        v = n / (1, 2, 4)[self.lod]
        return max(minimum, int(round(v / 2.0)) * 2)

    def bevel(self, width: float) -> float:
        return width if self.lod < 2 else 0.0

    @property
    def bevel_segments(self) -> int:
        return (2, 1, 0)[self.lod]

    @property
    def fine(self) -> bool:
        """Engravings, fasteners, knurls: LOD0 only."""
        return self.lod == 0

    @property
    def medium(self) -> bool:
        """Secondary features kept on LOD0 and LOD1."""
        return self.lod <= 1


# --------------------------------------------------------------------------------------------------
# Scene and materials
# --------------------------------------------------------------------------------------------------
def check_environment() -> list[str]:
    problems = []
    if tuple(bpy.app.version) < MIN_BLENDER:
        problems.append(f"Blender {bpy.app.version_string} < required {'.'.join(map(str, MIN_BLENDER))}")
    for op_mod, op in (("export_scene", "fbx"), ("export_scene", "gltf"), ("import_scene", "fbx"), ("import_scene", "gltf")):
        if not hasattr(getattr(bpy.ops, op_mod), op):
            problems.append(f"operator bpy.ops.{op_mod}.{op} unavailable")
    if problems:
        return problems
    fbx_props = {p.identifier for p in bpy.ops.export_scene.fbx.get_rna_type().properties}
    for k in FBX_EXPORT_ARGS:
        if k not in fbx_props:
            problems.append(f"FBX exporter lacks argument {k}")
    gltf_props = {p.identifier for p in bpy.ops.export_scene.gltf.get_rna_type().properties}
    for k in GLTF_EXPORT_ARGS:
        if k not in gltf_props:
            problems.append(f"glTF exporter lacks argument {k}")
    return problems


def reset_scene() -> None:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.unit_settings.system = "METRIC"
    sc.unit_settings.scale_length = 1.0
    sc.unit_settings.length_unit = "METERS"
    _COLLS.clear()


_COLLS: dict[str, bpy.types.Collection] = {}


def coll(name: str) -> bpy.types.Collection:
    c = _COLLS.get(name)
    if c is None or c.name not in bpy.data.collections:
        c = bpy.data.collections.new(name)
        bpy.context.scene.collection.children.link(c)
        _COLLS[name] = c
    return c


def _srgb_to_linear(c: float) -> float:
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def hex_linear(h: str) -> tuple[float, float, float]:
    h = h.lstrip("#")
    return tuple(_srgb_to_linear(int(h[i:i + 2], 16) / 255.0) for i in (0, 2, 4))


def material(name: str) -> bpy.types.Material:
    m = bpy.data.materials.get(name)
    if m is not None:
        return m
    if name not in MATERIALS:
        raise KeyError(f"Unknown material {name}; add it to hv_lib.MATERIALS")
    d = MATERIALS[name]
    m = bpy.data.materials.new(name)
    if getattr(m, "node_tree", None) is None:
        m.use_nodes = True
    bsdf = next(n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    col = hex_linear(d["color"])
    inp = bsdf.inputs
    inp["Base Color"].default_value = (*col, 1.0)
    inp["Metallic"].default_value = d.get("metallic", 0.0)
    inp["Roughness"].default_value = d.get("roughness", 0.5)
    if "ior" in d:
        inp["IOR"].default_value = d["ior"]
    if "transmission" in d:
        inp["Transmission Weight"].default_value = d["transmission"]
    if "coat" in d:
        inp["Coat Weight"].default_value = d["coat"]
        inp["Coat Roughness"].default_value = d.get("coat_roughness", 0.1)
    if "thin_film" in d and "Thin Film Thickness" in inp:
        inp["Thin Film Thickness"].default_value = d["thin_film"]
    if "emission" in d:
        inp["Emission Color"].default_value = (*hex_linear(d["emission"]), 1.0)
        inp["Emission Strength"].default_value = d.get("strength", 5.0)
    if "alpha" in d:
        inp["Alpha"].default_value = d["alpha"]
    m.diffuse_color = (*col, d.get("alpha", 1.0))
    m.metallic = d.get("metallic", 0.0)
    m.roughness = d.get("roughness", 0.5)
    return m


# --------------------------------------------------------------------------------------------------
# Low-level mesh helpers. All build helpers return objects with identity transforms; geometry is in
# assembly (world) space. Every primitive is a closed, outward-oriented shell.
# --------------------------------------------------------------------------------------------------
def _link(ob: bpy.types.Object, collection: str = "HV_Build") -> None:
    coll(collection).objects.link(ob)


def obj_from_bm(bm: bmesh.types.BMesh, name: str, mat: str | None, recalc: bool = True) -> bpy.types.Object:
    if recalc and bm.faces:
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    ob = bpy.data.objects.new(name, me)
    _link(ob)
    if mat:
        me.materials.append(material(mat))
    return ob


def set_material(ob: bpy.types.Object, mat: str | None) -> None:
    ob.data.materials.clear()
    if mat:
        ob.data.materials.append(material(mat))
    n = len(ob.data.polygons)
    ob.data.polygons.foreach_set("material_index", [0] * n)


def remove(ob: bpy.types.Object | None) -> None:
    if ob is None:
        return
    me = ob.data if ob.type == "MESH" else None
    bpy.data.objects.remove(ob, do_unlink=True)
    if me is not None and me.users == 0:
        bpy.data.meshes.remove(me)


def apply_modifiers(ob: bpy.types.Object) -> bpy.types.Object:
    if not ob.modifiers:
        return ob
    dg = bpy.context.evaluated_depsgraph_get()
    ev = ob.evaluated_get(dg)
    me = bpy.data.meshes.new_from_object(ev, preserve_all_data_layers=True, depsgraph=dg)
    old = ob.data
    ob.modifiers.clear()
    ob.data = me
    me.name = ob.name
    if old.users == 0:
        bpy.data.meshes.remove(old)
    return ob


def xform(ob: bpy.types.Object, m: Matrix) -> bpy.types.Object:
    ob.data.transform(m)
    if m.to_3x3().determinant() < 0:
        ob.data.flip_normals()
    ob.data.update()
    return ob


def move(ob, v) -> bpy.types.Object:
    return xform(ob, Matrix.Translation(Vector(v)))


def rotate(ob, angle_rad: float, axis: str | Vector, pivot=(0, 0, 0)) -> bpy.types.Object:
    p = Vector(pivot)
    return xform(ob, Matrix.Translation(p) @ Matrix.Rotation(angle_rad, 4, axis) @ Matrix.Translation(-p))


def dup(ob: bpy.types.Object, name: str | None = None) -> bpy.types.Object:
    n = ob.copy()
    n.data = ob.data.copy()
    if name:
        n.name = name
    _link(n)
    return n


def mirrored(ob: bpy.types.Object, axis: str = "Y", name: str | None = None) -> bpy.types.Object:
    s = {"X": (-1, 1, 1), "Y": (1, -1, 1), "Z": (1, 1, -1)}[axis]
    return xform(dup(ob, name), Matrix.Diagonal((*s, 1.0)))


def join(objs: Iterable, name: str) -> bpy.types.Object:
    objs = [o for o in _flat(objs) if o is not None]
    if not objs:
        raise ValueError(f"join({name}): nothing to join")
    if len(objs) > 1:
        with bpy.context.temp_override(active_object=objs[0], object=objs[0], selected_objects=objs,
                                       selected_editable_objects=objs):
            bpy.ops.object.join()
    ob = objs[0]
    ob.name = name
    ob.data.name = name
    return ob


def _flat(items) -> list:
    out = []
    for it in items if isinstance(items, (list, tuple)) else [items]:
        if isinstance(it, (list, tuple)):
            out.extend(_flat(it))
        elif it is not None:
            out.append(it)
    return out


def nonmanifold_count(me: bpy.types.Mesh) -> int:
    bm = bmesh.new()
    bm.from_mesh(me)
    n = sum(1 for e in bm.edges if not e.is_manifold)
    bm.free()
    return n


def bevel(ob: bpy.types.Object, width: float, segments: int = 1, angle_deg: float = 40.0) -> bpy.types.Object:
    """Bevel every edge sharper than angle_deg (chamfer for 1 segment, rounded for 2+)."""
    if width <= 0 or segments <= 0:
        return ob
    m = ob.modifiers.new("HV_Bevel", "BEVEL")
    m.width = width
    m.segments = segments
    m.limit_method = "ANGLE"
    m.angle_limit = math.radians(angle_deg)
    m.use_clamp_overlap = True
    m.harden_normals = False
    m.profile = 0.5
    return apply_modifiers(ob)


def boolean(target: bpy.types.Object, cutters, op: str = "DIFFERENCE", face_mat: str | None = None,
            solver: str | None = None) -> bpy.types.Object:
    """Apply a boolean with one joined operand. Cut faces receive face_mat (default: target's first material).
    Uses the Manifold solver, falling back to Exact if the result is not a closed manifold."""
    cutters = _flat(cutters)
    if not cutters:
        return target
    if face_mat is None and target.data.materials:
        face_mat = target.data.materials[0].name
    for c in cutters:
        set_material(c, face_mat)
    cut = join(cutters, "HV_Cutter")
    backup = target.data.copy()
    solvers = [solver] if solver else ["MANIFOLD", "EXACT"]
    for i, solv in enumerate(solvers):
        m = target.modifiers.new("HV_Bool", "BOOLEAN")
        m.operation = op
        m.operand_type = "OBJECT"
        m.object = cut
        m.solver = solv
        m.material_mode = "TRANSFER"
        apply_modifiers(target)
        bad = nonmanifold_count(target.data)
        if bad == 0 and len(target.data.polygons) > 0:
            break
        log(f"WARNING boolean {op} solver {solv} on {target.name}: {bad} non-manifold edges")
        if i + 1 < len(solvers):
            old = target.data
            target.data = backup.copy()
            if old.users == 0:
                bpy.data.meshes.remove(old)
    remove(cut)
    bpy.data.meshes.remove(backup)
    return target


# --------------------------------------------------------------------------------------------------
# 2D profiles
# --------------------------------------------------------------------------------------------------
def _dedupe(pts, eps=1e-7):
    out = []
    for p in pts:
        if not out or (abs(p[0] - out[-1][0]) > eps or abs(p[1] - out[-1][1]) > eps):
            out.append((float(p[0]), float(p[1])))
    if len(out) > 1 and abs(out[0][0] - out[-1][0]) <= eps and abs(out[0][1] - out[-1][1]) <= eps:
        out.pop()
    return out


def rrect(w: float, h: float, r: float = 0.0, n: int = 4, cx: float = 0.0, cy: float = 0.0):
    """Counter-clockwise rounded rectangle (r clamped to half the smaller side; r=h/2 gives a stadium)."""
    hw, hh = w / 2.0, h / 2.0
    r = min(r, hw, hh)
    if r <= 1e-9 or n < 1:
        return [(cx - hw, cy - hh), (cx + hw, cy - hh), (cx + hw, cy + hh), (cx - hw, cy + hh)]
    pts = []
    for ccx, ccy, a0 in ((hw - r, -hh + r, -90.0), (hw - r, hh - r, 0.0), (-hw + r, hh - r, 90.0), (-hw + r, -hh + r, 180.0)):
        for i in range(n + 1):
            a = math.radians(a0 + 90.0 * i / n)
            pts.append((cx + ccx + r * math.cos(a), cy + ccy + r * math.sin(a)))
    return _dedupe(pts)


def circle(r: float, n: int, cx: float = 0.0, cy: float = 0.0, phase: float = 0.0):
    return [(cx + r * math.cos(phase + 2 * math.pi * i / n), cy + r * math.sin(phase + 2 * math.pi * i / n)) for i in range(n)]


def chamfer_poly(pts, c: float):
    """Cut every corner of a convex-ish polygon by distance c along both edges."""
    if c <= 0:
        return pts
    out = []
    n = len(pts)
    for i in range(n):
        p0, p1, p2 = Vector(pts[i - 1]), Vector(pts[i]), Vector(pts[(i + 1) % n])
        a, b = (p0 - p1), (p2 - p1)
        ca, cb = min(c, a.length * 0.45), min(c, b.length * 0.45)
        out.append(tuple(p1 + a.normalized() * ca))
        out.append(tuple(p1 + b.normalized() * cb))
    return _dedupe(out)


def arrow_poly(length: float, shaft_w: float, head_w: float, head_len: float, x0: float = 0.0, y0: float = 0.0):
    """Arrow along +u starting at (x0, y0)."""
    s, hw = shaft_w / 2.0, head_w / 2.0
    xs = x0 + length - head_len
    return [(x0, y0 - s), (xs, y0 - s), (xs, y0 - hw), (x0 + length, y0), (xs, y0 + hw), (xs, y0 + s), (x0, y0 + s)]


def triangle_poly(w: float, h: float, cx: float = 0.0, cy: float = 0.0):
    """Index triangle pointing -v (apex at cy - h/2)."""
    return [(cx - w / 2, cy + h / 2), (cx, cy - h / 2), (cx + w / 2, cy + h / 2)][::-1]


_SEG = {"0": "abcdef", "1": "bc", "2": "abged", "3": "abgcd", "4": "fgbc", "5": "afgcd", "6": "afgedc",
        "7": "abc", "8": "abcdefg", "9": "abcdfg", "-": "g", " ": ""}


def seven_seg(text: str, h: float, x0: float = 0.0, y0: float = 0.0, align: str = "left"):
    """Original segmented numerals (no font files). Returns disjoint rectangles (u, v) with bottom-left at
    (x0, y0); align 'center' centres the string on x0. Characters: 0-9, '-', ' ', '.'."""
    w, s = 0.56 * h, 0.15 * h
    gap = 0.28 * s
    adv = w + 0.38 * h
    total = len(text) * adv - 0.38 * h
    if align == "center":
        x0 -= total / 2.0
    polys = []
    for k, ch in enumerate(text):
        ox = x0 + k * adv
        if ch == ".":
            polys.append(rrect(s, s, 0, 0, ox + s / 2, y0 + s / 2))
            continue
        for sgm in _SEG.get(ch, ""):
            if sgm in "adg":
                yc = {"a": h - s / 2, "g": h / 2, "d": s / 2}[sgm]
                polys.append(rrect(w - 2 * s - 2 * gap, s, 0, 0, ox + w / 2, y0 + yc))
            else:
                xc = s / 2 if sgm in "fe" else w - s / 2
                if sgm in "fb":
                    ya, yb = h / 2 + gap, h
                else:
                    ya, yb = 0.0, h / 2 - gap
                polys.append(rrect(s, yb - ya, 0, 0, ox + xc, y0 + (ya + yb) / 2))
    return polys


# --------------------------------------------------------------------------------------------------
# 3D primitives
# --------------------------------------------------------------------------------------------------
_PLANES = {
    "XY": lambda u, v, w: (u, v, w),
    "YZ": lambda u, v, w: (w, u, v),
    "XZ": lambda u, v, w: (u, w, v),
}
AXIS_FROM_Z = {
    "Z": Matrix.Identity(4),
    "X": Matrix.Rotation(math.pi / 2, 4, "Y"),
    "Y": Matrix.Rotation(-math.pi / 2, 4, "X"),
}


def prism(poly, w0: float, w1: float, mat: str | None, plane: str = "XY", name: str = "prism") -> bpy.types.Object:
    """Extrude a simple polygon given in (u, v) of `plane` from w0 to w1 along the plane normal."""
    poly = _dedupe(poly)
    f = _PLANES[plane]
    bm = bmesh.new()
    lo = [bm.verts.new(f(u, v, w0)) for u, v in poly]
    hi = [bm.verts.new(f(u, v, w1)) for u, v in poly]
    bm.faces.new(lo)
    bm.faces.new(hi[::-1])
    n = len(poly)
    for i in range(n):
        j = (i + 1) % n
        bm.faces.new((lo[i], lo[j], hi[j], hi[i]))
    return obj_from_bm(bm, name, mat)


def box(size, center=(0, 0, 0), mat: str | None = None, name: str = "box") -> bpy.types.Object:
    sx, sy, sz = size
    cx, cy, cz = center
    return prism(rrect(sx, sy, 0, 0, cx, cy), cz - sz / 2, cz + sz / 2, mat, "XY", name)


def lathe(profile, seg: int, mat: str | None, axis: str = "X", center=(0, 0, 0), name: str = "lathe",
          radial_fn: Callable[[int, int, float], float] | None = None, phase: float = 0.0) -> bpy.types.Object:
    """Revolve a closed (axial, radius) polygon about `axis` through `center`. Profile points with radius 0
    collapse to one vertex (fans). radial_fn(profile_index, segment_index, r) may modulate radii (knurls)."""
    profile = _dedupe(profile)
    bm = bmesh.new()
    rings = []
    for i, (a, r) in enumerate(profile):
        if r <= 1e-9:
            v = bm.verts.new((0.0, 0.0, a))
            rings.append([v] * seg)
            continue
        ring = []
        for k in range(seg):
            t = phase + 2.0 * math.pi * k / seg
            rr = radial_fn(i, k, r) if radial_fn else r
            ring.append(bm.verts.new((rr * math.cos(t), rr * math.sin(t), a)))
        rings.append(ring)
    n = len(profile)
    for i in range(n):
        j = (i + 1) % n
        for k in range(seg):
            k2 = (k + 1) % seg
            q = [rings[i][k], rings[i][k2], rings[j][k2], rings[j][k]]
            uq = []
            for v in q:
                if v not in uq:
                    uq.append(v)
            if len(uq) >= 3:
                bm.faces.new(uq)
    ob = obj_from_bm(bm, name, mat)
    return xform(ob, Matrix.Translation(Vector(center)) @ AXIS_FROM_Z[axis])


def cylinder(r: float, a0: float, a1: float, seg: int, mat: str | None, axis: str = "Z", center=(0, 0, 0),
             name: str = "cyl", phase: float = 0.0) -> bpy.types.Object:
    """Solid cylinder along `axis` from axial coordinate a0 to a1 (relative to center)."""
    return lathe([(a0, 0.0), (a0, r), (a1, r), (a1, 0.0)], seg, mat, axis, center, name, phase=phase)


def tube(r_in: float, r_out: float, a0: float, a1: float, seg: int, mat: str | None, axis: str = "Z",
         center=(0, 0, 0), name: str = "tube", chamfer: float = 0.0) -> bpy.types.Object:
    c = min(chamfer, (r_out - r_in) * 0.3, abs(a1 - a0) * 0.3)
    if c > 0:
        prof = [(a0, r_in + c), (a0, r_out - c), (a0 + c, r_out), (a1 - c, r_out), (a1, r_out - c),
                (a1, r_in + c), (a1 - c, r_in), (a0 + c, r_in)]
    else:
        prof = [(a0, r_in), (a0, r_out), (a1, r_out), (a1, r_in)]
    return lathe(prof, seg, mat, axis, center, name)


def hull_from_points(points, name: str) -> bpy.types.Object:
    bm = bmesh.new()
    for p in points:
        bm.verts.new(p)
    res = bmesh.ops.convex_hull(bm, input=bm.verts[:], use_existing_faces=False)
    junk = list(dict.fromkeys(g for g in res["geom_interior"] + res["geom_unused"] if isinstance(g, bmesh.types.BMVert)))
    if junk:
        bmesh.ops.delete(bm, geom=junk, context="VERTS")
    bmesh.ops.dissolve_limit(bm, angle_limit=math.radians(0.5), verts=bm.verts[:], edges=bm.edges[:])
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    return obj_from_bm(bm, name, None)


def hull_of(objs, name: str = "hull") -> bpy.types.Object:
    pts = []
    for o in _flat(objs):
        mw = o.matrix_world
        pts.extend(mw @ v.co for v in o.data.vertices)
    return hull_from_points(pts, name)


def hull_box(size, center) -> list[Vector]:
    sx, sy, sz = (s / 2 for s in size)
    cx, cy, cz = center
    return [Vector((cx + x, cy + y, cz + z)) for x in (-sx, sx) for y in (-sy, sy) for z in (-sz, sz)]


def hull_cyl(r: float, a0: float, a1: float, axis: str, center, n: int = 16) -> list[Vector]:
    m = Matrix.Translation(Vector(center)) @ AXIS_FROM_Z[axis]
    pts = []
    for k in range(n):
        t = 2 * math.pi * k / n
        for a in (a0, a1):
            pts.append(m @ Vector((r * math.cos(t), r * math.sin(t), a)))
    return pts


# --------------------------------------------------------------------------------------------------
# Surface features: engraving, fasteners, status strips, ticks
# --------------------------------------------------------------------------------------------------
def assign_faces(ob: bpy.types.Object, mat: str, normal, tol: float = 0.99,
                 where: Callable[[Vector], bool] | None = None) -> bpy.types.Object:
    """Give faces whose normal is within `tol` (dot product) of `normal` the material `mat`."""
    me = ob.data
    names = [m.name for m in me.materials]
    if mat not in names:
        me.materials.append(material(mat))
        names.append(mat)
    mi = names.index(mat)
    n = Vector(normal).normalized()
    for p in me.polygons:
        if p.normal.dot(n) >= tol and (where is None or where(ob.matrix_world @ p.center)):
            p.material_index = mi
    return ob


def rotate_polys(polys, angle_rad: float, center=(0.0, 0.0)):
    c, s = math.cos(angle_rad), math.sin(angle_rad)
    cx, cy = center
    return [[(cx + (x - cx) * c - (y - cy) * s, cy + (x - cx) * s + (y - cy) * c) for x, y in p] for p in polys]


def translate_polys(polys, dx: float, dy: float):
    return [[(x + dx, y + dy) for x, y in p] for p in polys]


def cut_each(objs, make_cutters: Callable[[], list], face_mat: str | None = None) -> list:
    """Apply the same cut to several separate shells (keeps each shell a valid boolean operand)."""
    return [boolean(o, make_cutters(), face_mat=face_mat) for o in objs]


def surface_frame(origin, normal, up=(0, 0, 1)) -> Matrix:
    """Frame with columns (u, v, n): n = outward surface normal, v = `up` projected onto the surface,
    u = v x n (reading direction for a viewer facing the surface)."""
    n = Vector(normal).normalized()
    v = Vector(up)
    v = (v - n * v.dot(n))
    if v.length < 1e-6:
        v = Vector((0, 1, 0)) - n * n.y
    v.normalize()
    u = v.cross(n).normalized()
    m = Matrix.Identity(4)
    for i in range(3):
        m[i][0], m[i][1], m[i][2], m[i][3] = u[i], v[i], n[i], Vector(origin)[i]
    return m


def surface_cutters(polys, frame: Matrix, depth: float, lift: float = 0.0006, name: str = "engr") -> list:
    """Prism cutters for 2D polygons (u, v) on a surface frame, from `depth` below to `lift` above."""
    out = []
    for p in polys:
        ob = prism(p, -depth, lift, None, "XY", name)
        out.append(xform(ob, frame))
    return out


def engrave(target: bpy.types.Object, polys, frame: Matrix, depth: float = 0.0004,
            mat: str = "M_HV_MarkingWhite") -> bpy.types.Object:
    if not polys:
        return target
    return boolean(target, surface_cutters(polys, frame, depth), "DIFFERENCE", face_mat=mat)


def radial_tick_polys(count: int, r_out: float, r_in_fn: Callable[[int], float], width: float,
                      a0_deg: float = 0.0, span_deg: float = 360.0, skip: Callable[[int], bool] | None = None):
    """Radial tick rectangles on a planar annulus (polygons in the surface frame's u, v)."""
    polys = []
    closed = abs(span_deg - 360.0) < 1e-6
    steps = count if closed else count - 1
    for i in range(count):
        if skip and skip(i):
            continue
        a = math.radians(a0_deg + span_deg * i / max(steps, 1))
        r_in = r_in_fn(i)
        c, s = math.cos(a), math.sin(a)
        hw = width / 2
        pts = [(r_in * c - hw * -s, r_in * s - hw * c), (r_out * c - hw * -s, r_out * s - hw * c),
               (r_out * c + hw * -s, r_out * s + hw * c), (r_in * c + hw * -s, r_in * s + hw * c)]
        # ensure CCW
        area = sum(pts[i][0] * pts[(i + 1) % 4][1] - pts[(i + 1) % 4][0] * pts[i][1] for i in range(4))
        polys.append(pts if area > 0 else pts[::-1])
    return polys


def cylinder_ticks(axis: str, center, radius: float, angles_deg, a_ranges, width: float, depth: float,
                   lift: float = 0.0006) -> list:
    """Box cutters on a cylindrical surface (axis through center). a_ranges[i] = (a0, a1) axial extent."""
    out = []
    m_axis = Matrix.Translation(Vector(center)) @ AXIS_FROM_Z[axis]
    for ang, (a0, a1) in zip(angles_deg, a_ranges):
        t = math.radians(ang)
        ob = box((radius + lift - (radius - depth), width, a1 - a0),
                 ((radius + lift + radius - depth) / 2, 0, (a0 + a1) / 2), None, "tick")
        xform(ob, m_axis @ Matrix.Rotation(t, 4, "Z"))
        out.append(ob)
    return out


def recessed_screw(pos, normal, ctx: Ctx, r_head: float = 0.0026, cb_r: float = 0.0032, cb_depth: float = 0.0036,
                   head_h: float = 0.0028, mat: str = "M_HV_InstrumentGray"):
    """Counterbored socket-head fastener. Returns (counterbore cutter, screw head object)."""
    n = Vector(normal).normalized()
    p = Vector(pos)
    up = (0, 0, 1) if abs(n.z) < 0.9 else (0, 1, 0)
    fr = surface_frame(p, n, up)
    seg = ctx.seg(20, 12)
    cut = xform(cylinder(cb_r, -cb_depth, 0.0008, seg, None, "Z", (0, 0, 0), "cbore"), fr)
    top = -0.0005
    head = cylinder(r_head, top - head_h, top, seg, mat, "Z", (0, 0, 0), "screw")
    head = bevel(head, 0.0003, 1, 40)
    hexs = prism(circle(r_head * 0.48, 6, phase=math.pi / 6), top - 0.0016, top + 0.001, None, "XY", "hex")
    head = boolean(head, [hexs], face_mat="M_HV_OpticalBlack")
    return cut, xform(head, fr)


def status_strip(center, normal, u_dir, length: float, height: float, ctx: Ctx,
                 mat: str = "M_HV_EmissiveCyan", depth: float = 0.0009):
    """Recessed emissive light strip on a planar face. Returns (groove cutter or None, insert object).
    LOD2 drops the groove and embeds the insert flush (+0.2 mm proud)."""
    n = Vector(normal).normalized()
    u = Vector(u_dir).normalized()
    v = n.cross(u).normalized()
    fr = Matrix.Identity(4)
    for i in range(3):
        fr[i][0], fr[i][1], fr[i][2], fr[i][3] = u[i], v[i], n[i], Vector(center)[i]
    r = min(height / 2, 0.003)
    if ctx.lod >= 2:
        ins = prism(rrect(length, height, 0, 0), -0.0012, 0.0002, mat, "XY", "strip")
        return None, xform(ins, fr)
    groove = prism(rrect(length + 0.0008, height + 0.0008, r, 3), -depth, 0.0008, None, "XY", "groove")
    ins = prism(rrect(length, height, r * 0.8, 3), -depth - 0.0002, -0.0003, mat, "XY", "strip")
    return xform(groove, fr), xform(ins, fr)


# --------------------------------------------------------------------------------------------------
# Bench instrument family (shared design language)
# --------------------------------------------------------------------------------------------------
BENCH = dict(base_x=0.080, base_y=0.100, base_t=0.012, corner_r=0.006, slot_y=0.032, slot_len=0.030,
             slot_w=0.0065, cbore_w=0.0108, cbore_depth=0.0040, axis_h=BENCH_AXIS_HEIGHT)


def bench_base(ctx: Ctx, strip_mat: str = "M_HV_EmissiveCyan", fasteners=((-0.030, 0.0), (0.030, 0.0)),
               length_x: float | None = None, x_offset: float = 0.0, arrow: bool = True,
               notches: bool = True) -> list:
    """Common carriage base: 0.080 (X) x 0.100 (Y) x 0.012 m plate with two locating slots (along X at
    y = +/-0.032), recessed fasteners, x = 0 index notches, +X beam-direction arrow and a front (-Y) status
    strip. Bottom-centre of the plate is the asset pivot (0, 0, 0). `length_x` allows longer variants."""
    B = BENCH
    lx = length_x or B["base_x"]
    t = B["base_t"]
    plate = prism(rrect(lx, B["base_y"], B["corner_r"], ctx.seg(6, 2), x_offset, 0), 0.0, t,
                  "M_HV_GraphiteAnodized", "XY", "base")
    plate = bevel(plate, ctx.bevel(0.0015), ctx.bevel_segments, 40)
    out = [plate]
    if ctx.lod <= 1:
        slots_cb = []
        slots = []
        for sy in (-B["slot_y"], B["slot_y"]):
            slots.append(prism(rrect(B["slot_len"], B["slot_w"], B["slot_w"] / 2, ctx.seg(8, 4), 0, sy),
                               -0.001, t + 0.001, None, "XY", "slot"))
            if ctx.fine:
                cw = B["cbore_w"]
                slots_cb.append(prism(rrect(B["slot_len"] + cw - B["slot_w"], cw, cw / 2, ctx.seg(8, 4), 0, sy),
                                      t - B["cbore_depth"], t + 0.001, None, "XY", "cbore"))
        if slots_cb:
            plate = boolean(plate, slots_cb)
        plate = boolean(plate, slots)
    if ctx.fine:
        cuts, heads = [], []
        for fx, fy in fasteners:
            c, h = recessed_screw((fx, fy, t), (0, 0, 1), ctx)
            cuts.append(c)
            heads.append(h)
        plate = boolean(plate, cuts)
        out.extend(heads)
        top = surface_frame((0, 0, t), (0, 0, 1), (0, 1, 0))
        # x = 0 index notches pointing at both long edges (read against the rail/carriage scale)
        notch = triangle_poly(0.0030, 0.0028, 0.0, -(B["base_y"] / 2 - 0.0032))
        marks = [notch, [(p[0], -p[1]) for p in notch][::-1]] if notches else []
        if arrow:
            marks.append(arrow_poly(0.020, 0.0012, 0.0040, 0.0045, 0.010, -(B["base_y"] / 2 - 0.0058)))
        if marks:
            plate = engrave(plate, marks, top, 0.0004)
    out[0] = plate
    groove, ins = status_strip((0, -B["base_y"] / 2, t * 0.5), (0, -1, 0), (1, 0, 0), 0.036, 0.0028, ctx, strip_mat)
    if groove is not None:
        out[0] = boolean(out[0], [groove])
    out.append(ins)
    return out


def blade_upright(ctx: Ctx, z0: float, z1: float, w0: float, w1: float, thick: float, x: float = 0.0,
                  window: tuple | None = None, mat: str = "M_HV_GraphiteAnodized") -> bpy.types.Object:
    """Tapered blade-shaped upright in the YZ plane (family signature). window = (z_lo, z_hi, width)."""
    poly = [(-w0 / 2, z0), (w0 / 2, z0), (w1 / 2, z1), (-w1 / 2, z1)]
    ob = prism(poly, x - thick / 2, x + thick / 2, mat, "YZ", "blade")
    ob = bevel(ob, ctx.bevel(0.0015), ctx.bevel_segments, 40)
    if window:
        zl, zh, ww = window
        cut = prism(rrect(ww, zh - zl, ww / 2, ctx.seg(8, 3), 0, (zl + zh) / 2), x - thick, x + thick, None, "YZ", "win")
        ob = boolean(ob, [cut])
    return ob


def display_panel(ctx: Ctx, w: float, h: float, bezel: float = 0.012, depth: float = 0.024,
                  screen_mat: str = "M_HV_Screen", frame_mat: str = "M_HV_GraphiteAnodized") -> list:
    """Display frame facing -Y, centred at the origin: bezel frame with a 3 mm front recess and a screen panel whose
    front face only carries `screen_mat` (finalize() maps it to UV0 0-1 for a render target)."""
    frame = box((w + 2 * bezel, depth, h + 2 * bezel), (0, depth / 2, 0), frame_mat, "frame")
    frame = bevel(frame, ctx.bevel(min(0.004, bezel * 0.3)), ctx.bevel_segments)
    rec = box((w + 0.002, 0.008, h + 0.002), (0, -0.001, 0), None, "recess")
    frame = boolean(frame, [rec], face_mat="M_HV_OpticalBlack")
    scr = box((w, 0.002, h), (0, 0.0025, 0), "M_HV_OpticalBlack", "screen")
    assign_faces(scr, screen_mat, (0, -1, 0))
    return [frame, scr]


# --------------------------------------------------------------------------------------------------
# Asset specification
# --------------------------------------------------------------------------------------------------
@dataclass
class Part:
    name: str                                   # LOD0 mesh/object name, e.g. SM_HV_Lens_AdjustableMount_01
    build: Callable[[Ctx], tuple]               # returns (render objects, collision hull objects [LOD0 only])
    ue_path: str                                # intended UE asset path
    pivot: tuple = (0.0, 0.0, 0.0)              # functional pivot in assembly space
    pivot_note: str = ""
    sockets: list = field(default_factory=list)  # [(name_without_prefix, (x,y,z) assembly space, (rx,ry,rz) deg)]
    tri_budget: int = 20000
    needs_collision: bool = True
    preview_matrix: Matrix | None = None        # preview-only placement (layout of kit pieces)


@dataclass
class AssetSpec:
    asset_id: str
    asset_name: str
    category: str                    # bench_instrument | bench_rail | room_kit | chamber | prop
    parts: list
    expected_dims: dict              # {"x": (min, max), "y": (...), "z": (...)} for assembled LOD0 (m)
    pivot_checks: list               # see _check_pivot
    interactive: bool
    description: str
    optical_axis_height_m: float | None = BENCH_AXIS_HEIGHT
    optical_notes: dict = field(default_factory=dict)
    simplifications: list = field(default_factory=list)
    extra_metadata: dict = field(default_factory=dict)
    preview_samples: int = 40


# --------------------------------------------------------------------------------------------------
# Finalisation
# --------------------------------------------------------------------------------------------------
def _remove_unused_slots(ob: bpy.types.Object) -> None:
    me = ob.data
    idx = [0] * len(me.polygons)
    me.polygons.foreach_get("material_index", idx)
    used = sorted(set(idx))
    mats = [me.materials[i] for i in used]
    remap = {old: new for new, old in enumerate(used)}
    me.materials.clear()
    for m in mats:
        me.materials.append(m)
    me.polygons.foreach_set("material_index", [remap[i] for i in idx])


def _select_only(objs) -> None:
    for o in bpy.context.view_layer.objects:
        o.select_set(False)
    for o in objs:
        o.select_set(True)
    if objs:
        bpy.context.view_layer.objects.active = objs[0]


def smart_uv(ob: bpy.types.Object) -> None:
    _select_only([ob])
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(66.0), island_margin=0.003, area_weight=0.0,
                             correct_aspect=True, scale_to_bounds=False)
    bpy.ops.object.mode_set(mode="OBJECT")


def _face_groups(bm, faces):
    faces = set(faces)
    groups, seen = [], set()
    for f in faces:
        if f in seen:
            continue
        stack, g = [f], []
        seen.add(f)
        while stack:
            c = stack.pop()
            g.append(c)
            for e in c.edges:
                for lf in e.link_faces:
                    if lf in faces and lf not in seen:
                        seen.add(lf)
                        stack.append(lf)
        groups.append(g)
    return groups


def screen_uvs(ob: bpy.types.Object) -> list:
    """Planar 0-1 UV per connected face group for render-target materials (SCREEN_MATERIALS).
    u = viewer's right, v = up (world +Z projected; +Y for horizontal faces)."""
    me = ob.data
    names = [m.name for m in me.materials]
    target = {i for i, n in enumerate(names) if n in SCREEN_MATERIALS}
    if not target:
        return []
    bm = bmesh.new()
    bm.from_mesh(me)
    uvl = bm.loops.layers.uv.active
    faces = [f for f in bm.faces if f.material_index in target]
    info = []
    for g in _face_groups(bm, faces):
        n = Vector((0, 0, 0))
        for f in g:
            n += f.normal * f.calc_area()
        n.normalize()
        up = Vector((0, 0, 1)) if abs(n.z) < 0.9 else Vector((0, 1, 0))
        v = (up - n * up.dot(n)).normalized()
        right = (-n).cross(v).normalized()
        pts = [l.vert.co for f in g for l in f.loops]
        us = [p.dot(right) for p in pts]
        vs = [p.dot(v) for p in pts]
        u0, u1, v0, v1 = min(us), max(us), min(vs), max(vs)
        for f in g:
            for l in f.loops:
                l[uvl].uv = ((l.vert.co.dot(right) - u0) / (u1 - u0), (l.vert.co.dot(v) - v0) / (v1 - v0))
        info.append({"material": names[g[0].material_index], "faces": len(g),
                     "size_m": [round(u1 - u0, 5), round(v1 - v0, 5)]})
    bm.to_mesh(me)
    bm.free()
    return info


def finalize(objs, name: str, collection: str, uv: bool = True) -> bpy.types.Object:
    ob = join(objs, name)
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    loose = [v for v in bm.verts if not v.link_faces]
    if loose:
        bmesh.ops.delete(bm, geom=loose, context="VERTS")
    if bm.faces:
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    bm.to_mesh(ob.data)
    bm.free()
    for c in list(ob.users_collection):
        c.objects.unlink(ob)
    coll(collection).objects.link(ob)
    if ob.data.materials:
        _remove_unused_slots(ob)
        ob.data.shade_smooth()
        ob.data.set_sharp_from_angle(angle=math.radians(30.0))
    if uv:
        smart_uv(ob)
        ob["hv_screen_uv"] = json.dumps(screen_uvs(ob))
    ob.data.name = name
    return ob


def set_origin(ob: bpy.types.Object, pivot) -> None:
    p = Vector(pivot)
    if p.length > 0:
        ob.data.transform(Matrix.Translation(-p))
        ob.data.update()
    ob.matrix_world = Matrix.Translation(p)


# --------------------------------------------------------------------------------------------------
# Measurement / validation helpers
# --------------------------------------------------------------------------------------------------
def tri_count(me: bpy.types.Mesh) -> int:
    return sum(len(p.vertices) - 2 for p in me.polygons)


def world_bbox(objs, matrices: dict | None = None):
    mn = Vector((1e18,) * 3)
    mx = Vector((-1e18,) * 3)
    for o in objs:
        mw = matrices.get(o.name, o.matrix_world) if matrices else o.matrix_world
        for v in o.data.vertices:
            w = mw @ v.co
            mn = Vector((min(mn.x, w.x), min(mn.y, w.y), min(mn.z, w.z)))
            mx = Vector((max(mx.x, w.x), max(mx.y, w.y), max(mx.z, w.z)))
    return mn, mx


def _r(v, n=5):
    return [round(float(x), n) for x in v]


def mesh_report(ob: bpy.types.Object) -> dict:
    me = ob.data
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.faces.ensure_lookup_table()
    nonman = sum(1 for e in bm.edges if not e.is_manifold and not e.is_wire)
    wire = sum(1 for e in bm.edges if e.is_wire)
    loose = sum(1 for v in bm.verts if not v.link_edges)
    noncontig = sum(1 for e in bm.edges if e.is_manifold and not e.is_contiguous)
    degenerate = sum(1 for f in bm.faces if f.calc_area() < 1e-11)
    groups = _face_groups(bm, bm.faces)
    closed, inward, volume = 0, 0, 0.0
    for g in groups:
        gset = set(g)
        is_closed = all(e.is_manifold for f in g for e in f.edges)
        if not is_closed:
            continue
        closed += 1
        vol = 0.0
        for f in g:
            vs = [l.vert.co for l in f.loops]
            for i in range(1, len(vs) - 1):
                vol += vs[0].dot(vs[i].cross(vs[i + 1])) / 6.0
        volume += vol
        if vol <= 0:
            inward += 1
    uv_ok, uv_zero = bool(me.uv_layers), 0
    if me.uv_layers:
        uvl = bm.loops.layers.uv.active
        for f in bm.faces:
            uvs = [l[uvl].uv for l in f.loops]
            a = 0.0
            for i in range(1, len(uvs) - 1):
                a += abs((uvs[i] - uvs[0]).cross(uvs[i + 1] - uvs[0])) * 0.5
            if a < 1e-12:
                uv_zero += 1
    nfaces = len(bm.faces)
    bm.free()
    return {
        "triangles": tri_count(me), "vertices": len(me.vertices), "faces": nfaces,
        "islands": len(groups), "closed_islands": closed, "open_islands": len(groups) - closed,
        "non_manifold_edges": nonman, "wire_edges": wire, "loose_vertices": loose,
        "inconsistent_normal_edges": noncontig, "inward_islands": inward, "degenerate_faces": degenerate,
        "volume_m3": round(volume, 9), "uv_layer": uv_ok, "uv_zero_area_faces": uv_zero,
        "materials": [m.name if m else None for m in me.materials],
    }


def is_convex(ob: bpy.types.Object, tol: float = 1e-6) -> bool:
    me = ob.data
    pts = [v.co for v in me.vertices]
    for p in me.polygons:
        n = p.normal
        c = p.center
        for q in pts:
            if (q - c).dot(n) > tol:
                return False
    return True


# --------------------------------------------------------------------------------------------------
# Previews (Cycles CPU, OIDN, neutral studio, dark graphite background)
# --------------------------------------------------------------------------------------------------
VIEWS = {
    # name: (camera direction from target, ortho, up)
    "front": (Vector((0, -1, 0)), True),          # camera at -Y looking +Y; beam travels left -> right
    "side": (Vector((-1, 0, 0)), True),           # camera at -X looking +X (down the beam into the input face)
    "top": (Vector((0, 0, 1)), True),             # camera above looking down; +X right, +Y up
    "three_quarter": (Vector((-0.95, -1.25, 0.85)).normalized(), False),
}


def _setup_render(samples: int) -> None:
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = samples
    sc.cycles.use_adaptive_sampling = True
    sc.cycles.use_denoising = True
    try:
        sc.cycles.denoiser = "OPENIMAGEDENOISE"
    except TypeError:
        pass
    sc.cycles.max_bounces = 8
    sc.cycles.transmission_bounces = 8
    sc.cycles.glossy_bounces = 4
    sc.render.resolution_x, sc.render.resolution_y, sc.render.resolution_percentage = 800, 600, 100
    sc.render.film_transparent = False
    sc.render.image_settings.file_format = "PNG"
    sc.render.image_settings.color_mode = "RGB"
    sc.render.image_settings.compression = 90
    sc.view_settings.view_transform = "AgX"
    for p in sc.render.bl_rna.properties:   # never write host/file/time metadata into PNGs
        if p.identifier.startswith("use_stamp"):
            try:
                setattr(sc.render, p.identifier, False)
            except (AttributeError, TypeError):
                pass
    w = bpy.data.worlds.new("HV_PreviewWorld")
    sc.world = w
    if getattr(w, "node_tree", None) is None:
        w.use_nodes = True
    # Studio world: camera rays see a dark graphite backdrop, all other rays a neutral grey environment so
    # metallic surfaces show their form. (Preview only; not exported.)
    nt = w.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputWorld")
    lp = nt.nodes.new("ShaderNodeLightPath")
    env = nt.nodes.new("ShaderNodeBackground")
    env.inputs["Color"].default_value = (*hex_linear("#9AA3AC"), 1.0)
    env.inputs["Strength"].default_value = 0.45
    bg = nt.nodes.new("ShaderNodeBackground")
    bg.inputs["Color"].default_value = (*hex_linear("#151C24"), 1.0)
    bg.inputs["Strength"].default_value = 1.0
    mix = nt.nodes.new("ShaderNodeMixShader")
    nt.links.new(lp.outputs["Is Camera Ray"], mix.inputs[0])
    nt.links.new(env.outputs[0], mix.inputs[1])
    nt.links.new(bg.outputs[0], mix.inputs[2])
    nt.links.new(mix.outputs[0], out.inputs["Surface"])


def _add_light(name, loc, target, energy, size):
    ld = bpy.data.lights.new(name, "AREA")
    ld.energy = energy
    ld.size = size
    lo = bpy.data.objects.new(name, ld)
    coll("HV_Preview").objects.link(lo)
    lo.location = loc
    d = Vector(target) - Vector(loc)
    lo.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()
    return lo


def render_previews(render_objs, out_dir: Path, asset_id: str, samples: int, matrices: dict) -> dict:
    from bpy_extras.object_utils import world_to_camera_view
    sc = bpy.context.scene
    _setup_render(samples)
    keep = {o.name for o in render_objs}
    for o in sc.objects:
        o.hide_render = o.name not in keep
    saved = {o.name: o.matrix_world.copy() for o in render_objs}
    for o in render_objs:
        if o.name in matrices:
            o.matrix_world = matrices[o.name]
    bpy.context.view_layer.update()
    mn, mx = world_bbox(render_objs)
    ctr = (mn + mx) / 2
    R = max((mx - mn).length / 2, 0.02)
    _add_light("HV_Key", ctr + Vector((-0.9, -1.4, 1.5)).normalized() * R * 3.2, ctr, 220 * R * R, 2.6 * R)
    _add_light("HV_Fill", ctr + Vector((1.4, -0.8, 0.5)).normalized() * R * 3.2, ctr, 80 * R * R, 3.0 * R)
    _add_light("HV_Rim", ctr + Vector((0.4, 1.4, 1.2)).normalized() * R * 3.2, ctr, 160 * R * R, 2.0 * R)
    _add_light("HV_Top", ctr + Vector((0, 0, 1)) * R * 3.5, ctr, 70 * R * R, 3.5 * R)
    cam_d = bpy.data.cameras.new("HV_Cam")
    cam = bpy.data.objects.new("HV_Cam", cam_d)
    coll("HV_Preview").objects.link(cam)
    sc.camera = cam
    corners = [Vector((x, y, z)) for x in (mn.x, mx.x) for y in (mn.y, mx.y) for z in (mn.z, mx.z)]
    verts = [o.matrix_world @ v.co for o in render_objs for v in o.data.vertices]
    step = max(1, len(verts) // 3000)
    verts = verts[::step]
    aspect = sc.render.resolution_x / sc.render.resolution_y
    out = {}
    out_dir.mkdir(parents=True, exist_ok=True)
    for view, (d, ortho) in VIEWS.items():
        up = Vector((0, 1, 0)) if abs(d.z) > 0.99 else Vector((0, 0, 1))
        cam_d.clip_start = R * 0.01
        cam_d.clip_end = R * 40
        if ortho:
            cam_d.type = "ORTHO"
            cam.location = ctr + d * R * 6
            cam.rotation_euler = (-d).to_track_quat("-Z", "Y").to_euler()
            if abs(d.z) > 0.99:
                cam.rotation_euler = (0, 0, 0)
            bpy.context.view_layer.update()
            right = cam.matrix_world.to_3x3() @ Vector((1, 0, 0))
            upv = cam.matrix_world.to_3x3() @ Vector((0, 1, 0))
            ext_u = max(c.dot(right) for c in corners) - min(c.dot(right) for c in corners)
            ext_v = max(c.dot(upv) for c in corners) - min(c.dot(upv) for c in corners)
            cam_d.ortho_scale = max(ext_u, ext_v * aspect) * 1.14
        else:
            cam_d.type = "PERSP"
            cam_d.lens = 50
            dist = R * 3.0
            for _ in range(4):
                cam.location = ctr + d * dist
                cam.rotation_euler = (-d).to_track_quat("-Z", "Y").to_euler()
                bpy.context.view_layer.update()
                ndc = [world_to_camera_view(sc, cam, c) for c in verts]
                ext = max(max(abs(p.x - 0.5), abs(p.y - 0.5)) for p in ndc) * 2
                dist *= 0.35 + 0.65 * ext / 0.84
        path = out_dir / f"{asset_id}_{view}.png"
        sc.render.filepath = str(path)
        t = time.time()
        bpy.ops.render.render(write_still=True)
        out[view] = {"file": rel(path), "seconds": round(time.time() - t, 1)}
        log(f"preview {view}: {out[view]['seconds']} s")
    sc.render.filepath = "//"
    sheet = out_dir / f"{asset_id}_sheet.png"
    _contact_sheet([out_dir / f"{asset_id}_{v}.png" for v in VIEWS], sheet)
    out["sheet"] = {"file": rel(sheet)}
    for o in render_objs:
        o.matrix_world = saved[o.name]
    return out


def _contact_sheet(paths, out_path: Path) -> None:
    import numpy as np
    tiles = []
    for p in paths:
        img = bpy.data.images.load(str(p))
        w, h = img.size
        a = np.empty(w * h * 4, dtype=np.float32)
        img.pixels.foreach_get(a)
        a = a.reshape(h, w, 4)
        a = a.reshape(h // 2, 2, w // 2, 2, 4).mean(axis=(1, 3))
        tiles.append(a)
        bpy.data.images.remove(img)
    th, tw = tiles[0].shape[:2]
    sheet = np.zeros((th * 2, tw * 2, 4), dtype=np.float32)
    # image rows are bottom-up: put first two views on the top row
    sheet[th:, :tw], sheet[th:, tw:], sheet[:th, :tw], sheet[:th, tw:] = tiles[0], tiles[1], tiles[2], tiles[3]
    sheet[..., 3] = 1.0
    img = bpy.data.images.new("HV_Sheet", tw * 2, th * 2, alpha=False)
    img.pixels.foreach_set(sheet.ravel())
    img.filepath_raw = str(out_path)
    img.file_format = "PNG"
    img.save()
    bpy.data.images.remove(img)


# --------------------------------------------------------------------------------------------------
# Export and re-import
# --------------------------------------------------------------------------------------------------
def export_fbx(objs, path: Path, pivot) -> None:
    p = Vector(pivot)
    saved = {o.name: o.matrix_world.copy() for o in objs}
    for o in objs:
        o.matrix_world = Matrix.Translation(-p) @ o.matrix_world
    bpy.context.view_layer.update()
    _select_only(objs)
    res = bpy.ops.export_scene.fbx(filepath=str(path), **FBX_EXPORT_ARGS)
    for o in objs:
        o.matrix_world = saved[o.name]
    bpy.context.view_layer.update()
    if "FINISHED" not in res:
        raise RuntimeError(f"FBX export failed: {path.name}")


def export_glb(objs, path: Path) -> None:
    _select_only(objs)
    res = bpy.ops.export_scene.gltf(filepath=str(path), **GLTF_EXPORT_ARGS)
    if "FINISHED" not in res:
        raise RuntimeError(f"glTF export failed: {path.name}")


def reimport_check(kind: str, path: Path, expect: dict, tol: float = 0.001) -> dict:
    """Import into an empty scene and compare against expectations captured before export."""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    _COLLS.clear()
    if kind == "fbx":
        bpy.ops.import_scene.fbx(filepath=str(path))
    else:
        bpy.ops.import_scene.gltf(filepath=str(path))
    objs = list(bpy.context.scene.objects)
    meshes = {o.name: o for o in objs if o.type == "MESH"}
    empties = {o.name: o for o in objs if o.type == "EMPTY"}
    res = {"file": rel(path), "problems": []}
    if kind == "fbx":
        for name, e in expect["meshes"].items():
            o = meshes.get(name)
            if o is None:
                res["problems"].append(f"mesh {name} missing")
                continue
            mn, mx = world_bbox([o])
            d = max(max(abs(a - b) for a, b in zip(mn, e["bbox"][0])), max(abs(a - b) for a, b in zip(mx, e["bbox"][1])))
            if d > tol:
                res["problems"].append(f"{name} bbox differs by {d * 1000:.3f} mm")
            t = tri_count(o.data)
            if t != e["triangles"]:
                res["problems"].append(f"{name} triangles {t} != {e['triangles']}")
            mats = sorted(m.name for m in o.data.materials if m)
            if mats != sorted(e["materials"]):
                res["problems"].append(f"{name} materials {mats} != {sorted(e['materials'])}")
            res.setdefault("bbox_delta_mm", {})[name] = round(d * 1000, 4)
            res.setdefault("object_scale", {})[name] = round(o.matrix_world.to_scale().x, 6)
        extra = set(meshes) - set(expect["meshes"])
        if extra:
            res["problems"].append(f"unexpected meshes {sorted(extra)}")
        for name, loc in expect.get("sockets", {}).items():
            o = empties.get(name)
            if o is None:
                res["problems"].append(f"socket {name} missing")
                continue
            d = (o.matrix_world.translation - Vector(loc)).length
            if d > tol:
                res["problems"].append(f"socket {name} offset {d * 1000:.3f} mm")
    else:
        mn, mx = world_bbox(list(meshes.values()))
        d = max(max(abs(a - b) for a, b in zip(mn, expect["bbox"][0])), max(abs(a - b) for a, b in zip(mx, expect["bbox"][1])))
        res["bbox_delta_mm"] = round(d * 1000, 4)
        if d > tol:
            res["problems"].append(f"glb bbox differs by {d * 1000:.3f} mm")
        tris = sum(tri_count(o.data) for o in meshes.values())
        res["triangles"] = tris
        if tris != expect["triangles"]:
            res["problems"].append(f"glb triangles {tris} != {expect['triangles']}")
    res["passed"] = not res["problems"]
    return res


# --------------------------------------------------------------------------------------------------
# Gate bookkeeping
# --------------------------------------------------------------------------------------------------
class Gates:
    def __init__(self):
        self.items = []
        self.warnings = []
        self.errors = []

    def add(self, gate_id: str, passed: bool, details=None, hard: bool = True) -> bool:
        self.items.append({"id": gate_id, "hard": hard, "passed": bool(passed), "details": details})
        if not passed:
            log(("FAIL " if hard else "WARN ") + gate_id + f": {details}")
        return passed

    @property
    def passed(self) -> bool:
        return not self.errors and all(g["passed"] for g in self.items if g["hard"])


NAME_RE = re.compile(r"^SM_HV_[A-Z][A-Za-z0-9]*_[A-Z][A-Za-z0-9]*(?:_[A-Z][A-Za-z0-9]*)*_\d{2}$")


def _check_pivot(chk: dict, objs, gates: Gates) -> None:
    t = chk["type"]
    tol = chk.get("tol", 0.0005)
    if chk.get("part"):
        objs = [o for o in objs if o.name == chk["part"]]
        if not objs:
            gates.add(f"pivot.{t}.{chk['part']}", False, "part not found")
            return
        # measure in the part's own frame (origin = its pivot)
        t_suffix = f".{chk['part']}"
    else:
        t_suffix = ""
    if t in ("min_z", "max_z"):
        mn, mx = world_bbox(objs)
        val = mn.z if t == "min_z" else mx.z
        gates.add(f"pivot.{t}{t_suffix}", abs(val - chk["value"]) <= tol,
                  {"measured": round(val, 6), "expected": chk["value"], "tol": tol})
    elif t == "bound":
        mn, mx = world_bbox(objs)
        i = "xyz".index(chk["axis"])
        val = (mn if chk["side"] == "min" else mx)[i]
        gates.add(f"pivot.bound_{chk['side']}_{chk['axis']}{t_suffix}", abs(val - chk["value"]) <= tol,
                  {"measured": round(val, 6), "expected": chk["value"], "tol": tol})
    elif t == "footprint_center":
        zmax = chk.get("z_max", 0.0005)
        pts = [o.matrix_world @ v.co for o in objs for v in o.data.vertices]
        if chk.get("top"):
            z0 = max(p.z for p in pts)
            foot = [p for p in pts if p.z >= z0 - zmax]
        else:
            z0 = min(p.z for p in pts)
            foot = [p for p in pts if p.z <= z0 + zmax]
        cx = (min(p.x for p in foot) + max(p.x for p in foot)) / 2
        cy = (min(p.y for p in foot) + max(p.y for p in foot)) / 2
        ex = chk.get("xy", (0.0, 0.0))
        gates.add(f"pivot.footprint_center{t_suffix}", abs(cx - ex[0]) <= tol and abs(cy - ex[1]) <= tol,
                  {"footprint_center": [round(cx, 6), round(cy, 6)], "expected": list(ex), "tol": tol,
                   "footprint_size": [round(max(p.x for p in foot) - min(p.x for p in foot), 5),
                                      round(max(p.y for p in foot) - min(p.y for p in foot), 5)]})
    elif t == "material_center":
        pts = []
        for o in objs:
            names = [m.name for m in o.data.materials]
            if chk["material"] not in names:
                continue
            mi = names.index(chk["material"])
            for p in o.data.polygons:
                if p.material_index == mi:
                    pts.extend(o.matrix_world @ o.data.vertices[i].co for i in p.vertices)
        if not pts:
            gates.add(f"pivot.material_center.{chk['material']}", False, "material not found")
            return
        c = [(min(p[i] for p in pts) + max(p[i] for p in pts)) / 2 for i in range(3)]
        ex = chk["expected"]
        axes = chk.get("axes", "XYZ")
        ok = all(abs(c[i] - ex[i]) <= tol for i, a in enumerate("XYZ") if a in axes)
        gates.add(f"pivot.material_center.{chk['material']}", ok,
                  {"measured": _r(c, 6), "expected": list(ex), "axes": axes, "tol": tol})
    else:
        raise ValueError(f"unknown pivot check {t}")


# --------------------------------------------------------------------------------------------------
# Driver
# --------------------------------------------------------------------------------------------------
def _args() -> dict:
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    a = {"previews": True, "samples": None, "out": None}
    i = 0
    while i < len(argv):
        if argv[i] == "--no-previews":
            a["previews"] = False
        elif argv[i] == "--samples":
            a["samples"] = int(argv[i + 1])
            i += 1
        elif argv[i] == "--out":
            a["out"] = Path(argv[i + 1])
            i += 1
        i += 1
    return a


GENERATED_SUFFIXES = (".fbx", ".glb", ".blend", ".blend1", ".png", ".json")


def _clean_out(out_dir: Path) -> None:
    if not out_dir.exists():
        return
    for p in out_dir.rglob("*"):
        if p.is_file() and p.suffix.lower() in GENERATED_SUFFIXES:
            p.unlink()


def build_inputs_hash(script_file: Path) -> dict:
    s = sha256_file(script_file)
    l = sha256_file(Path(__file__))
    return {"script_sha256": s, "library_sha256": l,
            "build_inputs_sha256": hashlib.sha256((s + l + bpy.app.version_string).encode()).hexdigest()}


def run(spec: AssetSpec, script_file: str) -> None:
    """Build, validate, export, preview and document one asset. Exits non-zero if any hard gate fails."""
    t_start = time.time()
    args = _args()
    script_path = Path(script_file).resolve()
    out_dir = args["out"] or (ART_ROOT / spec.asset_id)
    out_dir.mkdir(parents=True, exist_ok=True)
    _clean_out(out_dir)
    gates = Gates()
    started = utc_now()
    objects_report, files, previews, reimports = {}, [], {}, []
    part_info: dict = {}
    timings = {}
    try:
        problems = check_environment()
        gates.add("environment", not problems, problems or f"Blender {bpy.app.version_string}")
        if problems:
            raise RuntimeError("; ".join(problems))
        reset_scene()

        # ---- build all LODs -------------------------------------------------------------------
        t = time.time()
        lods = {0: {}, 1: {}, 2: {}}
        hulls: dict = {}
        sockets: dict = {}
        for lod in (0, 1, 2):
            ctx = Ctx(lod)
            for part in spec.parts:
                render, coll_objs = part.build(ctx)
                nm = part.name if lod == 0 else f"{part.name}_LOD{lod}"
                ob = finalize(render, nm, f"HV_LOD{lod}")
                set_origin(ob, part.pivot)
                lods[lod][part.name] = ob
                if lod == 0:
                    hl = []
                    for i, h in enumerate(_flat(coll_objs)):
                        h = finalize([h], f"UCX_{part.name}_{i:02d}", "HV_Collision", uv=False)
                        set_material(h, None)
                        set_origin(h, part.pivot)
                        hl.append(h)
                    hulls[part.name] = hl
                    sk = []
                    for s in part.sockets:
                        sname, sloc = s[0], s[1]
                        srot = s[2] if len(s) > 2 else (0, 0, 0)
                        e = bpy.data.objects.new(f"SOCKET_{sname}", None)
                        e.empty_display_type = "ARROWS"
                        e.empty_display_size = 0.02
                        coll("HV_Sockets").objects.link(e)
                        e.location = sloc
                        e.rotation_euler = [math.radians(a) for a in srot]
                        sk.append(e)
                    sockets[part.name] = sk
                else:
                    for c in _flat(coll_objs):
                        remove(c)
            for o in list(coll("HV_Build").objects):   # leftovers (should be none)
                remove(o)
        timings["build_s"] = round(time.time() - t, 1)
        bpy.context.view_layer.update()

        # ---- geometry gates -------------------------------------------------------------------
        all_mesh = [o for lod in lods.values() for o in lod.values()] + [h for hl in hulls.values() for h in hl]
        for o in all_mesh:
            objects_report[o.name] = mesh_report(o)
        names_bad = []
        seen = set()
        for part in spec.parts:
            if not NAME_RE.match(part.name):
                names_bad.append(part.name)
            for lod in (1, 2):
                if lods[lod][part.name].name != f"{part.name}_LOD{lod}":
                    names_bad.append(lods[lod][part.name].name)
            for i, h in enumerate(hulls[part.name]):
                if h.name != f"UCX_{part.name}_{i:02d}":
                    names_bad.append(h.name)
            for s in sockets[part.name]:
                if not re.match(r"^SOCKET_[A-Za-z0-9_]+$", s.name) or s.name in seen:
                    names_bad.append(s.name)
                seen.add(s.name)
        for m in bpy.data.materials:
            if m.users and not m.name.startswith("M_HV_"):
                names_bad.append(m.name)
        gates.add("names", not names_bad, {"invalid": names_bad} if names_bad else "all names follow conventions")

        bad_tf = []
        for part in spec.parts:
            for o in [lods[l][part.name] for l in (0, 1, 2)] + hulls[part.name]:
                mw = o.matrix_world
                loc_err = (mw.translation - Vector(part.pivot)).length
                rot_scale_err = max(abs(mw[i][j] - (1.0 if i == j else 0.0)) for i in range(3) for j in range(3))
                if loc_err > 1e-6 or rot_scale_err > 1e-6:
                    bad_tf.append(o.name)
        gates.add("transforms_applied", not bad_tf,
                  {"not_applied": bad_tf} if bad_tf else "rotation 0, scale 1, origin at declared pivot")

        normals_bad = {n: {"inconsistent_normal_edges": r["inconsistent_normal_edges"], "inward_islands": r["inward_islands"]}
                       for n, r in objects_report.items() if r["inconsistent_normal_edges"] or r["inward_islands"]}
        gates.add("normals_outward_consistent", not normals_bad, normals_bad or "all closed islands outward, windings consistent")
        mani = {n: {"non_manifold_edges": r["non_manifold_edges"], "wire_edges": r["wire_edges"],
                    "loose_vertices": r["loose_vertices"], "open_islands": r["open_islands"]} for n, r in objects_report.items()}
        mani_bad = {n: v for n, v in mani.items() if any(v.values())}
        gates.add("manifold_closed_parts", not mani_bad, mani_bad or {n: 0 for n in mani})
        degen = {n: r["degenerate_faces"] for n, r in objects_report.items() if r["degenerate_faces"]}
        gates.add("degenerate_faces", not degen, degen or "none", hard=False)

        uv_bad = {}
        screen_info = {}
        for lod in lods.values():
            for o in lod.values():
                r = objects_report[o.name]
                if not r["uv_layer"] or r["uv_zero_area_faces"] > 0.01 * r["faces"]:
                    uv_bad[o.name] = {"uv_layer": r["uv_layer"], "zero_area": r["uv_zero_area_faces"]}
                info = json.loads(o.get("hv_screen_uv", "[]"))
                if info:
                    screen_info[o.name] = info
                    me = o.data
                    uvl = me.uv_layers.active.data
                    names = [m.name for m in me.materials]
                    idx = {i for i, n in enumerate(names) if n in SCREEN_MATERIALS}
                    us = [uvl[li].uv for p in me.polygons if p.material_index in idx for li in p.loop_indices]
                    lo_u, hi_u = min(u.x for u in us), max(u.x for u in us)
                    lo_v, hi_v = min(u.y for u in us), max(u.y for u in us)
                    if lo_u < -1e-4 or lo_v < -1e-4 or hi_u > 1.0001 or hi_v > 1.0001 or hi_u < 0.999 or hi_v < 0.999:
                        uv_bad[o.name] = {"screen_uv_range": _r([lo_u, lo_v, hi_u, hi_v], 4)}
        gates.add("uvs", not uv_bad, uv_bad or {"uv0": "present on all render meshes", "screen_faces_0_1": screen_info or "n/a"})

        slot_bad = {}
        for lod in lods.values():
            for o in lod.values():
                me = o.data
                if not me.materials or any(m is None for m in me.materials):
                    slot_bad[o.name] = "empty slot"
                    continue
                used = {p.material_index for p in me.polygons}
                if used != set(range(len(me.materials))):
                    slot_bad[o.name] = f"used {sorted(used)} of {len(me.materials)}"
        gates.add("material_slots", not slot_bad, slot_bad or "every slot assigned and used")

        tri_bad = {}
        tris = {}
        for part in spec.parts:
            t0, t1, t2 = (objects_report[lods[l][part.name].name]["triangles"] for l in (0, 1, 2))
            tris[part.name] = {"LOD0": t0, "LOD1": t1, "LOD2": t2, "budget_LOD0": part.tri_budget}
            if t0 > part.tri_budget or not (t0 > t1 > t2):
                tri_bad[part.name] = tris[part.name]
        gates.add("triangle_budget", not tri_bad, tri_bad or tris)
        ratio_warn = {p: v for p, v in tris.items() if v["LOD1"] > 0.75 * v["LOD0"] or v["LOD2"] > 0.6 * v["LOD1"]}
        gates.add("lod_reduction_targets", not ratio_warn,
                  ratio_warn or "LOD1 <= 75% LOD0 and LOD2 <= 60% LOD1", hard=False)

        lod0 = [lods[0][p.name] for p in spec.parts]
        mn, mx = world_bbox(lod0)
        dims = mx - mn
        dims_ok = {}
        for ax, i in (("x", 0), ("y", 1), ("z", 2)):
            lo, hi = spec.expected_dims[ax]
            dims_ok[ax] = {"measured": round(dims[i], 5), "range": [lo, hi], "ok": lo <= dims[i] <= hi}
        gates.add("dimensions", all(v["ok"] for v in dims_ok.values()), dims_ok)

        for chk in spec.pivot_checks:
            _check_pivot(chk, lod0, gates)

        lod_bb_bad = {}
        for part in spec.parts:
            b0 = world_bbox([lods[0][part.name]])
            size = (b0[1] - b0[0]).length
            tol = max(0.002, 0.01 * size)
            for l in (1, 2):
                b = world_bbox([lods[l][part.name]])
                d = max(max(abs(a - c) for a, c in zip(b[0], b0[0])), max(abs(a - c) for a, c in zip(b[1], b0[1])))
                if d > tol:
                    lod_bb_bad[f"{part.name}_LOD{l}"] = {"delta_m": round(d, 5), "tol_m": round(tol, 5)}
        gates.add("lod_bounds_match", not lod_bb_bad, lod_bb_bad or "LOD1/LOD2 bounds within max(2 mm, 1%) of LOD0")

        col_rep = {}
        col_bad = {}
        for part in spec.parts:
            hl = hulls[part.name]
            pb = world_bbox([lods[0][part.name]])
            info = {"count": len(hl), "convex": [], "inside_render_bounds": []}
            for h in hl:
                cv = is_convex(h)
                hb = world_bbox([h])
                inside = all(hb[0][i] >= pb[0][i] - 0.005 and hb[1][i] <= pb[1][i] + 0.005 for i in range(3))
                info["convex"].append(cv)
                info["inside_render_bounds"].append(inside)
                if not cv or not inside or objects_report[h.name]["non_manifold_edges"]:
                    col_bad[h.name] = {"convex": cv, "inside": inside}
            if part.needs_collision and spec.interactive and not hl:
                col_bad[part.name] = "interactive part has no UCX collision"
            col_rep[part.name] = info
        gates.add("collision", not col_bad, col_bad or col_rep)

        # ---- export ---------------------------------------------------------------------------
        t = time.time()
        expect = {}
        for part in spec.parts:
            p = Vector(part.pivot)
            for l in (0, 1, 2):
                ob = lods[l][part.name]
                objs = [ob] + (hulls[part.name] + sockets[part.name] if l == 0 else [])
                path = out_dir / f"{ob.name}.fbx"
                export_fbx(objs, path, part.pivot)
                mnl, mxl = world_bbox([ob])
                e = {"meshes": {ob.name: {"bbox": [list(mnl - p), list(mxl - p)],
                                          "triangles": tri_count(ob.data),
                                          "materials": [m.name for m in ob.data.materials]}}}
                if l == 0:
                    for h in hulls[part.name]:
                        hm, hx = world_bbox([h])
                        e["meshes"][h.name] = {"bbox": [list(hm - p), list(hx - p)], "triangles": tri_count(h.data), "materials": []}
                    e["sockets"] = {s.name: list(s.matrix_world.translation - p) for s in sockets[part.name]}
                expect[str(path)] = ("fbx", e)
        glb = out_dir / f"{spec.asset_id}.glb"
        export_glb(lod0, glb)
        expect[str(glb)] = ("glb", {"bbox": [list(mn), list(mx)], "triangles": sum(tri_count(o.data) for o in lod0)})
        timings["export_s"] = round(time.time() - t, 1)

        # ---- part info for metadata (captured before the scene is reset) ----------------------
        for part in spec.parts:
            ob = lods[0][part.name]
            bmn, bmx = world_bbox([ob])
            part_info[part.name] = {
                "ue_asset_path": part.ue_path,
                "pivot_assembly_m": _r(part.pivot),
                "pivot": part.pivot_note,
                "bounds_assembly_m": {"min": _r(bmn), "max": _r(bmx)},
                "dimensions_m": dict(zip("xyz", _r(bmx - bmn))),
                "triangles": tris[part.name],
                "material_slots": [m.name for m in ob.data.materials],
                "collision_hulls": len(hulls[part.name]),
                "sockets": {s.name: {"location_rel_pivot_m": _r(s.matrix_world.translation - Vector(part.pivot)),
                                     "rotation_deg": _r([math.degrees(a) for a in s.rotation_euler], 3)}
                            for s in sockets[part.name]},
                "files": {"LOD0": f"{part.name}.fbx", "LOD1": f"{part.name}_LOD1.fbx", "LOD2": f"{part.name}_LOD2.fbx"},
                "screen_uv_groups": json.loads(ob.get("hv_screen_uv", "[]")),
            }

        # ---- save .blend (export state; LOD1/2 + collision hidden in viewport) -----------------
        for cname in ("HV_LOD1", "HV_LOD2", "HV_Collision"):
            coll(cname).hide_render = True
            coll(cname).hide_viewport = True
        if "HV_Build" in bpy.data.collections:
            bpy.data.collections.remove(bpy.data.collections["HV_Build"])
        blend = out_dir / f"{spec.asset_id}.blend"
        bpy.context.scene.render.filepath = "//"
        bpy.ops.wm.save_as_mainfile(filepath=str(blend), compress=True, relative_remap=True, copy=True)
        for cname in ("HV_LOD1", "HV_LOD2", "HV_Collision"):
            coll(cname).hide_viewport = False

        # ---- previews -------------------------------------------------------------------------
        if args["previews"]:
            t = time.time()
            mats = {}
            for part in spec.parts:
                if part.preview_matrix is not None:
                    ob = lods[0][part.name]
                    mats[ob.name] = part.preview_matrix @ ob.matrix_world
            previews = render_previews(lod0, out_dir / "previews", spec.asset_id,
                                       args["samples"] or spec.preview_samples, mats)
            timings["previews_s"] = round(time.time() - t, 1)
        gates.add("previews", (not args["previews"]) or all((REPO_ROOT / v["file"]).exists() for v in previews.values()),
                  previews or "skipped (--no-previews)", hard=args["previews"])

        # ---- export existence + re-import ----------------------------------------------------
        t = time.time()
        missing = [rel(Path(p)) for p in expect if not Path(p).exists() or Path(p).stat().st_size == 0]
        missing += [rel(blend)] if not blend.exists() else []
        gates.add("exports_exist", not missing, missing or "all FBX/GLB/.blend files written")
        for p, (kind, e) in expect.items():
            reimports.append(reimport_check(kind, Path(p), e))
        bad = [r for r in reimports if not r["passed"]]
        gates.add("reimport_clean", not bad, bad or {r["file"]: r.get("bbox_delta_mm") for r in reimports})
        scales = {k: v for r in reimports for k, v in r.get("object_scale", {}).items()}
        gates.add("fbx_units_centimetres", all(abs(s - 0.01) < 1e-6 for s in scales.values()),
                  "FBX geometry stored in cm (Blender re-import applies 0.01 to reach metres)" if scales else "n/a")
        timings["reimport_s"] = round(time.time() - t, 1)
    except Exception as exc:  # fail loudly, but still write the report
        gates.errors.append(f"{type(exc).__name__}: {exc}")
        gates.errors.append(traceback.format_exc())
        log(traceback.format_exc())

    # ---- path-leak scan, reports ---------------------------------------------------------------
    leak_tokens = {str(REPO_ROOT).lower(), str(REPO_ROOT).replace("\\", "/").lower()}
    leaks = []
    for p in sorted(out_dir.rglob("*")):
        if p.is_file() and p.suffix.lower() in (".fbx", ".glb", ".png", ".blend"):
            data = p.read_bytes().lower()
            if any(tok.encode("utf-8") in data for tok in leak_tokens):
                leaks.append(rel(p))
    gates.add("no_local_paths_in_outputs", not leaks, leaks or "no absolute repository path embedded in outputs")

    for p in sorted(out_dir.rglob("*")):
        if p.is_file() and p.suffix.lower() in (".fbx", ".glb", ".blend", ".png"):
            files.append({"path": rel(p), "bytes": p.stat().st_size, "sha256": sha256_file(p)})
    hashes = build_inputs_hash(script_path)
    finished = utc_now()
    timings["total_s"] = round(time.time() - t_start, 1)
    validation = {
        "asset_id": spec.asset_id, "generated_utc": finished, "passed": gates.passed,
        "blender_version": bpy.app.version_string, "library_version": LIB_VERSION,
        "gates": gates.items, "errors": gates.errors, "objects": objects_report,
        "reimport": reimports, "timings_s": timings,
    }
    (out_dir / "validation.json").write_text(json.dumps(validation, indent=2), encoding="utf-8")
    primary = spec.parts[0]
    metadata = {
        "schema_version": "1.0.0",
        "asset_id": spec.asset_id,
        "asset_name": spec.asset_name,
        "asset_type": "3d_model",
        "source_type": "original",
        "source_url": "",
        "creator": CREATOR,
        "license_id": LICENSE_ID,
        "license_url": "",
        "attribution_required": False,
        "attribution_text": "",
        "commercial_use_allowed": True,
        "modifications": "None. Generated entirely by the generator script below; no external geometry, textures or fonts.",
        "date_verified_utc": finished,
        "date_acquired_utc": started,
        "local_source_file": rel(out_dir / f"{spec.asset_id}.blend"),
        "ue_asset_path": primary.ue_path,
        "verification_notes": (f"Validation {'PASSED' if gates.passed else 'FAILED'} ({sum(g['passed'] for g in gates.items)}/"
                               f"{len(gates.items)} gates; see validation.json). Original HOLOSPHERE design; no brand marks or text logos; "
                               "markings are procedural geometry. UE import test pending (Blender re-import verified)."),
        # ---- extra fields --------------------------------------------------------------------
        "description": spec.description,
        "category": spec.category,
        "interactive": spec.interactive,
        "dimensions_m": dict(zip("xyz", _r(dims))) if part_info else None,
        "bounds_m": {"min": _r(mn), "max": _r(mx)} if part_info else None,
        "optical_axis": "+X (beam travels +X), +Z up" if spec.optical_axis_height_m is not None else None,
        "optical_axis_height_m": spec.optical_axis_height_m,
        "optical_notes": spec.optical_notes,
        "parts": part_info,
        "triangles": {k: v["triangles"] for k, v in part_info.items()},
        "material_slots": sorted({m for v in part_info.values() for m in v["material_slots"]}),
        "material_definitions": {m: MATERIALS[m] for m in sorted({m for v in part_info.values() for m in v["material_slots"]})},
        "collision_hull_count": sum(v["collision_hulls"] for v in part_info.values()),
        "pivot_description": {k: v["pivot"] for k, v in part_info.items()},
        "lod_strategy": "Authored LODs (ADR-002, no Nanite dependence): LOD1/LOD2 rebuilt by the generator with fewer "
                        "segments, fewer bevels and no fine details; separate FBX files.",
        "units_and_axes": "Blender metres, scale 1.0, +Z up, +X forward. FBX stores centimetres (1 m = 100 UE units). "
                          "UE mapping: (X, -Y, Z) * 100.",
        "simplifications": spec.simplifications,
        "files": files,
        "previews": previews,
        "generator": {"script": rel(script_path), "library": rel(Path(__file__)), "library_version": LIB_VERSION,
                      "blender_version": bpy.app.version_string, **hashes},
        "export_settings": {"fbx": {k: (sorted(v) if isinstance(v, set) else v) for k, v in FBX_EXPORT_ARGS.items()},
                            "gltf": GLTF_EXPORT_ARGS},
        "validation": {"passed": gates.passed, "report": rel(out_dir / "validation.json")},
        **spec.extra_metadata,
    }
    (out_dir / "metadata.json").write_text(json.dumps(metadata, indent=2), encoding="utf-8")
    log(f"{spec.asset_id}: {'PASSED' if gates.passed else 'FAILED'} in {timings.get('total_s')} s")
    if not gates.passed:
        for g in gates.items:
            if g["hard"] and not g["passed"]:
                log(f"  failed gate {g['id']}")
        sys.exit(1)
