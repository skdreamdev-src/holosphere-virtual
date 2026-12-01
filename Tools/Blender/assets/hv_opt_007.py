"""HV_OPT_007 - SLM Virtual Instrument (spatial light modulator abstraction; no real-brand resemblance).

Original HOLOSPHERE design: octagonal graphite head carried in a tilting yoke on the family base, ceramic front
bezel with 1 mm fiducial ticks framing a 15.36 x 8.64 mm active area (UV0 0-1 for a phase-mask render target),
rear driver module with fins, cyan status strip and amber activity dot.
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import hv_lib as hv  # noqa: E402

H = hv.BENCH_AXIS_HEIGHT
HX0, HX1 = -0.012, 0.020          # head housing front/back (x)
HY, HZ = 0.036, 0.030             # head half width / half height
AW, AH = 0.01536, 0.00864         # active area (1920 x 1080 at 8 um pitch, illustrative)
ACTIVE_X = -0.0130                # active face plane
ARM_Y0, ARM_Y1 = 0.040, 0.048


def build(ctx: hv.Ctx):
    objs = hv.bench_base(ctx, notches=False)

    # yoke arms with rounded tops around the tilt axis (Y) at z = H
    n = ctx.seg(12, 4)
    arm_poly = [(-0.013, 0.011), (0.013, 0.011), (0.010, H)] + \
               [(0.010 * math.cos(math.pi * i / n), H + 0.010 * math.sin(math.pi * i / n)) for i in range(1, n)] + [(-0.010, H)]
    for s in (-1, 1):
        arm = hv.prism(arm_poly, s * ARM_Y0, s * ARM_Y1, "M_HV_GraphiteAnodized", "XZ", "arm")
        arm = hv.bevel(arm, ctx.bevel(0.0010), ctx.bevel_segments)
        if ctx.fine:
            fr = hv.surface_frame((0, s * ARM_Y1, H), (0, s, 0), (0, 0, 1))
            # tilt scale: 13 ticks every 5 degrees on the lower arc (stays inside the arm outline)
            ticks = hv.radial_tick_polys(13, 0.0125, lambda i: 0.0098 if i % 3 == 0 else 0.0108, 0.0005,
                                         a0_deg=-120.0, span_deg=60.0)
            arm = hv.engrave(arm, ticks, fr, 0.0004)
        objs.append(arm)
        # tilt-lock knob on the outer face (lathe along Y; negative axial values point to -Y)
        a0, a1, r = s * ARM_Y1, s * (ARM_Y1 + 0.010), 0.0085
        c = s * 0.0008 if ctx.lod < 2 else 0.0
        prof = [(a0, 0.0), (a0, r), (a1 - c, r), (a1, r - abs(c)), (a1, 0.0)]
        if ctx.fine:
            knob = hv.lathe(prof, 40, "M_HV_MattePolymer", "Y", (0, 0, H), "knob",
                            radial_fn=lambda i, k, rr: rr - 0.0005 if (i in (1, 2) and k % 2) else rr)
        else:
            knob = hv.lathe(prof, ctx.seg(24, 8), "M_HV_MattePolymer", "Y", (0, 0, H), "knob")
        objs.append(knob)
        if ctx.medium:
            objs.append(hv.box((0.0012, 0.0008, 0.0060), (0, s * (ARM_Y1 + 0.0102), H + 0.0040), "M_HV_MarkingAmber", "knob_idx"))
    objs.append(hv.cylinder(0.0050, -ARM_Y0 - 0.0005, ARM_Y0 + 0.0005, ctx.seg(20, 8), "M_HV_InstrumentGray", "Y", (0, 0, H), "axle"))

    # head housing: chamfered (octagonal) section extruded along X
    sect = hv.chamfer_poly(hv.rrect(2 * HY, 2 * HZ, 0, 0, 0, H), 0.008)
    head = hv.prism(sect, HX0, HX1, "M_HV_GraphiteAnodized", "YZ", "head")
    head = hv.bevel(head, ctx.bevel(0.0012), ctx.bevel_segments)
    g, ins = hv.status_strip((0.004, 0.0, H + HZ), (0, 0, 1), (0, 1, 0), 0.036, 0.0030, ctx)
    if g is not None:
        head = hv.boolean(head, [g])
    objs += [head, ins]
    objs.append(hv.cylinder(0.0018, H + HZ - 0.001, H + HZ + 0.0003, ctx.seg(12, 6), "M_HV_EmissiveAmber", "Z", (0.004, 0.023, 0), "dot"))

    # ceramic bezel with fiducial ticks
    bez = hv.prism(hv.rrect(0.056, 0.044, 0.003, ctx.seg(4, 2), 0, H), -0.0135, HX0 + 0.0005, "M_HV_CoolWhiteCeramic", "YZ", "bezel")
    bez = hv.bevel(bez, ctx.bevel(0.0005), 1)
    win = hv.prism(hv.rrect(0.0182, 0.0118, 0.0006, 2, 0, H), -0.015, HX0 + 0.002, None, "YZ", "win")
    bez = hv.boolean(bez, [win])
    if ctx.fine:
        fr = hv.surface_frame((-0.0135, 0, H), (-1, 0, 0), (0, 0, 1))
        polys = []
        for i in range(-7, 8):          # 1 mm ticks along top and bottom edges
            ln = 0.0022 if i % 5 == 0 else 0.0012
            for v0, sgn in ((0.0072, 1), (-0.0072, -1)):
                polys.append(hv.rrect(0.0003, ln, 0, 0, i * 0.001, v0 + sgn * ln / 2))
        for j in range(-4, 5):          # 1 mm ticks along the sides
            ln = 0.0022 if j % 5 == 0 else 0.0012
            for u0, sgn in ((0.0105, 1), (-0.0105, -1)):
                polys.append(hv.rrect(ln, 0.0003, 0, 0, u0 + sgn * ln / 2, j * 0.001))
        bez = hv.engrave(bez, polys, fr, 0.0003, "M_HV_MarkingDark")
    objs.append(bez)
    chip = hv.box((0.0010, 0.0180, 0.0116), (-0.0123, 0, H), "M_HV_OpticalBlack", "chip")
    active = hv.box((0.0002, AW, AH), (ACTIVE_X + 0.0001, 0, H), "M_HV_OpticalBlack", "active")
    hv.assign_faces(active, "M_HV_SLMActiveArea", (-1, 0, 0))
    objs += [chip, active]

    # rear driver module with horizontal fins
    drv = hv.box((0.021, 0.060, 0.044), (0.0300, 0, H), "M_HV_GraphiteAnodized", "driver")
    objs.append(hv.bevel(drv, ctx.bevel(0.0012), ctx.bevel_segments))
    nf = 7 if ctx.lod < 2 else 4
    for i in range(nf):
        z = H - 0.018 + i * (0.036 / (nf - 1))
        objs.append(hv.box((0.0125, 0.056, 0.0016 if ctx.lod < 2 else 0.003), (0.0455, 0, z), "M_HV_InstrumentGray", "fin"))

    hulls = []
    if ctx.lod == 0:
        hulls = [hv.hull_from_points(hv.hull_box((0.080, 0.100, 0.012), (0, 0, 0.006)), "c_base")]
        for s in (-1, 1):
            hulls.append(hv.hull_from_points(hv.hull_box((0.026, 0.018, H + 0.010 - 0.011),
                                                         (0, s * 0.049, (H + 0.010 + 0.011) / 2)), "c_arm"))
        hulls.append(hv.hull_from_points(hv.hull_box((0.0655, 2 * HY, 2 * HZ), ((0.052 - 0.0135) / 2, 0, H)), "c_head"))
    return objs, hulls


SPEC = hv.AssetSpec(
    asset_id="HV_OPT_007",
    asset_name="SLM Virtual Instrument",
    category="bench_instrument",
    description="Virtual phase-only spatial light modulator: octagonal graphite head in a tilting yoke on the family base, "
                "ceramic bezel with 1 mm fiducial ticks around a 15.36 x 8.64 mm active area (render-target face), rear "
                "driver module with fins, cyan status strip and amber activity dot.",
    parts=[hv.Part(
        name="SM_HV_Modulator_SLM_01",
        build=build,
        ue_path="/Game/OpticalComponents/Modulators/SM_HV_Modulator_SLM_01",
        pivot_note="Bottom-centre of the carriage base. Active area centre at (-0.013, 0, 0.125) m, facing -X.",
        sockets=[("ActiveArea", (ACTIVE_X, 0.0, H))],
        tri_budget=20000,
    )],
    expected_dims={"x": (0.088, 0.096), "y": (0.112, 0.120), "z": (0.150, 0.162)},
    pivot_checks=[
        {"type": "min_z", "value": 0.0},
        {"type": "footprint_center", "xy": (0.0, 0.0)},
        {"type": "material_center", "material": "M_HV_SLMActiveArea", "expected": (ACTIVE_X, 0.0, H), "tol": 0.0002},
    ],
    interactive=True,
    optical_notes={
        "component_types": ["modulator.phase"],
        "active_area_m": [AW, AH],
        "active_area_material": "M_HV_SLMActiveArea (UV0 spans 0-1; u = viewer's right (-Y), v = +Z)",
        "active_face_normal": "-X (faces the incoming beam)",
        "scientific_note": "Pixel count, pitch and phase range are solver parameters (modulator.phase). The 1920 x 1080 "
                           "x 8 um active-area size is illustrative and not tied to any commercial device.",
    },
    simplifications=["Yoke tilt is not a separate movable part; tilt the whole component in UE if needed.",
                     "No ribbon cable or connectors (virtual-only scope)."],
)

if __name__ == "__main__":
    hv.run(SPEC, __file__)
