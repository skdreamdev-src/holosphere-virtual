"""HV_OPT_006 - Aperture Wheel (eight selectable circular apertures; original design).

Two meshes: the fixed body (family base, blade upright, rear plate with beam hole, axle boss, index bridge with an
amber pointer) and the rotating disc (separate mesh, pivot at its hub) with eight apertures on a 40 mm pitch circle,
engraved index numerals 1-8, knurled rim and a front rotation knob. Aperture 1 sits on the optical axis when the
disc is at rest; to select aperture i rotate the disc about its local +X axis by -phi_i (Blender right-handed).
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import hv_lib as hv  # noqa: E402

H = hv.BENCH_AXIS_HEIGHT
PITCH = 0.040
HUB = (0.0, 0.0, H - PITCH)
R_DISC = 0.054
DIAMS_MM = [0.5, 1.0, 2.0, 3.0, 4.0, 6.0, 8.0, 12.0]
PHI_DEG = [45.0 * i for i in range(8)]


def hole_center(i):
    p = math.radians(PHI_DEG[i])
    return (-PITCH * math.sin(p), HUB[2] + PITCH * math.cos(p))


def build_body(ctx: hv.Ctx):
    objs = hv.bench_base(ctx)
    objs.append(hv.blade_upright(ctx, 0.011, HUB[2], 0.050, 0.030, 0.010, 0.007,
                                 window=(0.026, 0.056, 0.014) if ctx.lod < 2 else None))
    seg = ctx.seg(64, 16)
    c = 0.0008 if ctx.lod < 2 else 0.0
    plate = hv.lathe([(0.004, 0.0), (0.004, 0.050 - c), (0.004 + c, 0.050), (0.010 - c, 0.050), (0.010, 0.050 - c), (0.010, 0.0)],
                     seg, "M_HV_GraphiteAnodized", "X", HUB, "plate")
    plate = hv.boolean(plate, [hv.cylinder(0.0070, 0.0, 0.02, ctx.seg(24, 8), None, "X", (0.0, 0, H), "beam_hole")],
                       face_mat="M_HV_OpticalBlack")
    objs.append(plate)
    objs.append(hv.cylinder(0.0080, 0.0016, 0.0045, ctx.seg(24, 8), "M_HV_InstrumentGray", "X", HUB, "boss"))
    # index bridge over the rim with an amber pointer at the active (top) position
    # riser sits behind the rear plate and above the beam hole; bridge spans over the disc rim
    objs.append(hv.bevel(hv.box((0.004, 0.008, 0.011), (0.0115, 0, H + 0.014), "M_HV_GraphiteAnodized", "riser"),
                         ctx.bevel(0.0005), 1))
    objs.append(hv.bevel(hv.box((0.020, 0.008, 0.004), (0.0035, 0, H + 0.0175), "M_HV_GraphiteAnodized", "bridge"),
                         ctx.bevel(0.0005), 1))
    objs.append(hv.prism([(-0.0025, HUB[2] + 0.0556), (0.0025, HUB[2] + 0.0556), (0.0, HUB[2] + 0.0545 - 0.0015)][::-1],
                         -0.0058, -0.0042, "M_HV_MarkingAmber", "YZ", "pointer"))
    hulls = []
    if ctx.lod == 0:
        hulls = [
            hv.hull_from_points(hv.hull_box((0.080, 0.100, 0.012), (0, 0, 0.006)), "c_base"),
            hv.hull_from_points([hv.Vector((x, y * w, z)) for x in (0.002, 0.012)
                                 for z, w in ((0.012, 0.025), (HUB[2], 0.015)) for y in (-1, 1)], "c_blade"),
            hv.hull_from_points(hv.hull_cyl(0.050, 0.004, 0.010, "X", HUB, 16), "c_plate"),
            hv.hull_from_points(hv.hull_box((0.020, 0.008, 0.011), (0.0035, 0, H + 0.014)), "c_bridge"),
        ]
    return objs, hulls


def build_disc(ctx: hv.Ctx):
    c = 0.0004 if ctx.lod < 2 else 0.0
    prof = [(-0.0015, 0.0), (-0.0015, R_DISC - c), (-0.0015 + c, R_DISC), (0.0015 - c, R_DISC), (0.0015, R_DISC - c), (0.0015, 0.0)]
    if ctx.fine:
        disc = hv.lathe(prof, 240, "M_HV_GraphiteAnodized", "X", HUB, "disc",
                        radial_fn=lambda i, k, r: r - 0.0004 if (i in (2, 3) and k % 2) else r)
    else:
        disc = hv.lathe(prof, ctx.seg(96, 24), "M_HV_GraphiteAnodized", "X", HUB, "disc")
    holes = []
    for i, d in enumerate(DIAMS_MM):
        y, z = hole_center(i)
        holes.append(hv.cylinder(d / 2000.0, -0.003, 0.003, ctx.seg(max(16, int(8 + d * 4)), 8), None, "X", (0, y, z), "ap"))
    disc = hv.boolean(disc, holes, face_mat="M_HV_OpticalBlack")
    if ctx.fine:
        fr = hv.surface_frame((-0.0015, 0, HUB[2]), (-1, 0, 0), (0, 0, 1))
        polys = []
        for i in range(8):
            p = math.radians(PHI_DEG[i])
            glyph = hv.seven_seg(str(i + 1), 0.0040, 0.0, -0.0020, align="center")
            glyph = hv.rotate_polys(glyph, -p, (0.0, 0.0))
            polys += hv.translate_polys(glyph, 0.0255 * math.sin(p), 0.0255 * math.cos(p))
            # rim index tick for each aperture
            polys.append(hv.rotate_polys([hv.rrect(0.0006, 0.0040, 0, 0, 0.0, 0.0500)], -p, (0.0, 0.0))[0])
        disc = hv.engrave(disc, polys, fr, 0.0003)
    objs = [disc]
    kc = 0.0006 if ctx.lod < 2 else 0.0
    kp = [(-0.0014, 0.0), (-0.0014, 0.0065), (-0.0075 + kc, 0.0065), (-0.0075, 0.0065 - kc), (-0.0075, 0.0)]
    if ctx.fine:
        objs.append(hv.lathe(kp, 40, "M_HV_MattePolymer", "X", HUB, "knob",
                             radial_fn=lambda i, k, r: r - 0.0004 if (i in (1, 2) and k % 2) else r))
    else:
        objs.append(hv.lathe(kp, ctx.seg(24, 8), "M_HV_MattePolymer", "X", HUB, "knob"))
    if ctx.medium:
        objs.append(hv.cylinder(0.0022, -0.0072, -0.0079, ctx.seg(12, 6), "M_HV_MarkingAmber", "X", HUB, "cap"))
    hulls = [hv.hull_from_points(hv.hull_cyl(R_DISC, -0.0079, 0.0015, "X", HUB, 16), "c_disc")] if ctx.lod == 0 else []
    return objs, hulls


SPEC = hv.AssetSpec(
    asset_id="HV_OPT_006",
    asset_name="Aperture Wheel",
    category="bench_instrument",
    description="Aperture wheel: fixed body (family base, blade upright, rear plate with 14 mm beam hole, axle boss, index "
                "bridge with amber pointer) and a separate rotating 108 mm disc with eight apertures (0.5-12 mm) on a "
                "40 mm pitch circle, engraved numerals 1-8, knurled rim and a front rotation knob.",
    parts=[
        hv.Part(name="SM_HV_Aperture_Wheel_01", build=build_body,
                ue_path="/Game/OpticalComponents/Apertures/SM_HV_Aperture_Wheel_01",
                pivot_note="Bottom-centre of the carriage base.",
                sockets=[("WheelHub", HUB), ("OpticalCenter", (0.0, 0.0, H))], tri_budget=20000),
        hv.Part(name="SM_HV_Aperture_WheelDisc_01", build=build_disc,
                ue_path="/Game/OpticalComponents/Apertures/SM_HV_Aperture_WheelDisc_01",
                pivot=HUB,
                pivot_note="Disc hub (rotation axis parallel to +X). Attach to the body's SOCKET_WheelHub with zero offset.",
                tri_budget=20000),
    ],
    expected_dims={"x": (0.078, 0.082), "y": (0.106, 0.110), "z": (0.140, 0.150)},
    pivot_checks=[
        {"type": "min_z", "value": 0.0, "part": "SM_HV_Aperture_Wheel_01"},
        {"type": "footprint_center", "xy": (0.0, 0.0), "part": "SM_HV_Aperture_Wheel_01"},
        {"type": "bound", "axis": "z", "side": "max", "value": HUB[2] + R_DISC, "part": "SM_HV_Aperture_WheelDisc_01"},
        {"type": "bound", "axis": "y", "side": "min", "value": -R_DISC, "part": "SM_HV_Aperture_WheelDisc_01"},
    ],
    interactive=True,
    optical_notes={
        "component_types": ["aperture.circular"],
        "apertures": [{"index": i + 1, "diameter_mm": d, "phi_deg": PHI_DEG[i],
                       "center_rel_hub_m": [0.0, round(-PITCH * math.sin(math.radians(PHI_DEG[i])), 6),
                                            round(PITCH * math.cos(math.radians(PHI_DEG[i])), 6)]}
                      for i, d in enumerate(DIAMS_MM)],
        "selection": "Aperture i is on the optical axis when the disc is rotated about its local +X by -phi_i "
                     "(Blender right-handed). UE is left-handed (Y flipped), so verify the roll sign in the UE import test.",
        "scientific_note": "Aperture radius used by the solver is the aperture.circular parameter; mesh hole sizes match "
                           "the listed diameters but are visual.",
    },
    simplifications=["No detent mechanism modelled.", "Numerals use an original segmented glyph set (no fonts)."],
)

if __name__ == "__main__":
    hv.run(SPEC, __file__)
