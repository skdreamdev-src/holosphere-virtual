"""HV_OPT_005 - Beam Splitter Mount (25.4 mm cube splitter in an open cage; original design).

Two glass prisms with a coated hypotenuse (normal (-1, 1, 0)/sqrt 2): a beam travelling +X is transmitted along
+X and reflected towards +Y. The cage top plate carries engraved port arrows (input/transmit white, reflect amber)
and the splitter-plane orientation; a thumb-knob clamps the cube.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import hv_lib as hv  # noqa: E402

H = hv.BENCH_AXIS_HEIGHT
S = 0.0127                      # half cube edge
E = 0.0003                      # prism offset from the coated diagonal
PLATE = 0.034
ZB0, ZB1 = H - S - 0.0052, H - S - 0.0002      # bottom plate
ZT0, ZT1 = H + S + 0.0002, H + S + 0.0042      # top plate


def build(ctx: hv.Ctx):
    objs = hv.bench_base(ctx)
    objs.append(hv.blade_upright(ctx, 0.011, ZB0 + 0.001, 0.044, 0.028, 0.012, 0.0,
                                 window=(0.030, 0.072, 0.014) if ctx.lod < 2 else None))
    # glass prisms and coating strip
    objs.append(hv.prism([(-S + E, -S), (S, -S), (S, S - E)], H - S, H + S, "M_HV_CoatedGlass", "XY", "prism_a"))
    objs.append(hv.prism([(-S, -S + E), (S - E, S), (-S, S)], H - S, H + S, "M_HV_CoatedGlass", "XY", "prism_b"))
    k = 0.75 * E
    objs.append(hv.prism([(-S, -S), (-S + k, -S), (S, S - k), (S, S), (S - k, S), (-S, -S + k)], H - S, H + S,
                         "M_HV_SplitterCoating", "XY", "coating"))
    # cage: plates + corner posts
    r = 0.003 if ctx.lod < 2 else 0.0
    bot = hv.bevel(hv.prism(hv.rrect(PLATE, PLATE, r, ctx.seg(4, 2)), ZB0, ZB1, "M_HV_GraphiteAnodized", "XY", "bot"),
                   ctx.bevel(0.0006), 1)
    top = hv.bevel(hv.prism(hv.rrect(PLATE, PLATE, r, ctx.seg(4, 2)), ZT0, ZT1, "M_HV_GraphiteAnodized", "XY", "top"),
                   ctx.bevel(0.0006), 1)
    if ctx.fine:
        fr = hv.surface_frame((0, 0, ZT1), (0, 0, 1), (0, 1, 0))
        white = [hv.arrow_poly(0.0075, 0.0010, 0.0032, 0.0030, -0.0160, 0.0),       # input
                 hv.arrow_poly(0.0075, 0.0010, 0.0032, 0.0030, 0.0085, 0.0)]        # transmitted
        diag = [hv.rotate_polys([hv.rrect(0.0090, 0.0007, 0, 0, 0.0)], 0.785398, (0, 0))[0]]
        diag = hv.translate_polys(diag, -0.0105, -0.0105) + hv.translate_polys(diag, 0.0105, 0.0105)
        top = hv.engrave(top, white + diag, fr, 0.0004)
        refl = hv.rotate_polys([hv.arrow_poly(0.0075, 0.0010, 0.0032, 0.0030, 0.0085, 0.0)], 1.570796, (0, 0))
        top = hv.engrave(top, refl, fr, 0.0004, "M_HV_MarkingAmber")
    objs += [bot, top]
    for sx in (-1, 1):
        for sy in (-1, 1):
            objs.append(hv.box((0.003, 0.003, ZT0 - ZB1 + 0.002), (sx * (S + 0.0025), sy * (S + 0.0025), H),
                               "M_HV_InstrumentGray", "post"))
    # clamp knob
    objs.append(hv.cylinder(0.0018, ZT1 - 0.0005, ZT1 + 0.006, ctx.seg(16, 8), "M_HV_InstrumentGray", "Z", (0, 0, 0), "stem"))
    kc = 0.0006 if ctx.lod < 2 else 0.0
    kp = [(ZT1 + 0.006, 0.0), (ZT1 + 0.006, 0.0055 - kc), (ZT1 + 0.006 + kc, 0.0055), (ZT1 + 0.012 - kc, 0.0055),
          (ZT1 + 0.012, 0.0055 - kc), (ZT1 + 0.012, 0.0)]
    if ctx.fine:
        objs.append(hv.lathe(kp, 40, "M_HV_MattePolymer", "Z", (0, 0, 0), "knob",
                             radial_fn=lambda i, kk, rr: rr - 0.0004 if (i in (2, 3) and kk % 2) else rr))
    else:
        objs.append(hv.lathe(kp, ctx.seg(20, 8), "M_HV_MattePolymer", "Z", (0, 0, 0), "knob"))

    hulls = []
    if ctx.lod == 0:
        hulls = [
            hv.hull_from_points(hv.hull_box((0.080, 0.100, 0.012), (0, 0, 0.006)), "c_base"),
            hv.hull_from_points([hv.Vector((x, y * w, z)) for x in (-0.006, 0.006)
                                 for z, w in ((0.012, 0.022), (ZB0, 0.014)) for y in (-1, 1)], "c_blade"),
            hv.hull_from_points(hv.hull_box((PLATE, PLATE, ZT1 - ZB0), (0, 0, (ZT1 + ZB0) / 2)), "c_cage"),
            hv.hull_from_points(hv.hull_cyl(0.0055, ZT1, ZT1 + 0.012, "Z", (0, 0, 0), 12), "c_knob"),
        ]
    return objs, hulls


SPEC = hv.AssetSpec(
    asset_id="HV_OPT_005",
    asset_name="Beam Splitter Mount",
    category="bench_instrument",
    description="25.4 mm cube beam splitter (two glass prisms with a coated hypotenuse) in an open graphite cage on the "
                "family blade upright; engraved port arrows on the top plate (input/transmit white, reflect amber), "
                "splitter-plane marks and a knurled clamp knob.",
    parts=[hv.Part(
        name="SM_HV_Splitter_CubeMount_01",
        build=build,
        ue_path="/Game/OpticalComponents/BeamSplitters/SM_HV_Splitter_CubeMount_01",
        pivot_note="Bottom-centre of the carriage base. Cube centre at (0, 0, 0.125) m.",
        sockets=[("PortIn", (-S, 0.0, H)), ("PortTransmit", (S, 0.0, H)), ("PortReflect", (0.0, S, H), (0.0, 0.0, 90.0))],
        tri_budget=20000,
    )],
    expected_dims={"x": (0.078, 0.082), "y": (0.098, 0.102), "z": (0.150, 0.160)},
    pivot_checks=[
        {"type": "min_z", "value": 0.0},
        {"type": "footprint_center", "xy": (0.0, 0.0)},
        {"type": "material_center", "material": "M_HV_SplitterCoating", "expected": (0.0, 0.0, H), "tol": 0.0002},
    ],
    interactive=True,
    optical_notes={
        "component_types": ["splitter.ideal"],
        "cube_edge_m": 2 * S,
        "coating_plane_normal": "(-1, 1, 0)/sqrt(2): +X input -> transmitted +X, reflected +Y",
        "ports": "SOCKET_PortIn (-X face), SOCKET_PortTransmit (+X face), SOCKET_PortReflect (+Y face, yaw 90 deg)",
        "scientific_note": "Transmission/reflection ratios are solver parameters (T + R <= 1); the coating colour is a cue only.",
    },
    simplifications=["Clamp knob is static.", "Prism faces are uncoated in the mesh; AR behaviour is a material concern."],
)

if __name__ == "__main__":
    hv.run(SPEC, __file__)
