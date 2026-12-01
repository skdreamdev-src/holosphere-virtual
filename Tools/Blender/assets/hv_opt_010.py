"""HV_OPT_010 - Diffraction Grating Holder (extra bench component; reuses the mount family).

A 50 x 50 x 6 mm grating blank (grating face at x = 0, normal -X, grooves along Z) held in a fork with clamp tabs
and a top thumb-knob, on a rotation stage drum with an engraved 5-degree rim scale and an amber base index.
The stage rotates about the pivot's Z axis, which passes through the grating face centre line.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import hv_lib as hv  # noqa: E402

H = hv.BENCH_AXIS_HEIGHT
DRUM_R, DZ0, DZ1 = 0.034, 0.0115, 0.030
G = 0.025                      # half size of the grating blank (Y, Z)
PY0, PY1 = 0.0255, 0.0335      # fork post inner/outer |y|
TOP = H + 0.035


def build(ctx: hv.Ctx):
    objs = hv.bench_base(ctx)
    if ctx.fine:   # amber stage index on the base top, pointing at the drum scale
        plate = objs[0]
        fr = hv.surface_frame((0, 0, hv.BENCH["base_t"]), (0, 0, 1), (0, 1, 0))
        objs[0] = hv.engrave(plate, [[(p[0], -p[1]) for p in hv.triangle_poly(0.0030, 0.0030, 0.0, 0.0410)][::-1]],
                             fr, 0.0004, "M_HV_MarkingAmber")
    seg = ctx.seg(96, 24)
    c = 0.0012 if ctx.lod < 2 else 0.0
    drum = hv.lathe([(DZ0, 0.0), (DZ0, DRUM_R - c), (DZ0 + c, DRUM_R), (DZ1 - c, DRUM_R), (DZ1, DRUM_R - c), (DZ1, 0.0)],
                    seg, "M_HV_GraphiteAnodized", "Z", (0, 0, 0), "drum")
    if ctx.fine:
        angles = [5.0 * i for i in range(72)]
        ranges = [(0.0195 if i % 3 == 0 else 0.0235, DZ1 - 0.0016) for i in range(72)]
        drum = hv.boolean(drum, hv.cylinder_ticks("Z", (0, 0, 0), DRUM_R, angles, ranges, 0.0005, 0.0003),
                          face_mat="M_HV_MarkingWhite")
    objs.append(drum)
    # fork: cross plate, posts, bridge
    objs.append(hv.bevel(hv.box((0.016, 2 * PY1, 0.006), (0, 0, DZ1 + 0.003 - 0.0005), "M_HV_GraphiteAnodized", "cross"),
                         ctx.bevel(0.0008), ctx.bevel_segments))
    for s in (-1, 1):
        post = hv.box((0.012, PY1 - PY0, TOP - DZ1), (0, s * (PY0 + PY1) / 2, (TOP + DZ1) / 2), "M_HV_GraphiteAnodized", "post")
        post = hv.bevel(post, ctx.bevel(0.0008), ctx.bevel_segments)
        if ctx.fine and s < 0:      # groove-direction double arrow on the operator-side post
            fr = hv.surface_frame((-0.006, s * (PY0 + PY1) / 2, H), (-1, 0, 0), (0, 0, 1))
            arrows = [hv.rotate_polys([hv.arrow_poly(0.016, 0.0010, 0.0034, 0.0035, 0.002, 0.0)], a, (0, 0))[0]
                      for a in (1.570796, -1.570796)]
            post = hv.engrave(post, arrows, fr, 0.0004)
        objs.append(post)
        for z in (H - 0.012, H + 0.012):
            objs.append(hv.box((0.0015, 0.011, 0.008), (-0.00075, s * (G + 0.003), z), "M_HV_InstrumentGray", "tab"))
    objs.append(hv.bevel(hv.box((0.012, 2 * PY1, 0.006), (0, 0, TOP - 0.003 + 0.0005), "M_HV_GraphiteAnodized", "bridge"),
                         ctx.bevel(0.0008), ctx.bevel_segments))
    # support ledge the blank rests on
    objs.append(hv.bevel(hv.box((0.012, 2 * PY0 + 0.002, 0.004), (0, 0, H - G - 0.0022), "M_HV_GraphiteAnodized", "ledge"),
                         ctx.bevel(0.0006), 1))
    # grating blank: grating face (x = 0, -X) + glass substrate
    blank = hv.box((0.006, 2 * G, 2 * G), (0.003, 0, H), "M_HV_CoatedGlass", "blank")
    hv.assign_faces(blank, "M_HV_GratingSurface", (-1, 0, 0))
    objs.append(blank)
    # thumb knob on the bridge
    objs.append(hv.cylinder(0.0018, TOP - 0.0005, TOP + 0.005, ctx.seg(16, 8), "M_HV_InstrumentGray", "Z", (0, 0, 0), "stem"))
    kc = 0.0006 if ctx.lod < 2 else 0.0
    kp = [(TOP + 0.005, 0.0), (TOP + 0.005, 0.0055 - kc), (TOP + 0.005 + kc, 0.0055), (TOP + 0.012 - kc, 0.0055),
          (TOP + 0.012, 0.0055 - kc), (TOP + 0.012, 0.0)]
    if ctx.fine:
        objs.append(hv.lathe(kp, 40, "M_HV_MattePolymer", "Z", (0, 0, 0), "knob",
                             radial_fn=lambda i, k, r: r - 0.0004 if (i in (2, 3) and k % 2) else r))
    else:
        objs.append(hv.lathe(kp, ctx.seg(20, 8), "M_HV_MattePolymer", "Z", (0, 0, 0), "knob"))

    hulls = []
    if ctx.lod == 0:
        hulls = [
            hv.hull_from_points(hv.hull_box((0.080, 0.100, 0.012), (0, 0, 0.006)), "c_base"),
            hv.hull_from_points(hv.hull_cyl(DRUM_R, DZ0, DZ1, "Z", (0, 0, 0), 16), "c_drum"),
            hv.hull_from_points(hv.hull_box((0.012, 2 * PY1, TOP - DZ1), (0.0, 0, (TOP + DZ1) / 2)), "c_fork"),
            hv.hull_from_points(hv.hull_cyl(0.0055, TOP, TOP + 0.012, "Z", (0, 0, 0), 12), "c_knob"),
        ]
    return objs, hulls


SPEC = hv.AssetSpec(
    asset_id="HV_OPT_010",
    asset_name="Diffraction Grating Holder",
    category="bench_instrument",
    description="Grating holder: 50 x 50 x 6 mm grating blank in a graphite fork with clamp tabs and a thumb-knob, on a "
                "rotation-stage drum with an engraved 5-degree rim scale and amber base index; groove-direction arrows.",
    parts=[hv.Part(
        name="SM_HV_Grating_Holder_01",
        build=build,
        ue_path="/Game/OpticalComponents/Gratings/SM_HV_Grating_Holder_01",
        pivot_note="Bottom-centre of the carriage base; the rotation-stage axis is the pivot's Z axis through the grating face.",
        sockets=[("OpticalSurface", (0.0, 0.0, H))],
        tri_budget=20000,
    )],
    expected_dims={"x": (0.078, 0.082), "y": (0.098, 0.102), "z": (0.168, 0.176)},
    pivot_checks=[
        {"type": "min_z", "value": 0.0},
        {"type": "footprint_center", "xy": (0.0, 0.0)},
        {"type": "material_center", "material": "M_HV_GratingSurface", "expected": (0.0, 0.0, H), "tol": 0.0002},
    ],
    interactive=True,
    optical_notes={
        "component_types": ["grating.diffraction"],
        "grating_face": "x = 0 plane, normal -X, 50 x 50 mm, grooves along Z (engraved arrows on the -Y post).",
        "scientific_note": "Groove period is the grating.diffraction parameter. The mesh does not model grooves; the "
                           "iridescent Blender material is a preview cue, not a diffraction calculation.",
    },
    simplifications=["Rotation stage is part of the single mesh; rotate the whole component about Z in UE."],
)

if __name__ == "__main__":
    hv.run(SPEC, __file__)
