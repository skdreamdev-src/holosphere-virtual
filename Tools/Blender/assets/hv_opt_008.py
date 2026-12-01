"""HV_OPT_008 - Scientific Sensor Module (virtual detector with data indicator; original design).

Rounded graphite body on the family base and blade, square light hood, ceramic sensor package with a
12.8 x 9.6 mm active area (UV0 0-1 for captured data), rear heat-sink fins, a side data-indicator panel
(five cyan level bars + amber acquire dot) and a cyan status strip.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import hv_lib as hv  # noqa: E402

H = hv.BENCH_AXIS_HEIGHT
BX0, BX1, BY, BZ = -0.010, 0.050, 0.034, 0.030
DIE_W, DIE_H = 0.0128, 0.0096
DIE_X = -0.0118


def build(ctx: hv.Ctx):
    objs = hv.bench_base(ctx)
    objs.append(hv.blade_upright(ctx, 0.011, H - BZ + 0.003, 0.050, 0.044, 0.020, 0.010,
                                 window=(0.028, 0.068, 0.016) if ctx.lod < 2 else None))
    body = hv.prism(hv.rrect(2 * BY, 2 * BZ, 0.008, ctx.seg(8, 2), 0, H), BX0, BX1, "M_HV_GraphiteAnodized", "YZ", "body")
    body = hv.bevel(body, ctx.bevel(0.0015), ctx.bevel_segments)
    # side data-indicator recess (-Y face)
    if ctx.medium:
        rec = hv.prism(hv.rrect(0.040, 0.026, 0.003, 3, 0.020, H), -BY - 0.002, -BY + 0.002, None, "XZ", "rec")
        body = hv.boolean(body, [rec], face_mat="M_HV_OpticalBlack")
        for i in range(5):
            hgt = 0.004 + 0.003 * i
            objs.append(hv.box((0.003, 0.0010, hgt), (0.006 + 0.005 * i, -BY + 0.0015, H - 0.010 + hgt / 2),
                               "M_HV_EmissiveCyan", "bar"))
        objs.append(hv.cylinder(0.0018, -BY + 0.001, -BY + 0.0025, ctx.seg(12, 6), "M_HV_EmissiveAmber", "Y",
                                (0.034, 0, H + 0.008), "acq"))
    else:
        objs.append(hv.box((0.030, 0.0012, 0.016), (0.018, -BY - 0.0002, H), "M_HV_EmissiveCyan", "bars"))
    g, ins = hv.status_strip((0.020, 0.0, H + BZ), (0, 0, 1), (1, 0, 0), 0.040, 0.0030, ctx)
    if g is not None:
        body = hv.boolean(body, [g])
    if ctx.fine:
        top = hv.surface_frame((0, 0, H + BZ), (0, 0, 1), (0, 1, 0))
        body = hv.engrave(body, [hv.arrow_poly(0.020, 0.0014, 0.0045, 0.0050, 0.002, 0.018)], top, 0.0004)
    objs += [body, ins]

    # light hood (square tube) with black interior
    hood = hv.prism(hv.rrect(0.046, 0.042, 0.004, ctx.seg(4, 2), 0, H), -0.026, BX0 + 0.0005, "M_HV_GraphiteAnodized", "YZ", "hood")
    hood = hv.bevel(hood, ctx.bevel(0.0008), ctx.bevel_segments)
    hood = hv.boolean(hood, [hv.prism(hv.rrect(0.034, 0.030, 0.002, 2, 0, H), -0.030, BX0 + 0.002, None, "YZ", "bore")],
                      face_mat="M_HV_OpticalBlack")
    objs.append(hood)
    # ceramic package + active die
    objs.append(hv.box((0.0020, 0.026, 0.022), (-0.0105, 0, H), "M_HV_CoolWhiteCeramic", "package"))
    die = hv.box((0.0003, DIE_W, DIE_H), (DIE_X + 0.00015, 0, H), "M_HV_OpticalBlack", "die")
    hv.assign_faces(die, "M_HV_SensorDie", (-1, 0, 0))
    objs.append(die)
    # rear fins
    nf = 9 if ctx.lod < 2 else 5
    for i in range(nf):
        y = -0.028 + i * (0.056 / (nf - 1))
        objs.append(hv.box((0.017, 0.0016 if ctx.lod < 2 else 0.003, 0.052), (BX1 + 0.0075, y, H), "M_HV_InstrumentGray", "fin"))

    hulls = []
    if ctx.lod == 0:
        hulls = [
            hv.hull_from_points(hv.hull_box((0.080, 0.100, 0.012), (0, 0, 0.006)), "c_base"),
            hv.hull_from_points([hv.Vector((x, y * w, z)) for x in (0.0, 0.020)
                                 for z, w in ((0.012, 0.025), (H - BZ, 0.022)) for y in (-1, 1)], "c_blade"),
            hv.hull_from_points(hv.hull_box((BX1 + 0.016 + 0.026, 2 * BY, 2 * BZ), ((BX1 + 0.016 - 0.026) / 2, 0, H)), "c_body"),
        ]
    return objs, hulls


SPEC = hv.AssetSpec(
    asset_id="HV_OPT_008",
    asset_name="Scientific Sensor Module",
    category="bench_instrument",
    description="Virtual detector: rounded graphite body on the family base and blade, square light hood, ceramic package "
                "with a 12.8 x 9.6 mm active area (render-target face), rear heat-sink fins, side data-indicator panel "
                "(five cyan level bars, amber acquire dot) and cyan status strip.",
    parts=[hv.Part(
        name="SM_HV_Sensor_Module_01",
        build=build,
        ue_path="/Game/OpticalComponents/Sensors/SM_HV_Sensor_Module_01",
        pivot_note="Bottom-centre of the carriage base. Sensor plane centre at (-0.0118, 0, 0.125) m, facing -X.",
        sockets=[("SensorPlane", (DIE_X, 0.0, H))],
        tri_budget=20000,
    )],
    expected_dims={"x": (0.103, 0.110), "y": (0.098, 0.102), "z": (0.153, 0.160)},
    pivot_checks=[
        {"type": "min_z", "value": 0.0},
        {"type": "footprint_center", "xy": (0.0, 0.0)},
        {"type": "material_center", "material": "M_HV_SensorDie", "expected": (DIE_X, 0.0, H), "tol": 0.0002},
    ],
    interactive=True,
    optical_notes={
        "component_types": ["sensor.intensity"],
        "active_area_m": [DIE_W, DIE_H],
        "active_area_material": "M_HV_SensorDie (UV0 spans 0-1; u = viewer's right (-Y), v = +Z)",
        "scientific_note": "Pixel count and pitch are solver parameters (sensor.intensity); the die size is illustrative. "
                           "The level bars are UI cues, not calibrated readouts.",
    },
    simplifications=["Indicator bars are static emissive geometry; UE should drive levels/colours from data."],
)

if __name__ == "__main__":
    hv.run(SPEC, __file__)
