"""HV_UI_001 - Research Workstation (desk + three display frames + desk touch surface; original design).

Ceramic desktop with an ergonomic concave front edge on two sculpted graphite panel legs (inner cyan strips),
a spine panel, two posts and a rail carrying a centre display (16:9, 0.90 m) and two inward-angled side displays.
Every screen face (and the desk touch surface) is a separate M_HV_Screen face group with UV0 spanning 0-1, so UE
can bind a UI render target per screen. The operator stands/sits at -Y looking +Y.
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import hv_lib as hv  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

DESK_Z0, DESK_Z1 = 0.70, 0.74
HW, HD = 0.90, 0.40
CW, CH = 0.90, 0.50625          # centre screen 16:9
SW, SH = 0.52, 0.2925           # side screens 16:9
SIDE_ANG = 28.0
DISP_Z = 1.10


def desk_outline(n_arc, n_corner):
    r = 0.04
    pts = []
    corner = lambda cx, cy, a0: [(cx + r * math.cos(math.radians(a0 + 90 * i / n_corner)),  # noqa: E731
                                  cy + r * math.sin(math.radians(a0 + 90 * i / n_corner))) for i in range(n_corner + 1)]
    pts += corner(-HW + r, -HD + r, 180)
    for i in range(n_arc + 1):                       # concave ergonomic front edge
        x = -0.55 + 1.10 * i / n_arc
        pts.append((x, -HD + 0.07 * math.cos(math.pi * x / 1.10)))
    pts += corner(HW - r, -HD + r, 270)
    pts += corner(HW - r, HD - r, 0)
    pts += corner(-HW + r, HD - r, 90)
    return pts


def placed(objs, m):
    for o in objs:
        hv.xform(o, m)
    return objs


def build(ctx: hv.Ctx):
    objs = []
    top = hv.prism(desk_outline(ctx.seg(24, 4), ctx.seg(6, 1)), DESK_Z0, DESK_Z1, "M_HV_CoolWhiteCeramic", "XY", "desk")
    objs.append(hv.bevel(top, ctx.bevel(0.004), ctx.bevel_segments))
    touch = hv.box((0.56, 0.20, 0.006), (0, -0.17, DESK_Z1 - 0.0025), "M_HV_GraphiteAnodized", "touch")
    hv.assign_faces(touch, "M_HV_Screen", (0, 0, 1))
    objs.append(touch)
    objs.append(hv.cylinder(0.006, DESK_Z1 - 0.002, DESK_Z1 + 0.0008, ctx.seg(12, 6), "M_HV_EmissiveAmber", "Z", (0.33, -0.25, 0), "led"))
    # sculpted panel legs with inner cyan strips
    for s in (-1, 1):
        leg = hv.prism([(-0.36, 0.0), (0.36, 0.0), (0.34, DESK_Z0), (-0.30, DESK_Z0)], s * 0.835, s * 0.885,
                       "M_HV_GraphiteAnodized", "YZ", "leg")
        leg = hv.bevel(leg, ctx.bevel(0.004), ctx.bevel_segments)
        g, ins = hv.status_strip((s * 0.835, 0.02, 0.36), (-s, 0, 0), (0, 0, 1), 0.50, 0.012, ctx, depth=0.003)
        if g is not None:
            leg = hv.boolean(leg, [g])
        objs += [leg, ins]
    objs.append(hv.bevel(hv.box((1.68, 0.03, 0.40), (0, 0.315, 0.50), "M_HV_GraphiteAnodized", "spine"), ctx.bevel(0.003), 1))
    # posts + rail
    for s in (-1, 1):
        objs.append(hv.cylinder(0.060, DESK_Z1 - 0.001, DESK_Z1 + 0.008, ctx.seg(32, 12), "M_HV_GraphiteAnodized", "Z", (s * 0.45, 0.33, 0), "foot"))
        objs.append(hv.cylinder(0.022, DESK_Z1, DISP_Z - 0.02, ctx.seg(24, 8), "M_HV_InstrumentGray", "Z", (s * 0.45, 0.33, 0), "post"))
    objs.append(hv.bevel(hv.box((1.40, 0.04, 0.05), (0, 0.345, DISP_Z - 0.035), "M_HV_GraphiteAnodized", "rail"), ctx.bevel(0.003), 1))
    # displays
    tilt = Matrix.Rotation(math.radians(-6.0), 4, "X")
    centre = hv.display_panel(ctx, CW, CH)
    centre.append(hv.box((0.14, 0.05, 0.12), (0, 0.045, 0), "M_HV_GraphiteAnodized", "boss"))
    objs += placed(centre, Matrix.Translation((0, 0.29, DISP_Z + 0.02)) @ tilt)
    hulls_src = []
    for s in (-1, 1):
        a = math.radians(-s * SIDE_ANG)
        inner = Vector((s * 0.475, 0.30, 0))
        half = SW / 2 + 0.012                     # inner frame edge sits at `inner`; centre is half a frame outward
        c = inner + Vector((s * half * math.cos(a), s * half * math.sin(a), 0))
        m = Matrix.Translation((c.x, c.y, DISP_Z)) @ Matrix.Rotation(a, 4, "Z") @ tilt
        side = hv.display_panel(ctx, SW, SH)
        side.append(hv.box((0.10, 0.05, 0.10), (0, 0.045, 0), "M_HV_GraphiteAnodized", "boss"))
        placed(side, m)
        boss_w = m @ Vector((0, 0.07, 0))
        rail_end = Vector((s * 0.70, 0.345, DISP_Z - 0.035))
        link = hv.hull_from_points([p + Vector(d) for p in (boss_w, rail_end)
                                    for d in ((0.0, -0.015, -0.015), (0.0, 0.015, -0.015), (0.0, -0.015, 0.015), (0.0, 0.015, 0.015),
                                              (0.02, 0, 0), (-0.02, 0, 0))], "link")
        hv.set_material(link, "M_HV_GraphiteAnodized")
        objs += side + [link]
        hulls_src.append(side[0])
    hulls = []
    if ctx.lod == 0:
        hulls = [
            hv.hull_from_points(hv.hull_box((2 * HW, 2 * HD, DESK_Z1 - DESK_Z0), (0, 0, (DESK_Z0 + DESK_Z1) / 2)), "c_desk"),
            hv.hull_from_points(hv.hull_box((0.05, 0.72, DESK_Z0), (-0.86, 0, DESK_Z0 / 2)), "c_leg0"),
            hv.hull_from_points(hv.hull_box((0.05, 0.72, DESK_Z0), (0.86, 0, DESK_Z0 / 2)), "c_leg1"),
            hv.hull_of([centre[0]], "c_centre"),
            hv.hull_of([hulls_src[0]], "c_left"),
            hv.hull_of([hulls_src[1]], "c_right"),
        ]
    return objs, hulls


SPEC = hv.AssetSpec(
    asset_id="HV_UI_001",
    asset_name="Research Workstation",
    category="prop",
    description="Optical research console: ceramic desktop with concave ergonomic front edge, sculpted graphite panel legs "
                "with cyan strips, spine panel, posts and rail carrying a 0.90 m centre display and two 0.52 m side "
                "displays angled 28 degrees inward; desk touch surface. All screens are M_HV_Screen faces with UV0 0-1.",
    parts=[hv.Part(
        name="SM_HV_Station_ResearchWorkstation_01",
        build=build,
        ue_path="/Game/Environments/ResearchLaboratory/Workstation/SM_HV_Station_ResearchWorkstation_01",
        pivot_note="Floor centre of the desk footprint; operator side is -Y, displays face -Y.",
        sockets=[("ScreenCenter", (0.0, 0.287, DISP_Z + 0.02)), ("TouchSurface", (0.0, -0.17, DESK_Z1 + 0.0005)),
                 ("OperatorEye", (0.0, -0.65, 1.20))],
        tri_budget=20000,
    )],
    expected_dims={"x": (1.88, 1.98), "y": (0.78, 0.86), "z": (1.36, 1.42)},
    pivot_checks=[
        {"type": "min_z", "value": 0.0},
        {"type": "footprint_center", "xy": (0.0, 0.0)},
    ],
    interactive=False,
    optical_axis_height_m=None,
    optical_notes={"screens": "4 M_HV_Screen face groups (centre, left, right, desk touch surface); see parts.*.screen_uv_groups.",
                   "desk_height_m": DESK_Z1},
    simplifications=["No chair or input devices; cable-free presentation by design.",
                     "Display arms are fixed geometry."],
)

if __name__ == "__main__":
    hv.run(SPEC, __file__)
