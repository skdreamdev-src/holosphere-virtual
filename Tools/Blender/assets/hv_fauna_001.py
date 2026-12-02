"""HV_FAUNA_001 - Holographic wild world: dinosaurs and wild animals for the chamber's 3D hologram display.

Original, procedural models (Project-Original), at real-world size in metres, +X = the animal's facing direction,
+Z up, feet on z = 0. Creatures are built from joint skeletons with Blender's Skin modifier (closed, manifold
bodies) plus closed primitives for horns, frills, plates, ears, tusks and wings. In Unreal they are drawn with the
translucent hologram material inside the glass sphere, scaled to fit (an illustrative display, not a computed
hologram). Lower LODs are decimated copies so their bounds match LOD0.

Parts: T. rex, sauropod, triceratops, stegosaurus, pterosaur, elephant, giraffe, palm, fern, acacia, and a floating
terrain island (40 m) with a smoking volcano and rocks. preview_matrix places them as in the chamber display.
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import bmesh  # noqa: E402
import bpy  # noqa: E402
import hv_lib as hv  # noqa: E402
from mathutils import Euler, Matrix, Vector  # noqa: E402

FAUNA, FLORA, TERRAIN = "M_HV_HoloFauna", "M_HV_HoloFlora", "M_HV_HoloTerrain"
LOD_RATIO = (1.0, 0.5, 0.3)
UE_DIR = "/Game/Environments/ResearchLaboratory/Chamber/Hologram/"

# Diorama layout (metres on the island; the Unreal actor uses the same placements from lab_layout.json).
LAYOUT = {
    "SM_HV_Holo_Terrain_01": ((0, 0, 0), 0),
    "SM_HV_Holo_Sauropod_01": ((-2, -6, 0), 15),
    "SM_HV_Holo_TRex_01": ((7, -1, 0), 200),
    "SM_HV_Holo_Triceratops_01": ((1, 7, 0), -30),
    "SM_HV_Holo_Stegosaurus_01": ((-8, -3, 0), -60),
    "SM_HV_Holo_Elephant_01": ((11, -10, 0), 135),
    "SM_HV_Holo_Giraffe_01": ((14, -3, 0), 160),
    "SM_HV_Holo_Pterosaur_01": ((3, 2, 14), 40),
    "SM_HV_Holo_Palm_01": ((-12, -9, 0), 0),
    "SM_HV_Holo_Fern_01": ((4, -8, 0), 0),
    "SM_HV_Holo_Acacia_01": ((11, 6, 0), 0),
}


class Skel:
    """Joint skeleton for the Skin modifier: joints (x, y, z, radius) and edges."""

    def __init__(self):
        self.j, self.e = [], []

    def chain(self, pts, start=None):
        prev, idx = start, []
        for p in pts:
            self.j.append(p)
            i = len(self.j) - 1
            if prev is not None:
                self.e.append((prev, i))
            prev = i
            idx.append(i)
        return idx

    def limbs(self, attach, pts):
        """A pair of limbs mirrored in Y, each attached to joint `attach`."""
        for side in (1, -1):
            self.chain([(x, side * y, z, r) for (x, y, z, r) in pts], start=attach)

    def build(self, name, mat, subdiv=2):
        me = bpy.data.meshes.new(name)
        me.from_pydata([(p[0], p[1], p[2]) for p in self.j], self.e, [])
        ob = bpy.data.objects.new(name, me)
        hv._link(ob)
        m = ob.modifiers.new("skin", "SKIN")
        m.branch_smoothing = 0.5
        d = me.skin_vertices[0].data
        for i, p in enumerate(self.j):
            d[i].radius = (p[3], p[3])
        d[0].use_root = True
        s = ob.modifiers.new("sub", "SUBSURF")
        s.levels = subdiv
        s.render_levels = subdiv
        hv.set_material(ob, mat)
        ob = hv.apply_modifiers(ob)
        return closed(ob, min(p[3] for p in self.j))


def nonmanifold(ob):
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    n = sum(1 for e in bm.edges if not e.is_manifold)
    bm.free()
    return n


def closed(ob, finest):
    """Skin junctions can leave a tiny hole: merge, fill and recalc; if still open, voxel-remesh to a closed surface."""
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
    bmesh.ops.holes_fill(bm, edges=[e for e in bm.edges if e.is_boundary], sides=0)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(ob.data)
    bm.free()
    if nonmanifold(ob):
        size = max(ob.dimensions)
        r = ob.modifiers.new("remesh", "REMESH")
        r.mode = "VOXEL"
        r.voxel_size = max(finest * 0.6, size / 160.0)
        ob = hv.apply_modifiers(ob)
        tris = sum(len(p.vertices) - 2 for p in ob.data.polygons)
        if tris > 10000:
            d = ob.modifiers.new("dec", "DECIMATE")
            d.ratio = 10000.0 / tris
            d.use_collapse_triangulate = True
            ob = hv.apply_modifiers(ob)
        hv.log(f"{ob.name}: skin junction left a hole; voxel remesh to a closed surface ({nonmanifold(ob)} open edges left)")
    return ob


def ellipsoid(name, c, size, rot, mat, ctx):
    bm = bmesh.new()
    bmesh.ops.create_uvsphere(bm, u_segments=ctx.seg(20, 10), v_segments=ctx.seg(12, 6), radius=1.0)
    m = Matrix.Translation(c) @ Euler([math.radians(a) for a in rot]).to_matrix().to_4x4() @ Matrix.Diagonal((size[0], size[1], size[2], 1.0))
    bmesh.ops.transform(bm, matrix=m, verts=bm.verts)
    return hv.obj_from_bm(bm, name, mat)


def cone(name, base, tip, r0, r1, mat, ctx):
    base, tip = Vector(base), Vector(tip)
    d = tip - base
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=ctx.seg(12, 6), radius1=r0, radius2=max(r1, r0 * 0.05), depth=d.length)
    q = Vector((0, 0, 1)).rotation_difference(d.normalized())
    m = Matrix.Translation(base) @ q.to_matrix().to_4x4() @ Matrix.Translation((0, 0, d.length / 2))
    bmesh.ops.transform(bm, matrix=m, verts=bm.verts)
    return hv.obj_from_bm(bm, name, mat)


def solid(ob, thick):
    s = ob.modifiers.new("sol", "SOLIDIFY")
    s.thickness = thick
    s.offset = 0.0
    s.use_rim = True
    s.use_even_offset = True
    ob = hv.apply_modifiers(ob)
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(ob.data)
    bm.free()
    return ob


def leaf(name, base, azim, elev, length, width, droop, mat, ctx, thick=0.03):
    n = max(4, ctx.seg(10, 4))
    a, e = math.radians(azim), math.radians(elev)
    fwd = Vector((math.cos(a) * math.cos(e), math.sin(a) * math.cos(e), math.sin(e)))
    side = Vector((-math.sin(a), math.cos(a), 0.0))
    bm = bmesh.new()
    rows = []
    for i in range(n + 1):
        t = i / n
        p = Vector(base) + fwd * (length * t) + Vector((0.0, 0.0, -droop * t * t))
        w = max(0.02, width * math.sin(math.pi * min(1.0, 0.1 + 0.9 * t)) * (1.0 - 0.5 * t))
        rows.append((bm.verts.new(p - side * (w / 2)), bm.verts.new(p + side * (w / 2))))
    for i in range(n):
        bm.faces.new((rows[i][0], rows[i][1], rows[i + 1][1], rows[i + 1][0]))
    return solid(hv.obj_from_bm(bm, name, mat), thick)


def plate(name, pts, z, mat, thick):
    """Flat closed polygon (x, y) at height z, solidified."""
    bm = bmesh.new()
    vs = [bm.verts.new((x, y, z)) for x, y in pts]
    bm.faces.new(vs)
    return solid(hv.obj_from_bm(bm, name, mat), thick)


def finish(objs, ctx, ground=True):
    """Decimate per LOD and put the lowest point on z = 0 (creatures stand on the island)."""
    out = []
    for ob in objs:
        thin = any(k in ob.name for k in ("leaf", "frond", "wing"))  # thin solids: fewer segments per LOD instead
        if ctx.lod and not thin:
            d = ob.modifiers.new("dec", "DECIMATE")
            d.ratio = LOD_RATIO[ctx.lod]
            d.use_collapse_triangulate = True
            ob = hv.apply_modifiers(ob)
            bm = bmesh.new()
            bm.from_mesh(ob.data)
            bmesh.ops.recalc_face_normals(bm, faces=bm.faces)  # thin leaves can flip when decimated
            bm.to_mesh(ob.data)
            bm.free()
        out.append(ob)
    if ground:
        zmin = min((ob.matrix_world @ v.co).z for ob in out for v in ob.data.vertices)
        for ob in out:
            hv.move(ob, (0, 0, -zmin))
    return out, []


# --- dinosaurs -----------------------------------------------------------------------------------------------------

def build_trex(ctx):
    s = Skel()
    tail = s.chain([(-6.6, 0, 2.3, 0.07), (-5.0, 0, 2.7, 0.25), (-3.5, 0, 3.05, 0.45), (-2.0, 0, 3.35, 0.7)])
    hip = s.chain([(-0.8, 0, 3.45, 0.95)], start=tail[-1])[0]
    body = s.chain([(0.6, 0, 3.25, 1.0), (1.6, 0, 3.45, 0.78), (2.35, 0, 3.95, 0.58), (3.0, 0, 4.3, 0.66), (3.9, 0, 4.25, 0.5), (4.6, 0, 4.05, 0.32)], start=hip)
    s.chain([(3.3, 0, 3.85, 0.38), (4.0, 0, 3.75, 0.26), (4.5, 0, 3.72, 0.16)], start=body[3])   # lower jaw
    s.limbs(hip, [(-0.6, 0.55, 3.0, 0.6), (-0.1, 0.62, 1.95, 0.38), (-0.85, 0.6, 0.75, 0.2), (-0.35, 0.6, 0.16, 0.16), (0.45, 0.6, 0.1, 0.1)])
    s.limbs(body[0], [(1.25, 0.45, 2.85, 0.13), (1.6, 0.55, 2.5, 0.08), (1.9, 0.55, 2.35, 0.05)])
    return finish([s.build("trex_body", FAUNA)], ctx)


def build_sauropod(ctx):
    s = Skel()
    tail = s.chain([(-11.0, 0, 2.2, 0.1), (-8.0, 0, 3.7, 0.42), (-5.0, 0, 5.1, 0.9)])
    hip = s.chain([(-2.5, 0, 5.7, 1.4)], start=tail[-1])[0]
    body = s.chain([(0.0, 0, 5.9, 1.75), (2.5, 0, 6.3, 1.45), (4.5, 0, 7.6, 0.82), (6.0, 0, 9.6, 0.56), (7.0, 0, 11.3, 0.42), (7.6, 0, 12.0, 0.4), (8.5, 0, 11.9, 0.22)], start=hip)
    s.limbs(hip, [(-2.5, 1.0, 5.0, 0.85), (-2.4, 1.05, 2.8, 0.6), (-2.4, 1.05, 0.55, 0.55)])
    s.limbs(body[1], [(2.5, 0.95, 5.3, 0.75), (2.6, 1.0, 2.9, 0.55), (2.65, 1.0, 0.5, 0.5)])
    return finish([s.build("sauropod_body", FAUNA)], ctx)


def build_triceratops(ctx):
    s = Skel()
    tail = s.chain([(-4.2, 0, 1.25, 0.08), (-3.0, 0, 1.65, 0.3)])
    hip = s.chain([(-1.5, 0, 2.15, 0.88)], start=tail[-1])[0]
    body = s.chain([(0.0, 0, 2.25, 1.08), (1.3, 0, 2.05, 0.92), (2.1, 0, 1.85, 0.62), (2.8, 0, 1.75, 0.62), (3.8, 0, 1.35, 0.27)], start=hip)
    s.limbs(hip, [(-1.5, 0.7, 1.6, 0.46), (-1.4, 0.75, 0.85, 0.33), (-1.3, 0.75, 0.3, 0.3)])
    s.limbs(body[1], [(1.3, 0.75, 1.45, 0.38), (1.35, 0.8, 0.75, 0.28), (1.4, 0.8, 0.27, 0.26)])
    objs = [s.build("trike_body", FAUNA),
            ellipsoid("trike_frill", (2.45, 0, 2.45), (0.22, 1.35, 1.15), (0, -32, 0), FAUNA, ctx)]
    for y in (0.36, -0.36):
        objs.append(cone("trike_brow_horn", (3.0, y, 2.15), (4.05, y * 1.15, 2.75), 0.13, 0.02, FAUNA, ctx))
    objs.append(cone("trike_nose_horn", (3.55, 0, 1.75), (3.85, 0, 2.15), 0.09, 0.015, FAUNA, ctx))
    return finish(objs, ctx)


def build_stegosaurus(ctx):
    s = Skel()
    spine = [(-4.3, 0, 1.45, 0.06), (-3.0, 0, 2.05, 0.3), (-1.2, 0, 3.05, 0.9), (0.0, 0, 2.95, 0.95), (1.2, 0, 2.25, 0.7), (2.0, 0, 1.6, 0.36), (2.7, 0, 1.25, 0.28), (3.2, 0, 1.05, 0.15)]
    idx = s.chain(spine)
    s.limbs(idx[2], [(-1.2, 0.6, 2.45, 0.42), (-1.1, 0.65, 1.25, 0.29), (-1.0, 0.65, 0.3, 0.26)])
    s.limbs(idx[4], [(1.2, 0.55, 1.75, 0.31), (1.25, 0.6, 0.95, 0.23), (1.3, 0.6, 0.25, 0.21)])
    objs = [s.build("stego_body", FAUNA)]

    def back_z(x):
        for (x0, _, z0, r0), (x1, _, z1, r1) in zip(spine, spine[1:]):
            if x0 <= x <= x1:
                t = (x - x0) / (x1 - x0)
                return z0 + (z1 - z0) * t + (r0 + (r1 - r0) * t) * 0.85
        return spine[-1][2]
    for k, x in enumerate([-3.2, -2.6, -2.0, -1.4, -0.8, -0.2, 0.4, 1.0, 1.6]):
        h = 0.35 + 0.55 * math.exp(-((x + 0.8) / 1.6) ** 2)
        y = 0.13 if k % 2 == 0 else -0.13
        objs.append(ellipsoid("stego_plate", (x, y, back_z(x) + h * 0.55), (0.32 * (0.6 + h), 0.035, h * 0.6), (0, 8, 0), FAUNA, ctx))
    for y in (0.12, -0.12):
        objs.append(cone("stego_spike", (-3.9, y, 1.7), (-4.3, y * 6, 2.3), 0.07, 0.01, FAUNA, ctx))
        objs.append(cone("stego_spike", (-3.5, y, 1.85), (-3.8, y * 6, 2.55), 0.07, 0.01, FAUNA, ctx))
    return finish(objs, ctx)


def build_pterosaur(ctx):
    s = Skel()
    s.chain([(-0.6, 0, 0.0, 0.1), (0.0, 0, 0.05, 0.2), (0.5, 0, 0.1, 0.15), (0.9, 0, 0.3, 0.09), (1.2, 0, 0.42, 0.12), (2.0, 0, 0.35, 0.03)])
    objs = [s.build("ptero_body", FAUNA),
            cone("ptero_crest", (1.15, 0, 0.5), (0.45, 0, 0.85), 0.07, 0.01, FAUNA, ctx)]
    for side in (1, -1):
        pts = [(0.35, 0.12), (0.15, 1.6), (0.05, 3.0), (-0.35, 2.6), (-0.4, 1.4), (-0.5, 0.15)]
        if side < 0:
            pts = [(x, -y) for x, y in reversed(pts)]
        objs.append(plate("ptero_wing", pts, 0.05, FAUNA, 0.03))
    return finish(objs, ctx, ground=False)


# --- wild animals --------------------------------------------------------------------------------------------------

def build_elephant(ctx):
    s = Skel()
    tail = s.chain([(-2.85, 0, 1.9, 0.05), (-2.4, 0, 2.4, 0.12)])
    hip = s.chain([(-1.5, 0, 2.45, 1.1)], start=tail[-1])[0]
    body = s.chain([(0.0, 0, 2.55, 1.35), (1.2, 0, 2.65, 1.1), (2.2, 0, 2.75, 0.85), (2.8, 0, 2.25, 0.36), (3.0, 0, 1.45, 0.26), (2.95, 0, 0.75, 0.18), (3.15, 0, 0.35, 0.12)], start=hip)
    s.limbs(hip, [(-1.4, 0.7, 1.65, 0.52), (-1.4, 0.7, 0.85, 0.46), (-1.4, 0.7, 0.45, 0.45)])
    s.limbs(body[1], [(1.2, 0.7, 1.65, 0.52), (1.2, 0.7, 0.85, 0.46), (1.2, 0.7, 0.45, 0.45)])
    objs = [s.build("elephant_body", FAUNA)]
    for y in (0.95, -0.95):
        objs.append(ellipsoid("elephant_ear", (1.95, y, 2.75), (0.14, 0.75, 0.95), (0, 0, 20 if y > 0 else -20), FAUNA, ctx))
        objs.append(cone("elephant_tusk", (2.75, y * 0.36, 1.95), (3.75, y * 0.42, 2.25), 0.1, 0.02, FAUNA, ctx))
    return finish(objs, ctx)


def build_giraffe(ctx):
    s = Skel()
    tail = s.chain([(-1.3, 0, 1.8, 0.04), (-1.0, 0, 2.6, 0.06)])
    body = s.chain([(-0.9, 0, 2.65, 0.45), (0.0, 0, 2.85, 0.55), (0.8, 0, 3.05, 0.5), (1.0, 0, 3.45, 0.32), (1.4, 0, 4.45, 0.22), (1.7, 0, 5.2, 0.18), (2.0, 0, 5.35, 0.2), (2.5, 0, 5.2, 0.12)], start=tail[-1])
    s.limbs(body[0], [(-0.8, 0.3, 2.35, 0.16), (-0.8, 0.3, 1.25, 0.1), (-0.8, 0.3, 0.1, 0.09)])
    s.limbs(body[2], [(0.8, 0.3, 2.55, 0.16), (0.8, 0.3, 1.35, 0.1), (0.8, 0.3, 0.1, 0.09)])
    objs = [s.build("giraffe_body", FAUNA)]
    for y in (0.08, -0.08):
        objs.append(cone("giraffe_ossicone", (1.95, y, 5.5), (1.9, y * 1.5, 5.8), 0.035, 0.03, FAUNA, ctx))
    return finish(objs, ctx)


# --- plants and terrain --------------------------------------------------------------------------------------------

def build_palm(ctx):
    s = Skel()
    s.chain([(0, 0, 0.3, 0.35), (0.5, 0, 3.0, 0.3), (1.2, 0, 6.0, 0.25), (1.6, 0, 9.0, 0.22)])
    objs = [s.build("palm_trunk", FLORA), ellipsoid("palm_crown", (1.6, 0, 9.1), (0.45, 0.45, 0.35), (0, 0, 0), FLORA, ctx)]
    for k in range(8):
        objs.append(leaf("palm_frond", (1.6, 0, 9.15), k * 45 + 10, 25 - (k % 2) * 12, 4.2, 0.9, 2.2, FLORA, ctx))
    return finish(objs, ctx)


def build_fern(ctx):
    objs = [ellipsoid("fern_base", (0, 0, 0.12), (0.25, 0.25, 0.14), (0, 0, 0), FLORA, ctx)]
    for k in range(9):
        objs.append(leaf("fern_leaf", (0, 0, 0.15), k * 40, 55 + (k % 3) * 8, 1.5, 0.32, 0.7, FLORA, ctx, thick=0.02))
    return finish(objs, ctx)


def build_acacia(ctx):
    s = Skel()
    trunk = s.chain([(0, 0, 0.25, 0.3), (0.2, 0, 2.5, 0.22)])
    for tip in ((-1.6, 0.3, 4.6), (1.7, -0.2, 4.9), (0.2, 1.1, 4.7), (0.3, -1.2, 4.5)):
        s.chain([((0.2 + tip[0]) / 2, tip[1] / 2, 3.6, 0.13), (tip[0], tip[1], tip[2], 0.08)], start=trunk[-1])
    objs = [s.build("acacia_trunk", FLORA),
            ellipsoid("acacia_canopy", (0.1, 0, 5.2), (3.6, 3.0, 0.55), (0, 0, 10), FLORA, ctx),
            ellipsoid("acacia_canopy", (-1.6, 0.4, 4.95), (1.8, 1.5, 0.4), (0, 0, 0), FLORA, ctx),
            ellipsoid("acacia_canopy", (1.8, -0.3, 5.0), (1.9, 1.6, 0.4), (0, 0, 0), FLORA, ctx)]
    return finish(objs, ctx)


VOLCANO = (-9.0, 7.0)


def island_height(x, y):
    r = math.hypot(x, y)
    rim = max(0.0, min(1.0, (r - 13.0) / 7.0))
    hills = (0.6 * math.sin(0.21 * x + 0.3) * math.cos(0.17 * y) + 0.35 * math.sin(0.43 * y + 1.1)) * rim * rim * (3 - 2 * rim)
    d = math.hypot(x - VOLCANO[0], y - VOLCANO[1])
    v = 0.0
    if d < 7.5:
        v = 11.0 * (1.0 - d / 7.5) ** 1.25
        if d < 1.6:
            v = 11.0 * (1.0 - 1.6 / 7.5) ** 1.25 - (1.6 - d) * 1.4  # crater
    return max(hills, 0.0) + v


def build_terrain(ctx):
    R, rings, segs = 20.0, ctx.seg(40, 12), ctx.seg(104, 28)
    bm = bmesh.new()
    centre = bm.verts.new((0, 0, island_height(0, 0)))
    ring_v = []
    for k in range(1, rings + 1):
        r = R * k / rings
        ring_v.append([bm.verts.new((r * math.cos(2 * math.pi * i / segs), r * math.sin(2 * math.pi * i / segs),
                                     island_height(r * math.cos(2 * math.pi * i / segs), r * math.sin(2 * math.pi * i / segs)))) for i in range(segs)])
    under = [(0.97, -0.9), (0.8, -2.2), (0.5, -3.7), (0.22, -4.9)]   # floating-island underside
    for f, z in under:
        ring_v.append([bm.verts.new((R * f * math.cos(2 * math.pi * i / segs), R * f * math.sin(2 * math.pi * i / segs), z)) for i in range(segs)])
    bottom = bm.verts.new((0, 0, -5.4))
    for i in range(segs):
        bm.faces.new((centre, ring_v[0][i], ring_v[0][(i + 1) % segs]))
    for a, b in zip(ring_v, ring_v[1:]):
        for i in range(segs):
            bm.faces.new((a[i], b[i], b[(i + 1) % segs], a[(i + 1) % segs]))
    for i in range(segs):
        bm.faces.new((ring_v[-1][(i + 1) % segs], ring_v[-1][i], bottom))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    objs = [hv.obj_from_bm(bm, "island", TERRAIN)]
    for k, (x, y, sz) in enumerate([(-5, -12, 1.0), (8, 10, 0.8), (-15, 1, 1.2), (15, 9, 0.9), (-1, 14, 0.7)]):
        objs.append(ellipsoid("rock", (x, y, island_height(x, y) + sz * 0.35), (sz * 1.3, sz, sz * 0.7), (0, 0, k * 37), TERRAIN, ctx))
    top = 11.0 * (1.0 - 1.6 / 7.5) ** 1.25
    for k, (dz, sz) in enumerate([(1.6, 1.3), (3.4, 1.8), (5.6, 2.3), (8.2, 2.7)]):
        objs.append(ellipsoid("smoke", (VOLCANO[0] + 0.8 * k, VOLCANO[1] - 0.5 * k, top + dz), (sz, sz * 0.85, sz * 0.7), (0, 0, 0), TERRAIN, ctx))
    return finish(objs, ctx, ground=False)


def part(name, build, note, budget=20000):
    loc, yaw = LAYOUT[name]
    return hv.Part(name=name, build=build, ue_path=UE_DIR + name, pivot_note=note, tri_budget=budget, needs_collision=False,
                   preview_matrix=Matrix.Translation(loc) @ Matrix.Rotation(math.radians(yaw), 4, "Z"))


SPEC = hv.AssetSpec(
    asset_id="HV_FAUNA_001",
    asset_name="Holographic Wild World",
    category="prop",
    description="Dinosaurs (T. rex, sauropod, triceratops, stegosaurus, pterosaur), wild animals (elephant, giraffe), plants "
                "(palm, fern, acacia) and a floating 40 m terrain island with a smoking volcano, at real size, for the "
                "illustrative 3D hologram display inside the central chamber's glass sphere.",
    parts=[
        part("SM_HV_Holo_TRex_01", build_trex, "Feet on z = 0; faces +X; ~12 m long, ~5 m tall."),
        part("SM_HV_Holo_Sauropod_01", build_sauropod, "Feet on z = 0; faces +X; ~20 m long, head ~12 m high."),
        part("SM_HV_Holo_Triceratops_01", build_triceratops, "Feet on z = 0; faces +X; ~8 m long."),
        part("SM_HV_Holo_Stegosaurus_01", build_stegosaurus, "Feet on z = 0; faces +X; ~8 m long with back plates."),
        part("SM_HV_Holo_Pterosaur_01", build_pterosaur, "Body at the origin (flying); faces +X; ~6 m wingspan."),
        part("SM_HV_Holo_Elephant_01", build_elephant, "Feet on z = 0; faces +X; ~3.4 m at the shoulder."),
        part("SM_HV_Holo_Giraffe_01", build_giraffe, "Feet on z = 0; faces +X; ~5.6 m tall."),
        part("SM_HV_Holo_Palm_01", build_palm, "Trunk base on z = 0; ~10 m tall."),
        part("SM_HV_Holo_Fern_01", build_fern, "Base on z = 0; ~1.5 m."),
        part("SM_HV_Holo_Acacia_01", build_acacia, "Trunk base on z = 0; ~6 m tall, flat canopy."),
        part("SM_HV_Holo_Terrain_01", build_terrain, "Island top centre at the origin (flat within 13 m, 40 m across); volcano at (-9, 7); underside to z = -5.4."),
    ],
    expected_dims={"x": (39.0, 41.0), "y": (39.0, 41.0), "z": (18.0, 30.0)},
    pivot_checks=[{"type": "min_z", "value": 0.0, "part": n} for n in
                  ("SM_HV_Holo_TRex_01", "SM_HV_Holo_Sauropod_01", "SM_HV_Holo_Triceratops_01", "SM_HV_Holo_Stegosaurus_01",
                   "SM_HV_Holo_Elephant_01", "SM_HV_Holo_Giraffe_01", "SM_HV_Holo_Palm_01", "SM_HV_Holo_Fern_01", "SM_HV_Holo_Acacia_01")]
                 + [{"type": "footprint_center", "xy": (0.0, 0.0), "part": "SM_HV_Holo_Terrain_01"}],
    interactive=False,
    optical_axis_height_m=None,
    optical_notes={"display": "Illustrative 3D hologram display only; these models never enter a calculation.",
                   "layout_m": {k: list(v[0]) + [v[1]] for k, v in LAYOUT.items()}},
    simplifications=["Stylised low-detail creatures from skin-modifier skeletons; no eyes, teeth, scales or rigging.",
                     "Volcano smoke and rocks are closed primitives on the terrain mesh."],
    preview_samples=24,
)

if __name__ == "__main__":
    hv.run(SPEC, __file__)
