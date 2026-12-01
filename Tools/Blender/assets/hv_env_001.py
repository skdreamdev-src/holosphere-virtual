"""HV_ENV_001 - Modular Research Laboratory Kit (separate meshes on a 4 m grid).

Pieces and pivots (all z = 0 at finished floor level unless stated):
  FloorTile4x4      4 x 4 m, sixteen 1 m tiles with V-seams; pivot = centre of the walking surface (top, z = 0).
  WallPanel4x4      4 m wide (Y) x 4 m high; room face at x = 0 facing +X, 0.15 m deep towards -X; recessed
                    light channel at 2.92-2.98 m and a 0.10 m base recess for the trim; pivot = room-face bottom centre.
  WallPanelDoor4x4  same panel with a 1.6 x 2.7 m opening for the door frame.
  DoorFrame         portal lining the opening (1.4 x 2.6 m clear); pivot = floor centre of the opening, room-face plane.
  CeilingPanel4x4   coffered panel with a 2.4 m soft-light diffuser; pivot = centre of the visible underside (z = 0);
                    place it at the ceiling height (4.0 m).
  Trim4m            skirting with cyan floor-wash line; same pivot as the wall panel so it snaps at identity.
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import hv_lib as hv  # noqa: E402
from mathutils import Matrix  # noqa: E402

W = 4.0
WALL_D, PANEL_D = 0.15, 0.03
BASE_Z, CH_Z0, CH_Z1 = 0.10, 2.90, 3.00        # base recess top, light channel bottom/top
DOOR_W, DOOR_H = 1.6, 2.7                      # wall opening (frame outer)
CLEAR_W, CLEAR_H = 1.4, 2.6                    # door clear opening


def bev(ctx, ob, w):
    return hv.bevel(ob, ctx.bevel(w), ctx.bevel_segments)


def build_floor(ctx: hv.Ctx):
    if ctx.lod == 2:
        return [hv.box((W, W, 0.05), (0, 0, -0.025), "M_HV_FloorResin", "slab")], []
    objs = [hv.box((W, W, 0.0198), (0, 0, -0.0401), "M_HV_GraphiteAnodized", "substrate")]
    for i in range(4):
        for j in range(4):
            t = hv.box((1.0, 1.0, 0.03), (-1.5 + i, -1.5 + j, -0.015), "M_HV_FloorResin", "tile")
            objs.append(bev(ctx, t, 0.004))
    hulls = [hv.hull_from_points(hv.hull_box((W, W, 0.05), (0, 0, -0.025)), "c_floor")] if ctx.lod == 0 else []
    return objs, hulls


def wall_shells(ctx, door: bool):
    objs = [hv.box((WALL_D - PANEL_D, W, 4.0), (-(WALL_D + PANEL_D) / 2, 0, 2.0), "M_HV_GraphiteAnodized", "backing")]
    if ctx.lod == 2:
        objs.append(hv.box((PANEL_D, W, CH_Z0 - BASE_Z), (-PANEL_D / 2, 0, (CH_Z0 + BASE_Z) / 2), "M_HV_WallComposite", "lower"))
        objs.append(hv.box((PANEL_D, W, 4.0 - CH_Z1), (-PANEL_D / 2, 0, (4.0 + CH_Z1) / 2), "M_HV_WallComposite", "upper"))
    else:
        for k in range(4):
            y = -1.5 + k
            for z0, z1 in ((BASE_Z, CH_Z0), (CH_Z1, 4.0)):
                p = hv.box((PANEL_D, 0.996, z1 - z0), (-PANEL_D / 2, y, (z0 + z1) / 2), "M_HV_WallComposite", "panel")
                objs.append(bev(ctx, p, 0.004))
    # recessed light channel: soft white diffuser + fine cyan accent line
    objs.append(hv.box((0.012, W - 0.01, 0.050), (-PANEL_D - 0.0005 + 0.006, 0, (CH_Z0 + CH_Z1) / 2), "M_HV_EmissiveWhite", "light"))
    if ctx.medium:
        objs.append(hv.box((0.010, W - 0.01, 0.006), (-PANEL_D + 0.005, 0, CH_Z0 + 0.0075), "M_HV_EmissiveCyan", "accent"))
    if door:
        def opening():
            return [hv.box((0.4, DOOR_W, DOOR_H + 0.01), (-0.1, 0, (DOOR_H - 0.01) / 2), None, "door_cut")]
        cut = []
        for o in objs:
            mn, mx = hv.world_bbox([o])
            if mn.z < DOOR_H and mx.y > -DOOR_W / 2 and mn.y < DOOR_W / 2:
                cut.append(o)
        keep = [o for o in objs if o not in cut]
        objs = keep + hv.cut_each(cut, opening)
    return objs


def wall_hulls(door: bool):
    if not door:
        return [hv.hull_from_points(hv.hull_box((WALL_D, W, 4.0), (-WALL_D / 2, 0, 2.0)), "c_wall")]
    side = (W - DOOR_W) / 2
    return [hv.hull_from_points(hv.hull_box((WALL_D, side, 4.0), (-WALL_D / 2, s * (DOOR_W / 2 + side / 2), 2.0)), "c_side")
            for s in (-1, 1)] + [hv.hull_from_points(hv.hull_box((WALL_D, DOOR_W, 4.0 - DOOR_H),
                                                                 (-WALL_D / 2, 0, (4.0 + DOOR_H) / 2)), "c_head")]


def build_wall(ctx: hv.Ctx):
    return wall_shells(ctx, False), (wall_hulls(False) if ctx.lod == 0 else [])


def build_wall_door(ctx: hv.Ctx):
    return wall_shells(ctx, True), (wall_hulls(True) if ctx.lod == 0 else [])


def build_door_frame(ctx: hv.Ctx):
    hw, cw = DOOR_W / 2, CLEAR_W / 2
    poly = [(-hw, 0.0), (-cw, 0.0), (-cw, CLEAR_H), (cw, CLEAR_H), (cw, 0.0), (hw, 0.0), (hw, DOOR_H), (-hw, DOOR_H)]
    fr = hv.prism(poly, -WALL_D - 0.02, 0.02, "M_HV_GraphiteAnodized", "YZ", "frame")
    fr = bev(ctx, fr, 0.006)
    g, ins = hv.status_strip((-0.065, 0, CLEAR_H), (0, 0, -1), (0, 1, 0), CLEAR_W - 0.10, 0.020, ctx, depth=0.004)
    if g is not None:
        fr = hv.boolean(fr, [g])
    objs = [fr, ins]
    g2, amber = hv.status_strip((0.02, cw + 0.05, 1.45), (1, 0, 0), (0, 0, 1), 0.12, 0.016, ctx, "M_HV_EmissiveAmber", 0.004)
    if g2 is not None:
        objs[0] = hv.boolean(objs[0], [g2])
    objs.append(amber)
    hulls = []
    if ctx.lod == 0:
        d = WALL_D + 0.04
        hulls = [hv.hull_from_points(hv.hull_box((d, hw - cw, CLEAR_H), (-WALL_D / 2, s * (hw + cw) / 2, CLEAR_H / 2)), "c_jamb")
                 for s in (-1, 1)]
        hulls.append(hv.hull_from_points(hv.hull_box((d, DOOR_W, DOOR_H - CLEAR_H), (-WALL_D / 2, 0, (DOOR_H + CLEAR_H) / 2)), "c_head"))
    return objs, hulls


def build_ceiling(ctx: hv.Ctx):
    objs = []
    for s in (-1, 1):
        objs.append(bev(ctx, hv.box((W, 0.2, 0.15), (0, s * 1.9, 0.075), "M_HV_WallComposite", "frame_x"), 0.004))
        objs.append(bev(ctx, hv.box((0.2, W - 0.4, 0.15), (s * 1.9, 0, 0.075), "M_HV_WallComposite", "frame_y"), 0.004))
    objs.append(hv.box((W - 0.4, W - 0.4, 0.09), (0, 0, 0.105), "M_HV_GraphiteAnodized", "field"))
    objs.append(bev(ctx, hv.box((2.4, 2.4, 0.017), (0, 0, 0.0535), "M_HV_EmissiveWhite", "diffuser"), 0.003))
    hulls = [hv.hull_from_points(hv.hull_box((W, W, 0.15), (0, 0, 0.075)), "c_ceiling")] if ctx.lod == 0 else []
    return objs, hulls


def build_trim(ctx: hv.Ctx):
    poly = [(-PANEL_D, 0.0), (0.015, 0.0), (0.015, 0.085), (0.005, BASE_Z), (-PANEL_D, BASE_Z)]
    tr = hv.prism(poly, -W / 2, W / 2, "M_HV_GraphiteAnodized", "XZ", "trim")
    tr = bev(ctx, tr, 0.002)
    g, ins = hv.status_strip((0.015, 0, 0.025), (1, 0, 0), (0, 1, 0), W - 0.04, 0.008, ctx, depth=0.003)
    if g is not None:
        tr = hv.boolean(tr, [g])
    return [tr, ins], []


R180 = Matrix.Rotation(math.pi, 4, "Z")
SPEC = hv.AssetSpec(
    asset_id="HV_ENV_001",
    asset_name="Modular Research Laboratory Kit",
    category="room_kit",
    description="Modular 4 m kit: floor tile (16 x 1 m resin tiles), wall panel with recessed soft-light channel and cyan "
                "accent, wall panel with door opening, graphite door frame with cyan head light and amber status light, "
                "coffered ceiling panel with 2.4 m diffuser, skirting trim with cyan floor-wash line.",
    parts=[
        hv.Part(name="SM_HV_Env_FloorTile4x4_01", build=build_floor,
                ue_path="/Game/Environments/ResearchLaboratory/Modular/SM_HV_Env_FloorTile4x4_01",
                pivot_note="Centre of the walking surface (top face at z = 0). Grid 4 m.", tri_budget=10000),
        hv.Part(name="SM_HV_Env_WallPanel4x4_01", build=build_wall,
                ue_path="/Game/Environments/ResearchLaboratory/Modular/SM_HV_Env_WallPanel4x4_01",
                pivot_note="Bottom centre of the room face (x = 0 plane, faces +X); panel extends 0.15 m towards -X.",
                tri_budget=10000, preview_matrix=Matrix.Translation((2, 0, 0)) @ R180),
        hv.Part(name="SM_HV_Env_WallPanelDoor4x4_01", build=build_wall_door,
                ue_path="/Game/Environments/ResearchLaboratory/Modular/SM_HV_Env_WallPanelDoor4x4_01",
                pivot_note="As WallPanel4x4; 1.6 x 2.7 m opening centred on the pivot.", tri_budget=10000,
                preview_matrix=Matrix.Translation((0, 2, 0)) @ Matrix.Rotation(-math.pi / 2, 4, "Z")),
        hv.Part(name="SM_HV_Env_DoorFrame_01", build=build_door_frame,
                ue_path="/Game/Environments/ResearchLaboratory/Modular/SM_HV_Env_DoorFrame_01",
                pivot_note="Floor centre of the opening in the room-face plane; place at the door wall's transform.",
                sockets=[("DoorwayCenter", (0.0, 0.0, CLEAR_H / 2))], tri_budget=10000,
                preview_matrix=Matrix.Translation((0, 2, 0)) @ Matrix.Rotation(-math.pi / 2, 4, "Z")),
        hv.Part(name="SM_HV_Env_CeilingPanel4x4_01", build=build_ceiling,
                ue_path="/Game/Environments/ResearchLaboratory/Modular/SM_HV_Env_CeilingPanel4x4_01",
                pivot_note="Centre of the visible underside (z = 0); panel extends 0.15 m up. Place at z = 4.0 m.",
                tri_budget=10000, preview_matrix=Matrix.Translation((-4.4, 0, 0.15)) @ Matrix.Rotation(math.pi, 4, "X")),
        hv.Part(name="SM_HV_Env_Trim4m_01", build=build_trim,
                ue_path="/Game/Environments/ResearchLaboratory/Modular/SM_HV_Env_Trim4m_01",
                pivot_note="Same as the wall panel (room-face bottom centre) so it snaps at identity.",
                tri_budget=10000, needs_collision=False, preview_matrix=Matrix.Translation((2, 0, 0)) @ R180),
    ],
    expected_dims={"x": (3.99, 4.01), "y": (3.99, 4.01), "z": (4.04, 4.06)},
    pivot_checks=[
        {"type": "max_z", "value": 0.0, "part": "SM_HV_Env_FloorTile4x4_01"},
        {"type": "footprint_center", "xy": (0.0, 0.0), "top": True, "part": "SM_HV_Env_FloorTile4x4_01"},
        {"type": "min_z", "value": 0.0, "part": "SM_HV_Env_WallPanel4x4_01"},
        {"type": "bound", "axis": "x", "side": "max", "value": 0.0, "part": "SM_HV_Env_WallPanel4x4_01"},
        {"type": "bound", "axis": "y", "side": "min", "value": -2.0, "part": "SM_HV_Env_WallPanel4x4_01"},
        {"type": "bound", "axis": "x", "side": "max", "value": 0.0, "part": "SM_HV_Env_WallPanelDoor4x4_01"},
        {"type": "min_z", "value": 0.0, "part": "SM_HV_Env_DoorFrame_01"},
        {"type": "bound", "axis": "x", "side": "max", "value": 0.02, "part": "SM_HV_Env_DoorFrame_01"},
        {"type": "min_z", "value": 0.0, "part": "SM_HV_Env_CeilingPanel4x4_01"},
        {"type": "footprint_center", "xy": (0.0, 0.0), "part": "SM_HV_Env_CeilingPanel4x4_01"},
        {"type": "min_z", "value": 0.0, "part": "SM_HV_Env_Trim4m_01"},
        {"type": "bound", "axis": "x", "side": "max", "value": 0.015, "part": "SM_HV_Env_Trim4m_01"},
    ],
    interactive=False,
    optical_axis_height_m=None,
    optical_notes={"grid_m": 4.0, "ceiling_height_m": 4.0, "door_clear_opening_m": [CLEAR_W, CLEAR_H],
                   "light_channel_z_m": [CH_Z0, CH_Z1]},
    simplifications=["Kit pieces are untextured PBR colour materials; tiling detail textures can be added in UE.",
                     "Preview shows an exploded layout (ceiling panel flipped beside the floor)."],
    preview_samples=32,
)

if __name__ == "__main__":
    hv.run(SPEC, __file__)
