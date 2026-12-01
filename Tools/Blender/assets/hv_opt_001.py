"""HV_OPT_001 - Optical Bench Rail System: 1.2 m rail segment + carriage (two meshes).

Original HOLOSPHERE profile: wide mounting flange, waisted web with side grooves, chamfered head with a
central key channel. A 5 mm engraved scale (cm numerals) runs along the operator-side (-Y) flange; the
carriage carries an amber pointer down to it. The carriage top is the shared instrument interface: two
locating pins at y = +/-0.032 m engage the slots of every bench instrument base.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import hv_lib as hv  # noqa: E402

L = 1.2                 # rail length (m)
CAP = 0.008             # end cap thickness
RAIL_TOP = 0.045        # rail top surface (carriage datum)
CAR_TOP = 0.061         # carriage top surface = instrument base plane
SCALE_X0 = -0.590       # scale zero
SCALE_Y_EDGE = -0.0478  # scale ticks start at the flange outer edge


def mirror_u(right):
    """Right half (u >= 0) listed top-to-bottom or bottom-to-top -> full symmetric polygon."""
    return right + [(-u, v) for u, v in reversed(right)]


def rail_profile(lod):
    if lod >= 2:
        return mirror_u([(0.050, 0.0), (0.050, 0.008), (0.030, 0.008), (0.030, 0.030), (0.035, 0.030), (0.035, RAIL_TOP)])[::-1]
    right = [(0.0485, 0.0), (0.050, 0.0015), (0.050, 0.0065), (0.0485, 0.008), (0.030, 0.008), (0.030, 0.014),
             (0.026, 0.016), (0.026, 0.020), (0.030, 0.022), (0.030, 0.030), (0.035, 0.030), (0.035, 0.042),
             (0.032, RAIL_TOP), (0.006, RAIL_TOP), (0.006, 0.041)]
    return right + [(-u, v) for u, v in reversed(right)]


def build_rail(ctx: hv.Ctx):
    rail = hv.prism(rail_profile(ctx.lod), -L / 2, L / 2, "M_HV_GraphiteAnodized", "YZ", "rail")
    rail = hv.bevel(rail, ctx.bevel(0.0008), min(ctx.bevel_segments, 1), 40)
    objs = []
    if ctx.fine:
        # scale: 5 mm ticks (3 / 5 / 7 mm long), cm numerals every 100 mm, on the -Y flange top (z = 0.008)
        top = hv.surface_frame((0, 0, 0.008), (0, 0, 1), (0, 1, 0))
        polys = []
        n = int(round((-2 * SCALE_X0) / 0.005)) + 1
        for i in range(n):
            x = SCALE_X0 + 0.005 * i
            ln = 0.007 if i % 10 == 0 else (0.005 if i % 2 == 0 else 0.003)
            polys.append(hv.rrect(0.0005, ln, 0, 0, x, SCALE_Y_EDGE + ln / 2))
            if i % 20 == 0:
                polys += hv.seven_seg(str(i // 2), 0.0040, x, SCALE_Y_EDGE + 0.0080, align="center")
        rail = hv.engrave(rail, polys, top, 0.0003)
        # mounting screws: +Y flange and inside the top key channel
        cuts, heads = [], []
        for x in (-0.45, -0.15, 0.15, 0.45):
            c, h = hv.recessed_screw((x, 0.041, 0.008), (0, 0, 1), ctx, 0.0030, 0.0038, 0.0045)
            cuts.append(c)
            heads.append(h)
            c, h = hv.recessed_screw((x, 0.0, 0.041), (0, 0, 1), ctx, 0.0030, 0.0038, 0.0045)
            cuts.append(c)
            heads.append(h)
        rail = hv.boolean(rail, cuts)
        objs += heads
    objs.insert(0, rail)
    # ceramic end caps with recessed fasteners
    for s in (-1, 1):
        cap = hv.prism(hv.rrect(0.104, 0.047, 0.004 if ctx.lod < 2 else 0, ctx.seg(6, 2), 0, 0.0235),
                       s * L / 2, s * (L / 2 + CAP), "M_HV_CoolWhiteCeramic", "YZ", "cap")
        cap = hv.bevel(cap, ctx.bevel(0.0012), ctx.bevel_segments)
        if ctx.fine:
            cuts = []
            for y in (-0.032, 0.032):
                c, h = hv.recessed_screw((s * (L / 2 + CAP), y, 0.022), (s, 0, 0), ctx)
                cuts.append(c)
                objs.append(h)
            cap = hv.boolean(cap, cuts)
            # beam-direction arrow on the cap faces (+X)
            fr = hv.surface_frame((s * (L / 2 + CAP), 0, 0.0), (s, 0, 0), (0, 0, 1))
            cap = hv.engrave(cap, [hv.arrow_poly(0.020, 0.0016, 0.0050, 0.0055, -0.010, 0.038)]
                             if s < 0 else [[(-u, v) for u, v in hv.arrow_poly(0.020, 0.0016, 0.0050, 0.0055, -0.010, 0.038)][::-1]],
                             fr, 0.0004, "M_HV_MarkingDark")
        objs.append(cap)
    hulls = []
    if ctx.lod == 0:
        hulls = [
            hv.hull_from_points(hv.hull_box((L, 0.100, 0.008), (0, 0, 0.004)), "c_flange"),
            hv.hull_from_points(hv.hull_box((L, 0.060, 0.022), (0, 0, 0.019)), "c_web"),
            hv.hull_from_points(hv.hull_box((L, 0.070, 0.015), (0, 0, 0.0375)), "c_head"),
            hv.hull_from_points(hv.hull_box((CAP, 0.104, 0.047), (-(L + CAP) / 2, 0, 0.0235)), "c_cap0"),
            hv.hull_from_points(hv.hull_box((CAP, 0.104, 0.047), ((L + CAP) / 2, 0, 0.0235)), "c_cap1"),
        ]
    return objs, hulls


def build_carriage(ctx: hv.Ctx):
    right = [(0.0355, 0.0455), (0.0355, 0.0295), (0.0312, 0.0295), (0.0312, 0.026), (0.055, 0.026), (0.055, CAR_TOP)]
    prof = right + [(-u, v) for u, v in reversed(right)]
    body = hv.prism(prof, -0.045, 0.045, "M_HV_GraphiteAnodized", "YZ", "carriage")
    body = hv.bevel(body, ctx.bevel(0.0012), ctx.bevel_segments)
    objs = []
    if ctx.fine:
        # x = 0 index line on the operator face and notches on the top rim (align instrument base notches)
        face = hv.surface_frame((0, -0.055, 0), (0, -1, 0), (0, 0, 1))
        body = hv.engrave(body, [hv.rrect(0.0006, 0.012, 0, 0, 0, 0.034)], face, 0.0004)
        top = hv.surface_frame((0, 0, CAR_TOP), (0, 0, 1), (0, 1, 0))
        notch = hv.triangle_poly(0.0030, 0.0026, 0.0, -0.0515)
        body = hv.engrave(body, [notch, [(p[0], -p[1]) for p in notch][::-1]], top, 0.0004)
    g, ins = hv.status_strip((-0.026, -0.055, 0.052), (0, -1, 0), (1, 0, 0), 0.026, 0.003, ctx)
    if g is not None:
        body = hv.boolean(body, [g])
    objs += [body, ins]
    # locating pins (engage the instrument base slots)
    for y in (-0.032, 0.032):
        c = 0.0006 if ctx.lod < 2 else 0.0
        objs.append(hv.lathe([(CAR_TOP - 0.002, 0.0), (CAR_TOP - 0.002, 0.003), (CAR_TOP + 0.004 - c, 0.003),
                              (CAR_TOP + 0.004, 0.003 - c), (CAR_TOP + 0.004, 0.0)],
                             ctx.seg(16, 8), "M_HV_InstrumentGray", "Z", (0, y, 0), "pin"))
    # amber scale pointer hanging to the flange scale
    ptr = hv.prism([(-0.004, 0.0275), (0.004, 0.0275), (0.004, 0.0140), (0.0, 0.0105), (-0.004, 0.0140)],
                   -0.0490, -0.0470, "M_HV_MarkingAmber", "XZ", "pointer")
    objs.append(ptr)
    # clamp knob (axis -Y)
    kc = 0.0008 if ctx.lod < 2 else 0.0
    objs.append(hv.cylinder(0.0030, -0.0552, -0.0605, ctx.seg(16, 8), "M_HV_InstrumentGray", "Y", (0.020, 0, 0.044), "stem"))
    kprof = [(-0.0600, 0.0), (-0.0600, 0.0085 - kc), (-0.0600 - kc, 0.0085), (-0.0720 + kc, 0.0085),
             (-0.0720, 0.0085 - kc), (-0.0720, 0.0)]
    # axial values are negative: the lathe axis maps +Z -> +Y, so the knob extends towards -Y
    if ctx.fine:
        knob = hv.lathe(kprof, 40, "M_HV_MattePolymer", "Y", (0.020, 0, 0.044), "knob",
                        radial_fn=lambda i, k, r: r - 0.0006 if (i in (2, 3) and k % 2) else r)
    else:
        knob = hv.lathe(kprof, ctx.seg(24, 8), "M_HV_MattePolymer", "Y", (0.020, 0, 0.044), "knob")
    objs.append(knob)
    if ctx.medium:
        objs.append(hv.cylinder(0.0025, -0.0718, -0.0724, ctx.seg(16, 8), "M_HV_MarkingAmber", "Y", (0.020, 0, 0.044), "tip"))
    hulls = []
    if ctx.lod == 0:
        hulls = [
            hv.hull_from_points(hv.hull_box((0.090, 0.110, CAR_TOP - 0.0455), (0, 0, (CAR_TOP + 0.0455) / 2)), "c_top"),
            hv.hull_from_points(hv.hull_box((0.090, 0.0238, 0.0195), (0, -0.0431, 0.03575)), "c_jaw0"),
            hv.hull_from_points(hv.hull_box((0.090, 0.0238, 0.0195), (0, 0.0431, 0.03575)), "c_jaw1"),
            hv.hull_from_points(hv.hull_box((0.018, 0.0172, 0.018), (0.020, -0.0636, 0.044)), "c_knob"),
        ]
    return objs, hulls


SPEC = hv.AssetSpec(
    asset_id="HV_OPT_001",
    asset_name="Optical Bench Rail System",
    category="bench_rail",
    description="1.2 m optical bench rail segment with ceramic end caps and an engraved 5 mm scale (cm numerals) on the "
                "operator-side flange, plus a sliding carriage whose top face is the shared instrument interface "
                "(two locating pins matching the base slots, amber scale pointer, clamp knob, cyan status strip).",
    parts=[
        hv.Part(name="SM_HV_Bench_Rail1200_01", build=build_rail,
                ue_path="/Game/Environments/OpticalWorkbench/SM_HV_Bench_Rail1200_01",
                pivot_note="Centre of the rail mounting (bottom) face. Rail runs along X from -0.6 to +0.6 m.",
                sockets=[("RailTopCenter", (0.0, 0.0, RAIL_TOP)),
                         ("CarriageScaleZero", (SCALE_X0, 0.0, RAIL_TOP))],
                tri_budget=20000),
        hv.Part(name="SM_HV_Bench_Carriage_01", build=build_carriage,
                ue_path="/Game/Environments/OpticalWorkbench/SM_HV_Bench_Carriage_01",
                pivot=(0.0, 0.0, RAIL_TOP),
                pivot_note="Rail-contact datum: centre of the carriage on the rail top surface. Attach to the rail's "
                           "SOCKET_RailTopCenter / SOCKET_CarriageScaleZero and slide along X.",
                sockets=[("Instrument", (0.0, 0.0, CAR_TOP))],
                tri_budget=10000),
    ],
    expected_dims={"x": (1.20, 1.23), "y": (0.11, 0.13), "z": (0.060, 0.070)},
    pivot_checks=[
        {"type": "min_z", "value": 0.0, "part": "SM_HV_Bench_Rail1200_01"},
        {"type": "footprint_center", "xy": (0.0, 0.0), "part": "SM_HV_Bench_Rail1200_01"},
        {"type": "max_z", "value": CAR_TOP + 0.004, "part": "SM_HV_Bench_Carriage_01"},
    ],
    interactive=True,
    optical_axis_height_m=None,
    optical_notes={
        "beam_height_above_rail_mounting_face_m": round(CAR_TOP + hv.BENCH_AXIS_HEIGHT, 4),
        "carriage_top_above_rail_top_m": round(CAR_TOP - RAIL_TOP, 4),
        "instrument_interface": "Carriage SOCKET_Instrument = instrument base pivot. Locating pins at y = +/-0.032 m.",
        "scale": "Scale zero at rail x = -0.590 m; reading (m) = carriage x + 0.590. 5 mm ticks, numerals in cm every 100 mm.",
        "rail_axis": "+X (beam direction along the rail)",
    },
    simplifications=["One rail length (1.2 m). Other lengths are not generated yet; the profile is parametric (L).",
                     "Carriage clamp is static geometry (no lock state)."],
)

if __name__ == "__main__":
    hv.run(SPEC, __file__)
