"""HV_ENV_002 - Central Holographic Chamber (room-scale, ~3 m diameter).

Original HOLOSPHERE design in five meshes that share the floor-centre pivot and assemble at identity:
  * Platform: stepped circular plinth with toe recess, cyan inlay ring, riser light, ceramic calibration disc
    and three tapered blade pylons (family silhouette) with inner light strips.
  * Ring: overhead halo ring with inner and underside light bands and six decorative visualisation nodes.
  * VisVolume: closed transparent visualisation volume (cylinder with elliptical dome) for UE translucency.
  * ProjectionBase: dark stepped base on the stage with a cyan skirt band, a cyan projection ring on the collar and
    a glowing light-engine disc under the sphere (art direction: DESIGN/concept_images master concept board).
  * Sphere: closed glass presentation sphere (r = 1.0 m, centre 1.50 m) that encloses the chamber display.
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import hv_lib as hv  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

TIER_Z, STAGE_Z = 0.18, 0.25
R_OUT, R_STAGE, R_DISC = 1.50, 1.25, 0.80
PYLON_ANGLES = (90.0, 210.0, 330.0)        # open towards -Y (front access)
RING_Z0, RING_Z1, RING_R0, RING_R1 = 2.55, 2.75, 1.24, 1.44
VOL_R, VOL_Z0, VOL_ZC, VOL_ZT = 0.78, 0.254, 2.00, 2.40
SPH_R, SPH_C = 1.00, 1.50                  # glass sphere: radius and centre height (top 2.50 m, under the ring)
COLLAR_Z, COLLAR_RI, COLLAR_RO = 0.69, 0.575, 0.73
PLATE_Z = 0.56                             # light-engine plate inside the collar


def ring_lathe(z0, z1, r0, r1, seg, mat, name):
    return hv.lathe([(z0, r0), (z0, r1), (z1, r1), (z1, r0)], seg, mat, "Z", (0, 0, 0), name)


def pylon(ctx, ang_deg):
    t0, t1, rz0, rz1 = 0.10, 0.06, 1.32, 1.44
    poly = [(-t0, TIER_Z - 0.005), (t0, TIER_Z - 0.005), (t1, RING_Z0 + 0.01), (-t1, RING_Z0 + 0.01)]
    p = hv.prism(poly, rz0, rz1, "M_HV_GraphiteAnodized", "YZ", "pylon")
    p = hv.bevel(p, ctx.bevel(0.006), ctx.bevel_segments)
    parts = [p]
    g, ins = hv.status_strip((rz0, 0, 1.40), (-1, 0, 0), (0, 0, 1), 1.80, 0.022, ctx, depth=0.004)
    if g is not None:
        parts[0] = hv.boolean(parts[0], [g])
    parts.append(ins)
    foot = hv.box((0.17, 0.26, 0.06), ((rz0 + rz1) / 2, 0, TIER_Z + 0.025), "M_HV_InstrumentGray", "foot")
    parts.append(hv.bevel(foot, ctx.bevel(0.008), ctx.bevel_segments))
    rot = Matrix.Rotation(math.radians(ang_deg), 4, "Z")
    for o in parts:
        hv.xform(o, rot)
    return parts


def build_platform(ctx: hv.Ctx):
    seg = ctx.seg(128, 32)
    g = ctx.medium
    prof = [(0.0, 0.0), (0.0, 1.44), (0.05, 1.44), (0.05, R_OUT), (TIER_Z - 0.015, R_OUT), (TIER_Z, R_OUT - 0.015)]
    if g:
        prof += [(TIER_Z, 1.39), (TIER_Z - 0.010, 1.39), (TIER_Z - 0.010, 1.37), (TIER_Z, 1.37)]
    prof += [(TIER_Z, R_STAGE)]
    if g:
        prof += [(0.200, R_STAGE), (0.200, R_STAGE - 0.008), (0.215, R_STAGE - 0.008), (0.215, R_STAGE)]
    prof += [(STAGE_Z - 0.010, R_STAGE), (STAGE_Z, R_STAGE - 0.010), (STAGE_Z, R_DISC), (STAGE_Z - 0.0045, R_DISC),
             (STAGE_Z - 0.0045, 0.0)]
    objs = [hv.lathe(prof, seg, "M_HV_GraphiteAnodized", "Z", (0, 0, 0), "platform")]
    if g:
        objs.append(ring_lathe(TIER_Z - 0.008, TIER_Z - 0.002, 1.372, 1.388, seg, "M_HV_EmissiveCyan", "inlay"))
        objs.append(hv.lathe([(0.2015, R_STAGE - 0.0075), (0.2015, R_STAGE - 0.002), (0.2135, R_STAGE - 0.002),
                              (0.2135, R_STAGE - 0.0075)], seg, "M_HV_EmissiveCyan", "Z", (0, 0, 0), "riser"))
    else:
        objs.append(ring_lathe(TIER_Z - 0.004, TIER_Z + 0.001, 1.372, 1.388, seg, "M_HV_EmissiveCyan", "inlay"))
    # ceramic calibration disc with concentric grooves (dark rings inset)
    dz = STAGE_Z + 0.002
    dprof = [(STAGE_Z - 0.0040, 0.0), (STAGE_Z - 0.0040, R_DISC - 0.002), (dz - 0.002, R_DISC - 0.002), (dz, R_DISC - 0.004)]
    if g:
        for rr in (0.60, 0.40, 0.20):
            dprof += [(dz, rr + 0.004), (dz - 0.002, rr + 0.004), (dz - 0.002, rr - 0.004), (dz, rr - 0.004)]
    dprof += [(dz, 0.0)]
    disc = hv.lathe(dprof, seg, "M_HV_CoolWhiteCeramic", "Z", (0, 0, 0), "disc")
    if ctx.fine:
        top = hv.surface_frame((0, 0, dz), (0, 0, 1), (0, 1, 0))
        ticks = hv.radial_tick_polys(36, 0.78, lambda i: 0.70 if i % 3 == 0 else 0.74, 0.004)
        cross = [hv.rrect(0.10, 0.003, 0, 0, 0.12 * c, 0) for c in (-1, 1)] + [hv.rrect(0.003, 0.10, 0, 0, 0, 0.12 * c) for c in (-1, 1)]
        disc = hv.engrave(disc, ticks + cross, top, 0.0015, "M_HV_MarkingDark")
    objs.append(disc)
    if g:
        for rr in (0.60, 0.40, 0.20):
            objs.append(ring_lathe(dz - 0.0019, dz - 0.0006, rr - 0.0035, rr + 0.0035, seg, "M_HV_MarkingDark", "cal"))
    for a in PYLON_ANGLES:
        objs += pylon(ctx, a)

    hulls = []
    if ctx.lod == 0:
        hulls = [hv.hull_from_points(hv.hull_cyl(R_OUT, 0.0, TIER_Z, "Z", (0, 0, 0), 24), "c_tier"),
                 hv.hull_from_points(hv.hull_cyl(R_STAGE, TIER_Z, STAGE_Z + 0.002, "Z", (0, 0, 0), 24), "c_stage")]
        for a in PYLON_ANGLES:
            rot = Matrix.Rotation(math.radians(a), 4, "Z")
            pts = [rot @ Vector((x, y * w, z)) for x in (1.32, 1.44) for z, w in ((TIER_Z, 0.13), (RING_Z0 + 0.01, 0.06))
                   for y in (-1, 1)]
            hulls.append(hv.hull_from_points(pts, "c_pylon"))
    return objs, hulls


def pod(ctx, ang_deg):
    th = math.radians(ang_deg)
    pos = Vector((1.30 * math.cos(th), 1.30 * math.sin(th), 2.40))
    d = (Vector((0, 0, 1.30)) - pos).normalized()
    m = Matrix.Translation(pos) @ Vector((1, 0, 0)).rotation_difference(d).to_matrix().to_4x4()
    seg = ctx.seg(24, 8)
    body = hv.lathe([(-0.10, 0.0), (-0.10, 0.030), (-0.08, 0.045), (0.04, 0.045), (0.05, 0.036), (0.05, 0.0)],
                    seg, "M_HV_InstrumentGray", "X", (0, 0, 0), "pod")
    parts = [body]
    if ctx.medium:
        parts.append(hv.cylinder(0.028, 0.045, 0.0545, seg, "M_HV_CoatedGlass", "X", (0, 0, 0), "lens"))
        parts.append(hv.tube(0.030, 0.0365, 0.046, 0.0535, seg, "M_HV_EmissiveCyan", "X", (0, 0, 0), "halo"))
    for o in parts:
        hv.xform(o, m)
    stem = hv.cylinder(0.016, 2.40, RING_Z0 + 0.02, ctx.seg(16, 6), "M_HV_GraphiteAnodized", "Z",
                       (1.32 * math.cos(th), 1.32 * math.sin(th), 0), "stem")
    return parts + [stem]


def build_ring(ctx: hv.Ctx):
    seg = ctx.seg(128, 32)
    c = 0.02 if ctx.lod < 2 else 0.0
    z0, z1, r0, r1 = RING_Z0, RING_Z1, RING_R0, RING_R1
    prof = [(z0, r0 + c), (z0, 1.31)]
    if ctx.medium:
        prof += [(z0 + 0.010, 1.31), (z0 + 0.010, 1.35), (z0, 1.35)]
    prof += [(z0, r1 - c), (z0 + c, r1), (z1 - c, r1), (z1, r1 - c), (z1, r0 + c), (z1 - c, r0)]
    if ctx.medium:
        prof += [(2.68, r0), (2.68, r0 + 0.010), (2.62, r0 + 0.010), (2.62, r0)]
    prof += [(z0 + c, r0)]
    objs = [hv.lathe(prof, seg, "M_HV_GraphiteAnodized", "Z", (0, 0, 0), "ring")]
    if ctx.medium:
        objs.append(ring_lathe(z0 + 0.002, z0 + 0.008, 1.312, 1.348, seg, "M_HV_EmissiveCyan", "under"))
        objs.append(ring_lathe(2.622, 2.678, r0 + 0.003, r0 + 0.009, seg, "M_HV_EmissiveCyan", "inner"))
    else:
        objs.append(ring_lathe(2.62, 2.68, r0 - 0.002, r0 + 0.004, seg, "M_HV_EmissiveCyan", "inner"))
    for i in range(6):
        objs += pod(ctx, 30.0 + 60.0 * i)
    hulls = []
    if ctx.lod == 0:
        n = 12
        for i in range(n):
            a0, a1 = 2 * math.pi * i / n, 2 * math.pi * (i + 1) / n
            pts = [Vector((r * math.cos(a), r * math.sin(a), z)) for r in (r0, r1) for a in (a0, a1) for z in (z0, z1)]
            hulls.append(hv.hull_from_points(pts, "c_ring"))
    return objs, hulls


def vol_profile(n):
    pts = [(VOL_Z0, 0.0), (VOL_Z0, VOL_R)]
    for i in range(n + 1):
        t = (math.pi / 2) * i / n
        pts.append((VOL_ZC + (VOL_ZT - VOL_ZC) * math.sin(t), VOL_R * math.cos(t)))
    return pts


def build_volume(ctx: hv.Ctx):
    vol = hv.lathe(vol_profile((12, 6, 3)[ctx.lod]), ctx.seg(96, 24), "M_HV_HoloVolume", "Z", (0, 0, 0), "volume")
    hulls = []
    if ctx.lod == 0:
        coarse = hv.lathe(vol_profile(3), 16, None, "Z", (0, 0, 0), "coarse")
        hulls = [hv.hull_of([coarse], "c_volume")]
        hv.remove(coarse)
    return [vol], hulls


def build_projection_base(ctx: hv.Ctx):
    seg = ctx.seg(128, 32)
    g = ctx.medium
    prof = [(STAGE_Z - 0.002, 0.0), (STAGE_Z - 0.002, 1.02), (0.300, 1.02), (0.310, 1.00), (0.440, 0.94), (0.450, 0.90),
            (0.470, 0.90), (0.480, 0.86), (0.600, 0.78), (0.620, 0.76), (COLLAR_Z - 0.010, COLLAR_RO + 0.010),
            (COLLAR_Z, COLLAR_RO), (COLLAR_Z, COLLAR_RI + 0.012), (COLLAR_Z - 0.008, COLLAR_RI),
            (PLATE_Z, COLLAR_RI), (PLATE_Z, 0.0)]
    objs = [hv.lathe(prof, seg, "M_HV_GraphiteAnodized", "Z", (0, 0, 0), "base")]
    # Projection ring on the collar top, skirt light band and the light-engine disc under the sphere (decorative).
    objs.append(ring_lathe(COLLAR_Z - 0.001, COLLAR_Z + 0.004, 0.600, 0.690, seg, "M_HV_EmissiveCyan", "projection_ring"))
    objs.append(ring_lathe(0.452, 0.468, 0.893, 0.903, seg, "M_HV_EmissiveCyan", "skirt_band"))
    objs.append(hv.cylinder(0.45, PLATE_Z - 0.001, PLATE_Z + 0.005, seg, "M_HV_EmissiveCyan", "Z", (0, 0, 0), "light_engine"))
    if g:
        objs.append(ring_lathe(0.296, 0.302, 1.018, 1.026, seg, "M_HV_InstrumentGray", "plinth_trim"))
    hulls = []
    if ctx.lod == 0:
        hulls = [hv.hull_from_points(hv.hull_cyl(1.02, STAGE_Z - 0.002, 0.45, "Z", (0, 0, 0), 24), "c_base_low"),
                 hv.hull_from_points(hv.hull_cyl(0.90, 0.45, COLLAR_Z, "Z", (0, 0, 0), 24), "c_base_high")]
    return objs, hulls


def sphere_profile(n):
    z0 = COLLAR_Z
    t0 = math.asin((z0 - SPH_C) / SPH_R)
    pts = [(z0, 0.0)]
    for i in range(n + 1):
        t = t0 + (math.pi / 2 - t0) * i / n
        pts.append((SPH_C + SPH_R * math.sin(t), SPH_R * math.cos(t)))
    return pts


def build_sphere(ctx: hv.Ctx):
    sph = hv.lathe(sphere_profile((40, 20, 10)[ctx.lod]), ctx.seg(96, 24), "M_HV_ChamberGlass", "Z", (0, 0, 0), "sphere")
    hulls = []
    if ctx.lod == 0:
        coarse = hv.lathe(sphere_profile(6), 16, None, "Z", (0, 0, 0), "coarse")
        hulls = [hv.hull_of([coarse], "c_sphere")]
        hv.remove(coarse)
    return [sph], hulls


SPEC = hv.AssetSpec(
    asset_id="HV_ENV_002",
    asset_name="Central Holographic Chamber",
    category="chamber",
    description="3 m circular presentation platform with toe recess, cyan inlay ring and riser light, ceramic calibration "
                "disc, three tapered blade pylons carrying an overhead halo ring (light bands, six decorative "
                "visualisation nodes), a separate closed transparent visualisation volume, and a glass presentation "
                "sphere (r = 1.0 m) on a dark projection base with cyan light rings.",
    parts=[
        hv.Part(name="SM_HV_Chamber_Platform_01", build=build_platform,
                ue_path="/Game/Environments/ResearchLaboratory/Chamber/SM_HV_Chamber_Platform_01",
                pivot_note="Floor centre of the platform (z = 0 is the floor). Stage top at z = 0.25 m.",
                sockets=[("StageCenter", (0.0, 0.0, STAGE_Z + 0.002)), ("VolumeCenter", (0.0, 0.0, 1.30))],
                tri_budget=30000),
        hv.Part(name="SM_HV_Chamber_Ring_01", build=build_ring,
                ue_path="/Game/Environments/ResearchLaboratory/Chamber/SM_HV_Chamber_Ring_01",
                pivot_note="Floor centre (shared). The ring may rotate about the world Z axis through this pivot.",
                tri_budget=20000),
        hv.Part(name="SM_HV_Chamber_VisVolume_01", build=build_volume,
                ue_path="/Game/Environments/ResearchLaboratory/Chamber/SM_HV_Chamber_VisVolume_01",
                pivot_note="Floor centre (shared). Closed solid for a translucent / volumetric UE material.",
                tri_budget=8000),
        hv.Part(name="SM_HV_Chamber_ProjectionBase_01", build=build_projection_base,
                ue_path="/Game/Environments/ResearchLaboratory/Chamber/SM_HV_Chamber_ProjectionBase_01",
                pivot_note="Floor centre (shared). Sits on the stage (z = 0.25 m); collar top at z = 0.69 m.",
                sockets=[("SphereCenter", (0.0, 0.0, SPH_C))],
                tri_budget=20000),
        hv.Part(name="SM_HV_Chamber_Sphere_01", build=build_sphere,
                ue_path="/Game/Environments/ResearchLaboratory/Chamber/SM_HV_Chamber_Sphere_01",
                pivot_note="Floor centre (shared). Closed glass shell, centre z = 1.50 m, r = 1.0 m, base disc at the collar.",
                tri_budget=12000),
    ],
    expected_dims={"x": (2.99, 3.01), "y": (2.99, 3.01), "z": (2.74, 2.80)},
    pivot_checks=[
        {"type": "min_z", "value": 0.0, "part": "SM_HV_Chamber_Platform_01"},
        {"type": "footprint_center", "xy": (0.0, 0.0), "part": "SM_HV_Chamber_Platform_01", "z_max": 0.001},
        {"type": "material_center", "material": "M_HV_HoloVolume", "expected": (0.0, 0.0, 0.0), "axes": "XY", "tol": 0.001},
    ],
    interactive=True,
    optical_axis_height_m=None,
    optical_notes={
        "visualisation_volume": f"Cylinder r = {VOL_R} m from z = {VOL_Z0} to {VOL_ZC} m with an elliptical dome to "
                                f"{VOL_ZT} m; volume centre socket at (0, 0, 1.30) m.",
        "presentation_sphere": f"Glass sphere r = {SPH_R} m centred at z = {SPH_C} m, cut at the collar (z = {COLLAR_Z} m); "
                               "it encloses the 1.28 x 1.40 m chamber display and its depth slices.",
        "scientific_note": "The chamber is a presentation space for simulated results. The halo nodes, projection ring, "
                           "light engine and glass sphere are decorative; no physical holographic projection or display "
                           "device is implied.",
    },
    simplifications=["Platform and pylons are one mesh; the ring is separate so it can rotate in cinematic mode.",
                     "Calibration rings are decorative (0.2 / 0.4 / 0.6 m radii) and not tied to solver units."],
    preview_samples=32,
)

if __name__ == "__main__":
    hv.run(SPEC, __file__)
