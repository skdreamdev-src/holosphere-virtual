"""Procedural surface textures for the HOLOSPHERE laboratory (original work, Project-Original licence).

  python -I Tools/Textures/generate_textures.py          # writes Art/Textures/*.png + texture_manifest.json

Every texture is deterministic (fixed seeds) and tiles seamlessly: noise is filtered in the frequency domain, so it
is periodic by construction, and patterns use whole periods per tile. Two images per surface:
  T_HV_<Set>_M.png  masks, linear: R feature mask (holes, flecks), G roughness detail (0.5 = neutral), B cavity (1 = open)
  T_HV_<Set>_N.png  tangent-space normal from a height field: X = -dh/du (columns), Y = -dh/dv (rows), Z up; RGB = n*0.5+0.5
The material (Tools/Unreal/build_materials.py, M_HV_Master_Textured) projects them in world space (triplanar), so the
meshes need no UVs. Tile sizes are physical: the breadboard tile is 100 mm with M6 clearance holes on a 25 mm grid.
"""
import hashlib
import json
import os

import numpy as np
from PIL import Image

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(ROOT, "Art", "Textures")


def periodic_noise(n, seed, f_lo, f_hi, aniso=1.0):
    """Band-limited periodic noise in [-1, 1]: white noise filtered to radial frequencies [f_lo, f_hi] cycles/tile.
    aniso > 1 stretches features along u (columns), i.e. suppresses frequency along u."""
    rng = np.random.default_rng(seed)
    w = rng.standard_normal((n, n))
    fy = np.fft.fftfreq(n)[:, None] * n
    fx = np.fft.fftfreq(n)[None, :] * n
    r = np.sqrt((fx * aniso) ** 2 + fy ** 2)
    band = np.exp(-0.5 * (np.log(np.maximum(r, 1e-6) / np.sqrt(f_lo * f_hi)) / (0.5 * np.log(f_hi / f_lo) + 0.35)) ** 2)
    band[0, 0] = 0.0
    out = np.real(np.fft.ifft2(np.fft.fft2(w) * band))
    return out / (np.abs(out).max() + 1e-12)


def normal_from_height(h, strength):
    """Height in arbitrary units -> tangent-space normal (periodic central differences)."""
    du = (np.roll(h, -1, axis=1) - np.roll(h, 1, axis=1)) * 0.5
    dv = (np.roll(h, -1, axis=0) - np.roll(h, 1, axis=0)) * 0.5
    nx, ny, nz = -du * strength, -dv * strength, np.ones_like(h)
    inv = 1.0 / np.sqrt(nx * nx + ny * ny + nz * nz)
    return np.stack([nx * inv, ny * inv, nz * inv], axis=-1)


def save_rgb(name, rgb):
    img = (np.clip(rgb, 0.0, 1.0) * 255.0 + 0.5).astype(np.uint8)
    path = os.path.join(OUT, name)
    Image.fromarray(img, "RGB").save(path, optimize=True)
    return path


def save_set(name, mask_r, rough_g, cavity_b, height, strength, info):
    m = save_rgb("T_HV_%s_M.png" % name, np.stack([mask_r, rough_g, cavity_b], axis=-1))
    n = save_rgb("T_HV_%s_N.png" % name, normal_from_height(height, strength) * 0.5 + 0.5)
    return [dict(info, file=os.path.relpath(p, ROOT).replace("\\", "/")) for p in (m, n)]


def resin_floor(n=1024):
    mott = periodic_noise(n, 11, 2, 6)
    fine = periodic_noise(n, 12, 120, 300)
    peel = periodic_noise(n, 13, 30, 80)
    flecks = (periodic_noise(n, 14, 150, 400) > 0.55).astype(float) * (periodic_noise(n, 15, 3, 8) > -0.2)
    return save_set("ResinFloor", flecks, 0.5 + 0.18 * mott + 0.06 * fine, 1.0 - 0.06 * np.abs(fine), 0.6 * peel + 0.25 * fine, 2.0,
                    dict(surface="Dark resin floor: mottling, orange peel, sparse light aggregate flecks", tile_cm=200))


def wall_composite(n=1024):
    grain = periodic_noise(n, 21, 60, 220, aniso=8.0)   # long horizontal fibres
    wave = periodic_noise(n, 22, 2, 5)
    mott = periodic_noise(n, 23, 3, 10)
    return save_set("WallComposite", np.zeros((n, n)), 0.5 + 0.12 * mott + 0.05 * grain, 1.0 - 0.04 * (grain > 0.4), 0.5 * grain + 0.8 * wave, 1.5,
                    dict(surface="Composite wall panel: fine fibre grain, gentle waviness", tile_cm=120))


def brushed_metal(n=512):
    streak = periodic_noise(n, 31, 40, 250, aniso=25.0)
    mott = periodic_noise(n, 32, 2, 6)
    return save_set("BrushedMetal", np.zeros((n, n)), 0.5 + 0.16 * streak + 0.08 * mott, np.ones((n, n)), streak, 1.2,
                    dict(surface="Brushed / bead-blasted anodised aluminium: directional streaks", tile_cm=20))


def polymer(n=512):
    stipple = periodic_noise(n, 41, 40, 120)
    mott = periodic_noise(n, 42, 3, 8)
    return save_set("Polymer", np.zeros((n, n)), 0.5 + 0.1 * stipple + 0.08 * mott, 1.0 - 0.05 * np.clip(-stipple, 0, 1), stipple, 2.5,
                    dict(surface="Moulded polymer / rubber stipple", tile_cm=8))


def fabric(n=512, threads=32):
    v, u = np.mgrid[0:n, 0:n] / n * threads
    warp = np.sin(np.pi * u) ** 2                     # threads along v, one per unit of u
    weft = np.sin(np.pi * v) ** 2
    over = (np.floor(u) + np.floor(v)) % 2           # plain weave: alternate which thread is on top
    h = np.where(over > 0, warp * 0.6 + weft * 0.4, weft * 0.6 + warp * 0.4)
    fuzz = periodic_noise(n, 51, 100, 250)
    return save_set("Fabric", np.zeros((n, n)), 0.5 + 0.08 * fuzz, 0.75 + 0.25 * h, h + 0.15 * fuzz, 3.0,
                    dict(surface="Plain-weave upholstery fabric, 32 threads per tile", tile_cm=4))


def breadboard(n=1024, holes=4, tile_mm=100.0, hole_d_mm=6.6, chamfer_mm=0.6):
    px_per_mm = n / tile_mm
    pitch = n / holes
    v, u = np.mgrid[0:n, 0:n] + 0.5
    du = (u % pitch) - pitch / 2
    dv = (v % pitch) - pitch / 2
    r_mm = np.sqrt(du * du + dv * dv) / px_per_mm
    r0 = hole_d_mm / 2
    hole = np.clip((r0 + 0.08 - r_mm) / 0.16, 0, 1)                   # 1 inside the bore, anti-aliased edge
    chamfer = np.clip((r0 + chamfer_mm - r_mm) / chamfer_mm, 0, 1)   # 0 outside, 1 at the bore edge
    height = -0.5 * chamfer - 2.0 * hole
    lap = periodic_noise(n, 61, 150, 450)                             # lapped / ground top surface
    swirl = periodic_noise(n, 62, 8, 30, aniso=3.0)
    rough = 0.5 + 0.05 * lap + 0.06 * swirl + 0.15 * chamfer * (1 - hole)
    return save_set("Breadboard", hole, rough, 1.0 - 0.55 * chamfer, height + 0.02 * lap, 6.0,
                    dict(surface="Optical breadboard top: M6 clearance holes (6.6 mm) on a 25 mm grid, 0.6 mm chamfer", tile_cm=tile_mm / 10.0))


def main():
    os.makedirs(OUT, exist_ok=True)
    records = []
    for fn in (resin_floor, wall_composite, brushed_metal, polymer, fabric, breadboard):
        records += fn()
    for r in records:
        with open(os.path.join(ROOT, r["file"]), "rb") as f:
            r["sha256"] = hashlib.sha256(f.read()).hexdigest()
        r["licence"] = "Project-Original"
        r["generator"] = "Tools/Textures/generate_textures.py"
    with open(os.path.join(OUT, "texture_manifest.json"), "w", encoding="utf-8") as f:
        json.dump({"textures": records}, f, indent=2)
    print("%d textures written to %s" % (len(records), OUT))


if __name__ == "__main__":
    main()
