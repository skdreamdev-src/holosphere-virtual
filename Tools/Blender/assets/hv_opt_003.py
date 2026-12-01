"""HV_OPT_003 - Adjustable Lens Mount (pilot asset).

Original HOLOSPHERE design: family carriage base, tapered blade upright, concentric lens cell with a knurled
clocking ring (engraved 10-degree scale), top locking thumb-knob and a 50.8 mm biconvex lens on the optical axis.
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import hv_lib as hv  # noqa: E402

H = hv.BENCH_AXIS_HEIGHT
R_O, R_SEAT, R_LIP = 0.038, 0.0262, 0.0236   # cell outer, lens seat, rear retaining lip
LENS_R, LENS_TC, LENS_TE = 0.0254, 0.0075, 0.0025
ADJ = dict(a0=-0.0175, a1=-0.0095, r_in=0.0245, r_out=0.0400)


def lens_profile(n: int):
    sag = (LENS_TC - LENS_TE) / 2
    rs = (LENS_R ** 2 + sag ** 2) / (2 * sag)          # spherical surface radius
    ac = -LENS_TC / 2 + rs
    front = [(ac - math.sqrt(rs ** 2 - (LENS_R * i / n) ** 2), LENS_R * i / n) for i in range(n + 1)]
    back = [(-a, r) for a, r in reversed(front)]
    return front + back


def build(ctx: hv.Ctx):
    objs = hv.bench_base(ctx)

    # tapered blade upright (stays below the lens bore at z = H - R_SEAT)
    objs.append(hv.blade_upright(ctx, 0.011, 0.096, 0.050, 0.034, 0.014, 0.0,
                                 window=(0.030, 0.066, 0.016) if ctx.lod < 2 else None))

    # fixed lens cell (lathe about +X through the optical axis)
    c = 0.0009 if ctx.lod < 2 else 0.0
    cell = hv.lathe([(-0.009, R_SEAT), (-0.009, R_O - c), (-0.009 + c, R_O), (0.009 - c, R_O), (0.009, R_O - c),
                     (0.009, R_LIP), (0.006, R_LIP), (0.006, R_SEAT)],
                    ctx.seg(64, 16), "M_HV_GraphiteAnodized", "X", (0, 0, H), "cell")
    if ctx.fine:
        # rear-face crosshair index ticks and an amber clocking index on the cell rim (12 o'clock)
        rear = hv.surface_frame((0.009, 0, H), (1, 0, 0))
        cell = hv.engrave(cell, hv.radial_tick_polys(4, 0.0362, lambda i: 0.0300, 0.0006), rear, 0.0004)
        idx = hv.cylinder_ticks("X", (0, 0, H), R_O, [180.0], [(-0.0086, -0.0040)], 0.0011, 0.0004)
        cell = hv.boolean(cell, idx, face_mat="M_HV_MarkingAmber")
    objs.append(cell)

    # knurled clocking (adjustment) ring in front of the cell
    a0, a1, ri, ro = ADJ["a0"], ADJ["a1"], ADJ["r_in"], ADJ["r_out"]
    prof = [(a0, ri), (a0, ro - c), (a0 + c, ro), (a1 - c, ro), (a1, ro - c), (a1, ri)]
    if ctx.fine:
        knurl = lambda i, k, r: r - 0.0007 if (i in (2, 3) and k % 2) else r  # noqa: E731
        adj = hv.lathe(prof, 180, "M_HV_GraphiteAnodized", "X", (0, 0, H), "adj", radial_fn=knurl)
        front = hv.surface_frame((a0, 0, H), (-1, 0, 0))
        ticks = hv.radial_tick_polys(36, 0.0385, lambda i: 0.0350 if i % 9 == 0 else (0.0358 if i % 3 == 0 else 0.0366),
                                     0.0005, a0_deg=90.0)
        digits = []
        for txt, (u, v) in (("0", (0.0, 0.0300)), ("9", (0.0300, 0.0)), ("18", (0.0, -0.0300)), ("27", (-0.0300, 0.0))):
            digits += hv.seven_seg(txt, 0.0022, u, v - 0.0011, align="center")
        adj = hv.engrave(adj, ticks + digits, front, 0.00035)
    else:
        adj = hv.lathe(prof, ctx.seg(64, 16), "M_HV_GraphiteAnodized", "X", (0, 0, H), "adj")
    objs.append(adj)

    # lens (optical centre exactly on the axis at x = 0)
    objs.append(hv.lathe(lens_profile((10, 5, 2)[ctx.lod]), ctx.seg(64, 16), "M_HV_CoatedGlass", "X", (0, 0, H), "lens"))

    # locking boss + thumb knob on top of the cell
    zb0, zb1 = H + R_O - 0.004, H + R_O + 0.0035
    boss = hv.box((0.012, 0.013, zb1 - zb0), (0, 0, (zb0 + zb1) / 2), "M_HV_GraphiteAnodized", "boss")
    objs.append(hv.bevel(boss, ctx.bevel(0.0010), ctx.bevel_segments))
    objs.append(hv.cylinder(0.0021, zb1 - 0.001, zb1 + 0.0045, ctx.seg(16, 8), "M_HV_InstrumentGray", "Z", (0, 0, 0), "stem"))
    k0, k1, kr = zb1 + 0.0045, zb1 + 0.0125, 0.0065
    kc = 0.0008 if ctx.lod < 2 else 0.0
    kprof = [(k0, 0.0), (k0, kr - kc), (k0 + kc, kr), (k1 - kc, kr), (k1, kr - kc), (k1, 0.0)]
    if ctx.fine:
        knob = hv.lathe(kprof, 48, "M_HV_MattePolymer", "Z", (0, 0, 0), "knob",
                        radial_fn=lambda i, k, r: r - 0.0005 if (i in (2, 3) and k % 2) else r)
    else:
        knob = hv.lathe(kprof, ctx.seg(24, 8), "M_HV_MattePolymer", "Z", (0, 0, 0), "knob")
    objs.append(knob)
    if ctx.medium:
        objs.append(hv.cylinder(0.0020, k1 - 0.0003, k1 + 0.0002, ctx.seg(16, 8), "M_HV_MarkingAmber", "Z", (0, 0, 0), "cap"))

    hulls = []
    if ctx.lod == 0:
        hulls = [
            hv.hull_from_points(hv.hull_box((0.080, 0.100, 0.012), (0, 0, 0.006)), "c_base"),
            hv.hull_from_points([hv.Vector((x, y * w, z)) for x in (-0.007, 0.007)
                                 for z, w in ((0.012, 0.025), (0.096, 0.017)) for y in (-1, 1)], "c_blade"),
            hv.hull_from_points(hv.hull_cyl(0.0400, a0, 0.009, "X", (0, 0, H), 16), "c_cell"),
            hv.hull_from_points(hv.hull_box((0.013, 0.013, k1 + 0.0002 - zb0), (0, 0, (zb0 + k1 + 0.0002) / 2)), "c_knob"),
        ]
    return objs, hulls


SPEC = hv.AssetSpec(
    asset_id="HV_OPT_003",
    asset_name="Adjustable Lens Mount",
    category="bench_instrument",
    description="Precision virtual lens holder: family carriage base with two locating slots, tapered blade upright, "
                "concentric lens cell with a knurled clocking ring (engraved 10-degree scale, amber index), top locking "
                "thumb-knob and a 50.8 mm biconvex lens centred on the optical axis.",
    parts=[hv.Part(
        name="SM_HV_Lens_AdjustableMount_01",
        build=build,
        ue_path="/Game/OpticalComponents/Lenses/SM_HV_Lens_AdjustableMount_01",
        pivot_note="Bottom-centre of the carriage base (sits on the bench carriage socket). Optical centre at +0.125 m Z.",
        sockets=[("OpticalCenter", (0.0, 0.0, H))],
        tri_budget=20000,
    )],
    expected_dims={"x": (0.078, 0.082), "y": (0.098, 0.102), "z": (0.170, 0.185)},
    pivot_checks=[
        {"type": "min_z", "value": 0.0},
        {"type": "footprint_center", "xy": (0.0, 0.0)},
        {"type": "material_center", "material": "M_HV_CoatedGlass", "expected": (0.0, 0.0, H), "tol": 0.0002},
    ],
    interactive=True,
    optical_notes={
        "component_types": ["lens.thin"],
        "optical_element": "Biconvex lens, 50.8 mm diameter, 7.5 mm centre / 2.5 mm edge thickness, centred at (0, 0, 0.125) m.",
        "optical_center_socket": "SOCKET_OpticalCenter",
        "scientific_note": "Lens curvature is illustrative only. The simulator's focal length is a component parameter "
                           "and is not derived from this mesh.",
    },
    simplifications=["Clocking-ring scale is decorative (10-degree ticks); it is not linked to a solver parameter.",
                     "Single static mesh: the clocking ring and knob are not separate movable parts."],
)

if __name__ == "__main__":
    hv.run(SPEC, __file__)
