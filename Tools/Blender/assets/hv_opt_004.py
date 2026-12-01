"""HV_OPT_004 - Plane Mirror Mount (adjustable, kinematic-style; original design).

Round mirror cell floating on three kinematic balls in front of a fixed rear disc carried by the family blade.
Two rear adjuster drums (engraved 20-division scales, knurled knobs) sit at +/-45 degrees from the top.
The reflecting surface of the 50.8 mm mirror lies exactly in the x = 0 plane on the optical axis, so rotating the
component about its pivot's Z axis keeps the beam hit point fixed.
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import hv_lib as hv  # noqa: E402

H = hv.BENCH_AXIS_HEIGHT
ADJ = [(s * 0.030 * math.sin(math.radians(45)), H + 0.030 * math.cos(math.radians(45))) for s in (-1, 1)]
BALLS = ADJ + [(0.0, H - 0.030)]


def build(ctx: hv.Ctx):
    objs = hv.bench_base(ctx)
    objs.append(hv.blade_upright(ctx, 0.011, H - 0.028, 0.050, 0.034, 0.010, 0.017,
                                 window=(0.030, 0.066, 0.016) if ctx.lod < 2 else None))
    seg = ctx.seg(64, 16)
    c = 0.0009 if ctx.lod < 2 else 0.0

    # fixed rear disc
    rear = hv.lathe([(0.012, 0.0), (0.012, 0.042 - c), (0.012 + c, 0.042), (0.022 - c, 0.042), (0.022, 0.042 - c), (0.022, 0.0)],
                    seg, "M_HV_GraphiteAnodized", "X", (0, 0, H), "rear")
    if ctx.fine:
        back = hv.surface_frame((0.022, 0, H), (1, 0, 0))
        rear = hv.engrave(rear, hv.radial_tick_polys(12, 0.040, lambda i: 0.036 if i % 3 == 0 else 0.038, 0.0006), back, 0.0004)
    objs.append(rear)

    # mirror cell (front lip retains the substrate)
    cell = hv.lathe([(-0.003, 0.0240), (-0.003, 0.036 - c), (-0.003 + c, 0.036), (0.009 - c, 0.036), (0.009, 0.036 - c),
                     (0.009, 0.010), (0.007, 0.010), (0.007, 0.0256), (-0.0012, 0.0256), (-0.0012, 0.0240)],
                    seg, "M_HV_GraphiteAnodized", "X", (0, 0, H), "cell")
    if ctx.fine:
        front = hv.surface_frame((-0.003, 0, H), (-1, 0, 0))
        cell = hv.engrave(cell, hv.radial_tick_polys(4, 0.0345, lambda i: 0.0290, 0.0007), front, 0.0004)
    objs.append(cell)
    objs.append(hv.cylinder(0.0254, 0.0001, 0.0061, seg, "M_HV_CoatedGlass", "X", (0, 0, H), "substrate"))
    objs.append(hv.cylinder(0.0250, -0.0002, 0.0002, seg, "M_HV_MirrorCoating", "X", (0, 0, H), "coating"))

    # kinematic balls between cell and rear disc
    nb = (5, 3, 2)[ctx.lod]
    ball = [(0.002 * math.sin(math.pi * (i / nb - 0.5)), 0.002 * math.cos(math.pi * (i / nb - 0.5))) for i in range(nb + 1)]
    ball = [(-0.002, 0.0)] + ball[1:-1] + [(0.002, 0.0)]
    for y, z in BALLS:
        objs.append(hv.lathe(ball, ctx.seg(16, 6), "M_HV_InstrumentGray", "X", (0.0105, y, z), "ball"))

    # adjuster drums + knurled knobs (axes parallel to X behind the rear disc)
    for y, z in ADJ:
        drum = hv.lathe([(0.0215, 0.0), (0.0215, 0.0085), (0.0270, 0.0085), (0.0270, 0.0)], ctx.seg(32, 10),
                        "M_HV_InstrumentGray", "X", (0, y, z), "drum")
        if ctx.fine:
            angles = [18.0 * i for i in range(20)]
            ranges = [(0.0225, 0.0262 if i % 5 == 0 else 0.0245) for i in range(20)]
            drum = hv.boolean(drum, hv.cylinder_ticks("X", (0, y, z), 0.0085, angles, ranges, 0.0005, 0.0003),
                              face_mat="M_HV_MarkingDark")
        objs.append(drum)
        kc = 0.0007 if ctx.lod < 2 else 0.0
        kp = [(0.0268, 0.0), (0.0268, 0.0075), (0.0400 - kc, 0.0075), (0.0400, 0.0075 - kc), (0.0400, 0.0)]
        if ctx.fine:
            knob = hv.lathe(kp, 48, "M_HV_MattePolymer", "X", (0, y, z), "knob",
                            radial_fn=lambda i, k, r: r - 0.0005 if (i in (1, 2) and k % 2) else r)
        else:
            knob = hv.lathe(kp, ctx.seg(24, 8), "M_HV_MattePolymer", "X", (0, y, z), "knob")
        objs.append(knob)
        if ctx.medium:
            objs.append(hv.box((0.0012, 0.0010, 0.0028), (0.0225, y, z + 0.0090), "M_HV_MarkingAmber", "drum_idx"))

    hulls = []
    if ctx.lod == 0:
        hulls = [
            hv.hull_from_points(hv.hull_box((0.080, 0.100, 0.012), (0, 0, 0.006)), "c_base"),
            hv.hull_from_points([hv.Vector((x, y * w, z)) for x in (0.012, 0.022)
                                 for z, w in ((0.012, 0.025), (H - 0.028, 0.017)) for y in (-1, 1)], "c_blade"),
            hv.hull_from_points(hv.hull_cyl(0.042, -0.003, 0.022, "X", (0, 0, H), 16), "c_head"),
            hv.hull_from_points(hv.hull_box((0.0185, 0.0594, 0.0170), (0.0308, 0.0, ADJ[0][1])), "c_knobs"),
        ]
    return objs, hulls


SPEC = hv.AssetSpec(
    asset_id="HV_OPT_004",
    asset_name="Plane Mirror Mount",
    category="bench_instrument",
    description="Adjustable plane-mirror mount: 50.8 mm front-surface mirror in a round cell on three kinematic balls, "
                "fixed rear disc on the family blade upright, two rear adjuster drums with engraved 20-division scales "
                "and knurled knobs. Reflecting surface in the x = 0 plane, normal -X.",
    parts=[hv.Part(
        name="SM_HV_Mirror_PlaneMount_01",
        build=build,
        ue_path="/Game/OpticalComponents/Mirrors/SM_HV_Mirror_PlaneMount_01",
        pivot_note="Bottom-centre of the carriage base. Mirror surface centre at (0, 0, 0.125) m, normal -X.",
        sockets=[("OpticalSurface", (0.0, 0.0, H))],
        tri_budget=20000,
    )],
    expected_dims={"x": (0.078, 0.082), "y": (0.098, 0.102), "z": (0.160, 0.172)},
    pivot_checks=[
        {"type": "min_z", "value": 0.0},
        {"type": "footprint_center", "xy": (0.0, 0.0)},
        {"type": "material_center", "material": "M_HV_MirrorCoating", "expected": (0.0, 0.0, H), "tol": 0.0002},
    ],
    interactive=True,
    optical_notes={
        "component_types": ["mirror.plane"],
        "optical_surface": "Front-surface coating, diameter 50 mm, plane x = 0, normal -X (rotate the component about Z to fold the beam).",
        "scientific_note": "Reflectivity is a solver parameter; the adjuster scales are decorative.",
    },
    simplifications=["Tip/tilt adjusters are static geometry; tilt the component in UE.", "No springs modelled."],
)

if __name__ == "__main__":
    hv.run(SPEC, __file__)
