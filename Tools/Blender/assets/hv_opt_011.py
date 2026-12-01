"""HV_OPT_011 - Observation Screen / Target Plane (extra bench component; reuses the mount family).

A 120 x 100 mm diffuse ceramic target board (front face M_HV_ObservationScreen with UV0 0-1, so UE can show the
simulated intensity pattern) in a graphite frame with engraved 5 mm ruler ticks and centre-line index marks,
on the family base and blade. The board face is the x = 0 plane, centred on the optical axis.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import hv_lib as hv  # noqa: E402

H = hv.BENCH_AXIS_HEIGHT
BW, BH = 0.120, 0.100          # board (Y, Z)
FW, FH = 0.136, 0.116          # frame outer
FX0, FX1 = -0.002, 0.008


def build(ctx: hv.Ctx):
    objs = hv.bench_base(ctx)
    # blade ends inside the frame's bottom border, below and behind the target face (x >= -0.001 < frame front)
    objs.append(hv.blade_upright(ctx, 0.011, H - BH / 2 - 0.002, 0.050, 0.040, 0.008, 0.003,
                                 window=(0.026, 0.060, 0.014) if ctx.lod < 2 else None))
    frame = hv.prism(hv.rrect(FW, FH, 0.004, ctx.seg(4, 2), 0, H), FX0, FX1, "M_HV_GraphiteAnodized", "YZ", "frame")
    frame = hv.bevel(frame, ctx.bevel(0.0008), ctx.bevel_segments)
    frame = hv.boolean(frame, [hv.prism(hv.rrect(BW + 0.0005, BH + 0.0005, 0, 0, 0, H), FX0 - 0.002, FX1 + 0.002, None, "YZ", "open")])
    if ctx.fine:
        fr = hv.surface_frame((FX0, 0, H), (-1, 0, 0), (0, 0, 1))
        polys = []
        for i in range(-12, 13):                       # 5 mm ticks along top and bottom borders
            ln = 0.0040 if i % 2 == 0 else 0.0024
            for v0, sgn in ((BH / 2 + 0.0012, 1), (-BH / 2 - 0.0012, -1)):
                if i != 0:
                    polys.append(hv.rrect(0.0005, ln, 0, 0, i * 0.005, v0 + sgn * ln / 2))
        for j in range(-10, 11):                       # 5 mm ticks along the side borders
            ln = 0.0040 if j % 2 == 0 else 0.0024
            for u0, sgn in ((BW / 2 + 0.0012, 1), (-BW / 2 - 0.0012, -1)):
                if j != 0:
                    polys.append(hv.rrect(ln, 0.0005, 0, 0, u0 + sgn * ln / 2, j * 0.005))
        tri = hv.triangle_poly(0.0040, 0.0040, 0.0, 0.0)         # apex towards -v
        polys += hv.translate_polys([tri], 0.0, BH / 2 + 0.0035)                                   # top, points down
        polys += hv.translate_polys([[(x, -y) for x, y in tri][::-1]], 0.0, -BH / 2 - 0.0035)     # bottom, points up
        side = hv.rotate_polys([tri], 1.570796, (0, 0))[0]
        polys += hv.translate_polys([side], -BW / 2 - 0.0035, 0.0)                                 # left
        polys += hv.translate_polys([[(-x, y) for x, y in side][::-1]], BW / 2 + 0.0035, 0.0)    # right
        frame = hv.engrave(frame, polys, fr, 0.0004)
    g, ins = hv.status_strip((0.003, 0.0, H + FH / 2), (0, 0, 1), (0, 1, 0), 0.050, 0.0020, ctx)
    if g is not None:
        frame = hv.boolean(frame, [g])
    objs += [frame, ins]
    board = hv.box((0.004, BW, BH), (0.002, 0, H), "M_HV_CoolWhiteCeramic", "board")
    hv.assign_faces(board, "M_HV_ObservationScreen", (-1, 0, 0))
    objs.append(board)
    objs.append(hv.box((0.002, BW + 0.0004, BH + 0.0004), (0.007, 0, H), "M_HV_GraphiteAnodized", "back"))

    hulls = []
    if ctx.lod == 0:
        hulls = [
            hv.hull_from_points(hv.hull_box((0.080, 0.100, 0.012), (0, 0, 0.006)), "c_base"),
            hv.hull_from_points([hv.Vector((x, y * w, z)) for x in (-0.001, 0.007)
                                 for z, w in ((0.012, 0.025), (H - BH / 2 - 0.002, 0.020)) for y in (-1, 1)], "c_blade"),
            hv.hull_from_points(hv.hull_box((FX1 - FX0, FW, FH), ((FX0 + FX1) / 2, 0, H)), "c_frame"),
        ]
    return objs, hulls


SPEC = hv.AssetSpec(
    asset_id="HV_OPT_011",
    asset_name="Observation Screen Target",
    category="bench_instrument",
    description="Observation plane: 120 x 100 mm diffuse ceramic target (render-target face, UV0 0-1) in a graphite frame "
                "with engraved 5 mm ruler ticks and centre-line index triangles, cyan status strip, on the family base.",
    parts=[hv.Part(
        name="SM_HV_Screen_ObservationTarget_01",
        build=build,
        ue_path="/Game/OpticalComponents/Sensors/SM_HV_Screen_ObservationTarget_01",
        pivot_note="Bottom-centre of the carriage base. Target face centre at (0, 0, 0.125) m, facing -X.",
        sockets=[("ScreenCenter", (0.0, 0.0, H))],
        tri_budget=20000,
    )],
    expected_dims={"x": (0.078, 0.082), "y": (0.134, 0.138), "z": (0.181, 0.186)},
    pivot_checks=[
        {"type": "min_z", "value": 0.0},
        {"type": "footprint_center", "xy": (0.0, 0.0)},
        {"type": "material_center", "material": "M_HV_ObservationScreen", "expected": (0.0, 0.0, H), "tol": 0.0002},
    ],
    interactive=True,
    optical_notes={
        "component_types": ["observation plane (catalog type pending, see audit section 6.2)"],
        "target_size_m": [BW, BH],
        "target_material": "M_HV_ObservationScreen (UV0 spans 0-1; u = viewer's right (-Y), v = +Z)",
        "scientific_note": "Displayed intensity must come from the solver output with its own scale/legend; the frame "
                           "ticks (5 mm) are geometric references only.",
    },
    simplifications=["Single static mesh."],
)

if __name__ == "__main__":
    hv.run(SPEC, __file__)
