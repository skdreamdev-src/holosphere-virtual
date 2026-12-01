"""HV_ENV_003 - Presentation Theatre (simplified, low priority; original design).

Two meshes: a 6 x 3 m stage with front light line, side steps and a 4.6 m 16:9 projection display (M_HV_Screen,
UV0 0-1) held by two family blade pylons; and a four-row tiered seating block (32 seats) facing +Y with aisle
step lights. Each mesh is pivoted at the floor centre of its own footprint; place the seating ~6 m in front (-Y)
of the stage.
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import hv_lib as hv  # noqa: E402
from mathutils import Matrix  # noqa: E402

SX, SY, SZ = 6.0, 3.0, 0.40
SCR_W, SCR_H = 4.6, 4.6 * 9 / 16
SCR_Z = SZ + 0.55 + SCR_H / 2 + 0.10


def bev(ctx, o, w, segs=None):
    return hv.bevel(o, ctx.bevel(w), ctx.bevel_segments if segs is None else min(segs, ctx.bevel_segments))


def build_stage(ctx: hv.Ctx):
    base = bev(ctx, hv.box((SX, SY, SZ - 0.02), (0, 0, (SZ - 0.02) / 2), "M_HV_GraphiteAnodized", "base"), 0.01)
    g, ins = hv.status_strip((0, -SY / 2, SZ - 0.08), (0, -1, 0), (1, 0, 0), SX - 0.4, 0.02, ctx, depth=0.004)
    if g is not None:
        base = hv.boolean(base, [g])
    objs = [base, ins, bev(ctx, hv.box((SX, SY, 0.022), (0, 0, SZ - 0.011), "M_HV_FloorResin", "deck"), 0.006)]
    for s in (-1, 1):   # two-step stairs at both front corners
        objs.append(bev(ctx, hv.box((0.80, 0.60, SZ / 3), (s * 2.4, -SY / 2 - 0.30, SZ / 6), "M_HV_GraphiteAnodized", "step1"), 0.006))
        objs.append(bev(ctx, hv.box((0.79, 0.30, 2 * SZ / 3), (s * 2.4, -SY / 2 - 0.15, SZ / 3), "M_HV_GraphiteAnodized", "step2"), 0.006))
    disp = hv.display_panel(ctx, SCR_W, SCR_H, bezel=0.08, depth=0.08)
    for o in disp:
        hv.xform(o, Matrix.Translation((0, 1.05, SCR_Z)))
    objs += disp
    for s in (-1, 1):
        py = hv.prism([(-0.16, SZ - 0.01), (0.16, SZ - 0.01), (0.09, SCR_Z + SCR_H / 2 + 0.25), (-0.09, SCR_Z + SCR_H / 2 + 0.25)],
                      s * (SCR_W / 2 + 0.08) + (0 if s > 0 else -0.12), s * (SCR_W / 2 + 0.08) + (0.12 if s > 0 else 0),
                      "M_HV_GraphiteAnodized", "YZ", "pylon")
        hv.xform(py, Matrix.Translation((0, 1.09, 0)))
        objs.append(bev(ctx, py, 0.008))
    hulls = []
    if ctx.lod == 0:
        hulls = [hv.hull_from_points(hv.hull_box((SX, SY, SZ), (0, 0, SZ / 2)), "c_stage")]
        for s in (-1, 1):
            hulls.append(hv.hull_from_points(hv.hull_box((0.80, 0.60, 2 * SZ / 3), (s * 2.4, -SY / 2 - 0.30, SZ / 3)), "c_steps"))
        hulls.append(hv.hull_from_points(hv.hull_box((SCR_W + 2 * 0.08 + 0.24, 0.12, SCR_Z + SCR_H / 2 + 0.25 - SZ),
                                                     (0, 1.09, (SCR_Z + SCR_H / 2 + 0.25 + SZ) / 2)), "c_screen"))
    return objs, hulls


def seat(ctx, x, y, z):
    segs = 1 if ctx.lod == 0 else 0
    return [
        hv.bevel(hv.box((0.56, 0.50, 0.10), (x, y + 0.02, z + 0.40), "M_HV_Fabric", "cushion"), 0.02 if segs else 0, segs),
        hv.bevel(hv.box((0.56, 0.08, 0.45), (x, y - 0.25, z + 0.66), "M_HV_Fabric", "back"), 0.02 if segs else 0, segs),
        hv.box((0.10, 0.30, 0.36), (x, y - 0.05, z + 0.17), "M_HV_GraphiteAnodized", "pedestal"),
    ]


def build_seating(ctx: hv.Ctx):
    objs = []
    for k in range(4):                    # row 0 at the front (+Y), rows rise towards -Y
        y0, y1 = 1.0 - k, 2.0 - k
        z = 0.30 * k if k else 0.02          # row 0 sits on a thin plinth so the footprint is the full 8 x 4 m
        r = bev(ctx, hv.box((8.0, 1.0, z), (0, (y0 + y1) / 2, z / 2), "M_HV_FloorResin", "riser"), 0.006)
        if k > 0:
            g, ins = hv.status_strip((0, y1, z - 0.04), (0, 1, 0), (1, 0, 0), 7.6, 0.015, ctx, depth=0.003)
            if g is not None:
                r = hv.boolean(r, [g])
            objs.append(ins)
        objs.append(r)
        ym = (y0 + y1) / 2
        if ctx.lod == 2:
            objs.append(hv.box((7.6, 0.55, 0.45), (0, ym, z + 0.225), "M_HV_Fabric", "bench"))
            objs.append(hv.box((7.6, 0.08, 0.45), (0, ym - 0.25, z + 0.66), "M_HV_Fabric", "bench_back"))
        else:
            for i in range(8):
                objs += seat(ctx, -3.5 + i, ym, z)
    hulls = []
    if ctx.lod == 0:
        hulls = [hv.hull_from_points(hv.hull_box((8.0, 1.0, 0.30 * k), (0, 1.5 - k, 0.15 * k)), "c_riser") for k in (1, 2, 3)]
    return objs, hulls


SPEC = hv.AssetSpec(
    asset_id="HV_ENV_003",
    asset_name="Presentation Theatre",
    category="room_kit",
    description="Simplified guided-demonstration zone: 6 x 3 m stage with front light line, side steps and a 4.6 m 16:9 "
                "projection display (M_HV_Screen, UV0 0-1) on two blade pylons; four-row tiered seating block "
                "(32 upholstered seats) facing +Y with cyan aisle step lights.",
    parts=[
        hv.Part(name="SM_HV_Env_TheatreStage_01", build=build_stage,
                ue_path="/Game/Environments/ResearchLaboratory/Theatre/SM_HV_Env_TheatreStage_01",
                pivot_note="Floor centre of the 6 x 3 m stage footprint (steps extend 0.6 m towards -Y). Screen faces -Y.",
                sockets=[("ScreenCenter", (0.0, 1.05 - 0.0015, SCR_Z)), ("PresenterMark", (0.0, -0.6, SZ))],
                tri_budget=10000),
        hv.Part(name="SM_HV_Env_TheatreSeating_01", build=build_seating,
                ue_path="/Game/Environments/ResearchLaboratory/Theatre/SM_HV_Env_TheatreSeating_01",
                pivot_note="Floor centre of the 8 x 4 m seating footprint; audience faces +Y. Place ~6 m in front of the stage.",
                tri_budget=10000, preview_matrix=Matrix.Translation((0, -6.5, 0))),
    ],
    expected_dims={"x": (7.99, 8.01), "y": (4.05, 4.15), "z": (3.85, 3.95)},
    pivot_checks=[
        {"type": "min_z", "value": 0.0, "part": "SM_HV_Env_TheatreStage_01"},
        {"type": "bound", "axis": "x", "side": "min", "value": -3.0, "tol": 0.001, "part": "SM_HV_Env_TheatreStage_01"},
        {"type": "bound", "axis": "x", "side": "max", "value": 3.0, "tol": 0.001, "part": "SM_HV_Env_TheatreStage_01"},
        {"type": "min_z", "value": 0.0, "part": "SM_HV_Env_TheatreSeating_01"},
        {"type": "footprint_center", "xy": (0.0, 0.0), "part": "SM_HV_Env_TheatreSeating_01"},
    ],
    interactive=False,
    optical_axis_height_m=None,
    optical_notes={"screen_m": [round(SCR_W, 4), round(SCR_H, 4)], "seats": 32,
                   "dimensions_note": "dimensions_m is the bounding box of both meshes at identity (they overlap); "
                                      "see parts.* for each mesh."},
    simplifications=["Low-priority simplified asset: block seating with simple cushions, no armrests or aisle rails.",
                     "Stage lighting rig not modelled."],
    preview_samples=32,
)

if __name__ == "__main__":
    hv.run(SPEC, __file__)
