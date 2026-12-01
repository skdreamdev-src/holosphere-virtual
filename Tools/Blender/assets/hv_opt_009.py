"""HV_OPT_009 - Iris Aperture Mount (extra bench component; reuses the mount family).

Annular graphite housing on the family base and blade, twelve curved iris leaves (staggered, visible through the
40 mm bore, forming a ~17 mm opening as modelled), engraved diameter scale on the front face and a radial
actuation lever with an amber tip.
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import hv_lib as hv  # noqa: E402
from mathutils import Vector  # noqa: E402

H = hv.BENCH_AXIS_HEIGHT
R_IN, R_OUT, HX = 0.020, 0.038, 0.0065
LEVER_DEG = 60.0          # in the front-face frame (u = -Y, v = +Z)


def leaf_poly(theta0, n):
    def centre(t):
        r = 0.029 - 0.0195 * t
        a = theta0 + 1.2 * t
        return Vector((r * math.cos(a), r * math.sin(a)))
    left, right = [], []
    for i in range(n + 1):
        t = i / n
        p = centre(t)
        d = (centre(min(1.0, t + 0.01)) - centre(max(0.0, t - 0.01))).normalized()
        nrm = Vector((-d.y, d.x))
        w = (0.011 - 0.006 * t) / 2
        left.append(tuple(p + nrm * w))
        right.append(tuple(p - nrm * w))
    return left + right[::-1]


def build(ctx: hv.Ctx):
    objs = hv.bench_base(ctx)
    objs.append(hv.blade_upright(ctx, 0.011, H - R_OUT + 0.006, 0.050, 0.032, 0.012, 0.0,
                                 window=(0.030, 0.064, 0.015) if ctx.lod < 2 else None))
    seg = ctx.seg(64, 16)
    c = 0.0009 if ctx.lod < 2 else 0.0
    housing = hv.lathe([(-HX, R_IN + c), (-HX, R_OUT - c), (-HX + c, R_OUT), (HX - c, R_OUT), (HX, R_OUT - c),
                        (HX, R_IN + c), (HX - c, R_IN), (-HX + c, R_IN)], seg, "M_HV_GraphiteAnodized", "X", (0, 0, H), "housing")
    if ctx.fine:
        fr = hv.surface_frame((-HX, 0, H), (-1, 0, 0), (0, 0, 1))
        ticks = hv.radial_tick_polys(9, 0.0355, lambda i: 0.0305 if i % 4 == 0 else 0.0325, 0.0005, a0_deg=100.0, span_deg=-80.0)
        digits = []
        for txt, ang in (("2", 100.0), ("10", 60.0), ("36", 20.0)):
            a = math.radians(ang)
            digits += hv.seven_seg(txt, 0.0025, 0.0258 * math.cos(a), 0.0258 * math.sin(a) - 0.00125, align="center")
        housing = hv.engrave(housing, ticks + digits, fr, 0.0003)
    objs.append(housing)
    # iris leaves (staggered in x so no two are coplanar)
    if ctx.lod < 2:
        n_leaf = 12 if ctx.lod == 0 else 6
        for i in range(n_leaf):
            th = 2 * math.pi * i / n_leaf
            x0 = -0.0021 + i * (0.0042 / (n_leaf - 1))
            leaf = hv.prism(leaf_poly(th, (8, 4)[ctx.lod]), x0, x0 + 0.0003, "M_HV_GraphiteAnodized", "YZ", "leaf")
            objs.append(hv.move(leaf, (0, 0, H)))
    else:
        objs.append(hv.tube(0.0085, R_IN + 0.001, -0.0005, 0.0005, ctx.seg(32, 12), "M_HV_GraphiteAnodized", "X", (0, 0, H), "leaves"))
    # actuation lever through the rim, amber tip
    a = math.radians(LEVER_DEG)
    d = Vector((0.0, -math.cos(a), math.sin(a)))
    rot = Vector((0, 0, 1)).rotation_difference(d).to_matrix().to_4x4()
    lever = hv.cylinder(0.0018, R_OUT - 0.004, R_OUT + 0.012, ctx.seg(12, 6), "M_HV_InstrumentGray", "Z", (0, 0, 0), "lever")
    tip = hv.lathe([(R_OUT + 0.0105, 0.0), (R_OUT + 0.0105, 0.0035), (R_OUT + 0.0165, 0.0035), (R_OUT + 0.0175, 0.0025),
                    (R_OUT + 0.0175, 0.0)], ctx.seg(16, 8), "M_HV_MarkingAmber", "Z", (0, 0, 0), "tip")
    for o in (lever, tip):
        hv.xform(o, hv.Matrix.Translation((0, 0, H)) @ rot)
    objs += [lever, tip]

    hulls = []
    if ctx.lod == 0:
        lp = [Vector((0, 0, H)) + d * (R_OUT - 0.002) + Vector(o) for o in ((0.004, 0.004, 0), (-0.004, -0.004, 0), (0.004, -0.004, 0), (-0.004, 0.004, 0))]
        lp += [Vector((0, 0, H)) + d * (R_OUT + 0.0175) + Vector(o) for o in ((0.004, 0.004, 0), (-0.004, -0.004, 0), (0.004, -0.004, 0), (-0.004, 0.004, 0))]
        hulls = [
            hv.hull_from_points(hv.hull_box((0.080, 0.100, 0.012), (0, 0, 0.006)), "c_base"),
            hv.hull_from_points([Vector((x, y * w, z)) for x in (-0.006, 0.006)
                                 for z, w in ((0.012, 0.025), (H - R_OUT + 0.006, 0.016)) for y in (-1, 1)], "c_blade"),
            hv.hull_from_points(hv.hull_cyl(R_OUT, -HX, HX, "X", (0, 0, H), 16), "c_housing"),
            hv.hull_from_points(lp, "c_lever"),
        ]
    return objs, hulls


SPEC = hv.AssetSpec(
    asset_id="HV_OPT_009",
    asset_name="Iris Aperture Mount",
    category="bench_instrument",
    description="Adjustable iris diaphragm: annular graphite housing (76 mm) on the family base and blade, twelve curved "
                "staggered iris leaves visible through the 40 mm bore, engraved diameter scale and a radial actuation "
                "lever with amber tip.",
    parts=[hv.Part(
        name="SM_HV_Aperture_IrisMount_01",
        build=build,
        ue_path="/Game/OpticalComponents/Apertures/SM_HV_Aperture_IrisMount_01",
        pivot_note="Bottom-centre of the carriage base. Iris centre at (0, 0, 0.125) m.",
        sockets=[("OpticalCenter", (0.0, 0.0, H))],
        tri_budget=20000,
    )],
    expected_dims={"x": (0.078, 0.082), "y": (0.098, 0.102), "z": (0.163, 0.180)},
    pivot_checks=[
        {"type": "min_z", "value": 0.0},
        {"type": "footprint_center", "xy": (0.0, 0.0)},
    ],
    interactive=True,
    optical_notes={
        "component_types": ["aperture.circular"],
        "modelled_opening_diameter_mm": 17,
        "scientific_note": "The iris opening in the mesh is fixed (~17 mm). The solver aperture radius is the "
                           "aperture.circular parameter; the lever and scale are visual cues only.",
    },
    simplifications=["Iris leaves are static; the opening does not animate with the parameter.",
                     "LOD2 replaces the leaves with a single annulus."],
)

if __name__ == "__main__":
    hv.run(SPEC, __file__)
