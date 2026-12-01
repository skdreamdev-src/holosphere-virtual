"""HV_OPT_002 - Coherent Laser Source Enclosure (virtual instrument, no brand resemblance).

Original HOLOSPHERE design: rounded graphite housing on the family base and blade pedestal, ceramic top
service panel with vent slots, rear heat-sink fins, side service panels with recessed fasteners, stepped output
nozzle with an amber emission ring, amber warning dome and cyan status strip. Beam exits along +X on the axis.
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import hv_lib as hv  # noqa: E402

H = hv.BENCH_AXIS_HEIGHT
X0, X1 = -0.110, 0.090           # housing extent along the beam
HW, HH = 0.040, 0.035            # half width / half height of the housing section
NOZ_END = 0.112


def build(ctx: hv.Ctx):
    objs = hv.bench_base(ctx)
    objs.append(hv.blade_upright(ctx, 0.011, H - HH + 0.003, 0.050, 0.060, 0.030, 0.0,
                                 window=(0.030, 0.068, 0.018) if ctx.lod < 2 else None))

    body = hv.prism(hv.rrect(2 * HW, 2 * HH, 0.010, ctx.seg(8, 2), 0, H), X0, X1, "M_HV_GraphiteAnodized", "YZ", "body")
    body = hv.bevel(body, ctx.bevel(0.0020), ctx.bevel_segments)
    if ctx.fine:
        cuts, heads, seams = [], [], []
        for s in (-1, 1):
            # service-panel seam outline: four disjoint bars cut 0.5 mm into the side face
            yc = s * (HW + 0.00005)
            for z in (H - 0.025, H + 0.025):
                seams.append(hv.box((0.170, 0.0011, 0.0006), (-0.010, yc, z), None, "seam"))
            for x in (-0.095, 0.075):
                seams.append(hv.box((0.0006, 0.0011, 0.0488), (x, yc, H), None, "seam"))
            for x in (-0.089, 0.069):
                for z in (H - 0.019, H + 0.019):
                    c, h = hv.recessed_screw((x, s * HW, z), (0, s, 0), ctx, 0.0021, 0.0027, 0.0030, 0.0024)
                    cuts.append(c)
                    heads.append(h)
        body = hv.boolean(body, seams, face_mat="M_HV_MarkingDark")
        body = hv.boolean(body, cuts)
        objs += heads
    g, ins = hv.status_strip((-0.020, -HW, H + 0.015), (0, -1, 0), (1, 0, 0), 0.070, 0.0030, ctx)
    if g is not None:
        body = hv.boolean(body, [g])
    objs += [body, ins]

    # ceramic top service panel with vent slots and a beam-direction arrow
    panel = hv.prism(hv.rrect(0.135, 0.060, 0.006, ctx.seg(6, 2), -0.0275, 0), H + HH - 0.001, H + HH + 0.0025,
                     "M_HV_CoolWhiteCeramic", "XY", "panel")
    panel = hv.bevel(panel, ctx.bevel(0.0010), ctx.bevel_segments)
    if ctx.medium:
        vents = [hv.prism(hv.rrect(0.004, 0.040, 0.002, ctx.seg(6, 2), -0.085 + i * 0.011, 0),
                          H + HH - 0.002, H + HH + 0.004, None, "XY", "vent") for i in range(8)]
        panel = hv.boolean(panel, vents, face_mat="M_HV_OpticalBlack")
    if ctx.fine:
        top = hv.surface_frame((0, 0, H + HH + 0.0025), (0, 0, 1), (0, 1, 0))
        panel = hv.engrave(panel, [hv.arrow_poly(0.024, 0.0016, 0.0055, 0.0060, 0.010, 0.0)], top, 0.0004, "M_HV_MarkingDark")
    objs.append(panel)

    # rear heat-sink fins
    nf = 9 if ctx.lod < 2 else 5
    for i in range(nf):
        y = -0.032 + i * (0.064 / (nf - 1))
        fin = hv.box((0.019, 0.0016 if ctx.lod < 2 else 0.003, 0.056), (X0 - 0.0085, y, H), "M_HV_InstrumentGray", "fin")
        objs.append(hv.bevel(fin, ctx.bevel(0.0004), 1))

    # output nozzle (stepped), black bore sleeve, AR output window, amber emission ring
    c = 0.0012 if ctx.lod < 2 else 0.0
    objs.append(hv.lathe([(X1 - 0.001, 0.0062), (X1 - 0.001, 0.0175), (0.094 - c, 0.0175), (0.094, 0.0175 - c),
                          (0.0955, 0.0160), (0.0955, 0.0130), (NOZ_END - c, 0.0130), (NOZ_END, 0.0130 - c), (NOZ_END, 0.0062)],
                         ctx.seg(48, 12), "M_HV_InstrumentGray", "X", (0, 0, H), "nozzle"))
    objs.append(hv.tube(0.0045, 0.0063, X1 - 0.002, NOZ_END - 0.0004, ctx.seg(32, 8), "M_HV_OpticalBlack", "X", (0, 0, H), "bore"))
    objs.append(hv.cylinder(0.0050, 0.1095, 0.1105, ctx.seg(32, 8), "M_HV_CoatedGlass", "X", (0, 0, H), "window"))
    objs.append(hv.tube(0.0190, 0.0215, X1 - 0.0005, X1 + 0.0006, ctx.seg(48, 12), "M_HV_EmissiveAmber", "X", (0, 0, H), "ring"))

    # amber warning dome on a bezel
    zt = H + HH
    objs.append(hv.cylinder(0.0080, zt - 0.001, zt + 0.002, ctx.seg(24, 8), "M_HV_GraphiteAnodized", "Z", (0.065, 0, 0), "bezel"))
    n = (6, 3, 2)[ctx.lod]
    dome = [(zt + 0.0015, 0.0)] + [(zt + 0.0015 + 0.0055 * math.sin(math.pi / 2 * i / n), 0.0058 * math.cos(math.pi / 2 * i / n))
                                    for i in range(n + 1)][::-1]
    objs.append(hv.lathe(dome, ctx.seg(24, 8), "M_HV_EmissiveAmber", "Z", (0.065, 0, 0), "dome"))

    hulls = []
    if ctx.lod == 0:
        hulls = [
            hv.hull_from_points(hv.hull_box((0.080, 0.100, 0.012), (0, 0, 0.006)), "c_base"),
            hv.hull_from_points([hv.Vector((x, y * w, z)) for x in (-0.015, 0.015)
                                 for z, w in ((0.012, 0.025), (H - HH, 0.030)) for y in (-1, 1)], "c_blade"),
            hv.hull_from_points(hv.hull_box((X1 - X0 + 0.018, 2 * HW, 2 * HH + 0.0025),
                                            ((X1 + X0 - 0.018) / 2, 0, H + 0.00125)), "c_body"),
            hv.hull_from_points(hv.hull_cyl(0.0175, X1, NOZ_END, "X", (0, 0, H), 12), "c_nozzle"),
        ]
    return objs, hulls


SPEC = hv.AssetSpec(
    asset_id="HV_OPT_002",
    asset_name="Coherent Laser Source Enclosure",
    category="bench_instrument",
    description="Virtual coherent source: rounded graphite housing (0.20 m) on the family base and blade pedestal, ceramic "
                "service panel with vents, rear heat-sink fins, side service panels with recessed fasteners, stepped "
                "output nozzle with AR window and amber emission ring, amber warning dome, cyan status strip.",
    parts=[hv.Part(
        name="SM_HV_Source_LaserEnclosure_01",
        build=build,
        ue_path="/Game/OpticalComponents/Sources/SM_HV_Source_LaserEnclosure_01",
        pivot_note="Bottom-centre of the carriage base. Beam leaves the output window along +X at z = 0.125 m.",
        sockets=[("BeamOutput", (NOZ_END, 0.0, H))],
        tri_budget=20000,
    )],
    expected_dims={"x": (0.235, 0.245), "y": (0.098, 0.102), "z": (0.160, 0.175)},
    pivot_checks=[
        {"type": "min_z", "value": 0.0},
        {"type": "footprint_center", "xy": (0.0, 0.0)},
        {"type": "material_center", "material": "M_HV_CoatedGlass", "expected": (0.110, 0.0, H), "tol": 0.0002},
    ],
    interactive=True,
    optical_notes={
        "component_types": ["source.plane_wave", "source.gaussian"],
        "beam_output_socket": "SOCKET_BeamOutput at x = 0.112 m (nozzle face); output window centre x = 0.110 m.",
        "scientific_note": "Enclosure is a visual container. Wavelength, waist and power are solver parameters; the "
                           "amber emission ring and dome are UI status cues, not a laser-safety classification.",
    },
    simplifications=["No cables or connectors (virtual-only scope).", "Status lights are static emissive materials; "
                     "UE should drive them from the simulation state."],
)

if __name__ == "__main__":
    hv.run(SPEC, __file__)
