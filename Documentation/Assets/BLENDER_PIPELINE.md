# Blender asset pipeline (original procedural models)

Status: **Blender side complete and validated; UE import test pending.** Every asset in `Art/Models` passes the Blender
gates below (see each `validation.json`). Import into UE 5.8 has not been run yet (section 9 lists what to check).

Implements: `BLENDER/BLENDER_AUTOMATION_SPEC.md`, `BLENDER/MODEL_QUALITY_STANDARD.md`, `DESIGN/MODELING_PIPELINE_BLENDER.md`,
ADR-002 (no Nanite dependence → authored LODs), ADR-003 (units/axes), ADR-009 (public repository → original assets only).
How to run: `Tools/Blender/README.md`.

## 1. Principles

- Every model is generated from code (`Tools/Blender/assets/hv_<id>.py` + `Tools/Blender/hv_lib.py`). No downloads, no
  external meshes, textures, HDRIs or fonts. Numerals and scales are original geometry (segmented glyphs, ticks).
- No brand marks, logos or text; silhouettes are original HOLOSPHERE designs, not copies of commercial products.
- Mesh geometry is visual. Optical behaviour (focal length, reflectivity, grating period, pixel pitch, aperture radius…)
  comes from solver parameters, never from mesh dimensions. Each `metadata.json` says so in `optical_notes`.
- Builds are deterministic and idempotent (no randomness; generators rebuild from a factory-empty scene).

## 2. Units, axes, pivots

| Item | Convention |
|---|---|
| Units | Blender metric, unit scale 1.0, 1 BU = 1 m. |
| Axes | +Z up. Bench instruments: optical axis along **+X** (beam travels +X), at **z = 0.125 m** above the base plane. |
| UE mapping | `UE = (X, -Y, Z) * 100` (left-handed cm), same as `Documentation/Engineering/CODING_CONVENTIONS.md`. Blender +X → UE +X (forward), +Z → +Z. |
| Bench instrument pivot | Bottom-centre of the shared carriage base (sits on the carriage's `SOCKET_Instrument`). |
| Bench rail | Centre of the rail mounting (bottom) face. Carriage: rail-contact datum (centre on the rail top surface). |
| Room-scale | Floor centre (floor tile: centre of the walking surface, top at z = 0; wall/trim/door: bottom centre of the room face, x = 0 plane facing +X; ceiling: centre of the visible underside, place at z = 4 m). |
| Movable sub-parts | Separate mesh with its pivot on its rotation axis, attached to a parent socket with zero offset (aperture-wheel disc → `SOCKET_WheelHub`). |

All transforms are applied: rotation 0, scale 1, object origin at the declared pivot (gate `transforms_applied`).

## 3. Naming

| Kind | Pattern | Example |
|---|---|---|
| Static mesh (object + mesh data) | `SM_HV_<Category>_<AssetName>_01` | `SM_HV_Lens_AdjustableMount_01` |
| Lower LODs | `<mesh>_LOD1`, `<mesh>_LOD2` (separate FBX files) | `SM_HV_Lens_AdjustableMount_01_LOD1` |
| Convex collision | `UCX_<mesh>_NN` (UE FBX convention) | `UCX_SM_HV_Lens_AdjustableMount_01_00` |
| Sockets | `SOCKET_<Name>` empties (UE static-mesh sockets) | `SOCKET_OpticalCenter` |
| Materials | `M_HV_<Name>` | `M_HV_GraphiteAnodized` |

## 4. Shared design language

- **Carriage base** (`hv_lib.bench_base`): 0.080 (X) × 0.100 (Y) × 0.012 m graphite plate, 6 mm corner radius,
  1.5 mm edge bevels, two through locating slots along X at y = ±0.032 m (30 × 6.5 mm, counterbored), two recessed
  socket-head fasteners, x = 0 index notches on both long edges, engraved +X beam arrow, cyan status strip on the
  operator (-Y) face. Every bench instrument uses it, so all instruments mount identically on the carriage pins.
- **Blade upright** (`hv_lib.blade_upright`): tapered blade in the YZ plane with a rounded lightening window.
- Bevels: 0.8–2 mm on small parts (2 segments LOD0, 1 segment LOD1, none LOD2); 4–10 mm on architecture.
- Recessed fasteners: counterbore + socket-head screw with hex socket. Engraving: 0.3–0.5 mm deep cuts whose walls/floor
  take a paint-fill material (white on dark, navy on light, amber for indices).
- Status grammar: cyan `M_HV_EmissiveCyan` = ready/normal, amber `M_HV_EmissiveAmber` = attention/emission active.

### Materials (simple Principled BSDF; no texture files)

| Material | Base colour | Metallic | Roughness | Notes |
|---|---|---|---|---|
| `M_HV_GraphiteAnodized` | #1E262F | 1.0 | 0.36 | palette graphite #111820; PBR base lifted for ~2 % specular |
| `M_HV_InstrumentGray` | #66727D | 1.0 | 0.42 | bead-blasted anodised aluminium |
| `M_HV_CoolWhiteCeramic` | #EAF2F5 | 0 | 0.32 | coat 0.3 |
| `M_HV_CoatedGlass` | #F4FAFC | 0 | 0.02 | transmission 1, IOR 1.517 |
| `M_HV_MattePolymer` / `M_HV_Rubber` | #1B232C / #0C0F12 | 0 | 0.70 / 0.92 | |
| `M_HV_MarkingWhite` / `Dark` / `Amber` | #EAF2F5 / #0B1724 / #FFB454 | 0 | 0.5–0.6 | engraving paint fill |
| `M_HV_EmissiveCyan` / `Amber` / `White` | #48D8E8 / #FFB454 / #EAF2F5 | 0 | 0.35–0.5 | emission 6 / 6 / 4 |
| `M_HV_MirrorCoating` | #E8EEF2 | 1.0 | 0.03 | |
| `M_HV_OpticalBlack` | #050608 | 0 | 0.95 | bores, cut walls, hex sockets |
| `M_HV_SplitterCoating`, `M_HV_GratingSurface` | | | | thin-film iridescence is a Blender preview cue only |
| `M_HV_SLMActiveArea`, `M_HV_SensorDie`, `M_HV_ObservationScreen`, `M_HV_Screen` | | | | **render-target faces** (section 7) |
| `M_HV_HoloVolume` | #E6FAFC | 0 | 0.02 | transmission, faint cyan emission (preview); UE uses its own translucent material |
| `M_HV_FloorResin`, `M_HV_WallComposite`, `M_HV_Fabric` | #1C242C / #C9D3D9 / #22303D | 0 | 0.45 / 0.65 / 0.95 | architecture |

The full values for each asset are copied into its `metadata.json → material_definitions`. In UE, create master
materials/instances with these slot names; the FBX only carries basic colour/roughness hints.

## 5. LODs (ADR-002)

Authored, not decimated: each generator is called three times with `Ctx(lod)`. LOD1 halves curved-surface segments,
uses 1-segment bevels and drops engravings, fasteners and knurls; LOD2 quarters segments, removes bevels and secondary
features (e.g. iris leaves become an annulus, seats become benches). Gates: LOD0 > LOD1 > LOD2 triangles (hard);
LOD1 ≤ 75 % LOD0 and LOD2 ≤ 60 % LOD1 (soft); LOD bounds within max(2 mm, 1 %) of LOD0 (hard).

Suggested UE screen sizes: bench instruments LOD1 0.25 / LOD2 0.08; room-scale pieces LOD1 0.4 / LOD2 0.15. Nanite off.

Budgets (LOD0): bench instruments ≤ 20 000 triangles; room-kit pieces ≤ 10 000 each; central chamber ≤ 60 000 total
(platform 30 000, ring 20 000, volume 8 000); workstation 20 000.

## 6. Collision and sockets

- Collision is authored as convex hulls (`UCX_<mesh>_NN`, 1–12 per mesh): boxes, 12–24-sided cylinders or hulls of
  simple proxies. Gates check each hull is closed, convex and inside the render bounds (+5 mm).
- Interactive assets (all bench components, chamber) always have UCX hulls. Lab-kit trim has none by design.
- Sockets carry functional points: `OpticalCenter`, `OpticalSurface`, `BeamOutput`, `ActiveArea`, `SensorPlane`,
  `ScreenCenter`, `PortIn/PortTransmit/PortReflect`, `WheelHub`, `Instrument` (carriage top), `RailTopCenter`,
  `CarriageScaleZero`, `StageCenter`, `VolumeCenter`, … Positions are listed per mesh in `metadata.json → parts`.

## 7. Render-target faces

Faces using `M_HV_Screen`, `M_HV_SLMActiveArea`, `M_HV_SensorDie` or `M_HV_ObservationScreen` get a planar UV0 that
spans exactly 0–1 per connected face group (u = viewer's right, v = up; for horizontal faces v = +Y). UE can therefore
bind a render target / dynamic texture per screen (SLM phase mask, sensor frame, observation-plane intensity, UI).
All other faces use Smart UV Project (66°, 3 mm margin) in UV0; these islands may overlap the 0–1 screen island, which
matters only if UV0 is used for texture baking. Lightmap UVs should be generated by UE into UV1.

## 8. Export settings (exact)

FBX (`bpy.ops.export_scene.fbx`, one file per static mesh and LOD; objects temporarily translated so the pivot is at the origin):

```python
use_selection=True, use_visible=False, use_active_collection=False,
object_types={'MESH', 'EMPTY'}, global_scale=1.0, apply_unit_scale=True,
apply_scale_options='FBX_SCALE_NONE', use_space_transform=True, bake_space_transform=True,
axis_forward='-Z', axis_up='Y', use_mesh_modifiers=True, use_mesh_modifiers_render=True,
mesh_smooth_type='FACE', colors_type='NONE', use_subsurf=False, use_mesh_edges=False,
use_tspace=False, use_triangles=True, use_custom_props=False, add_leaf_bones=False,
bake_anim=False, path_mode='AUTO', embed_textures=False, batch_mode='OFF', use_metadata=True
```

Verified by parsing an exported file with Blender's FBX parser: `UnitScaleFactor = 1.0` (centimetres), axis system
UpAxis = Y, FrontAxis = +Z, CoordAxis = +X (the exporter's standard Y-up declaration), all model node transforms identity
(`bake_space_transform` puts the axis conversion and ×100 into the vertices; Blender (x, y, z) m → FBX (x, z, −y) cm),
socket translations in cm. UE converts the declared axis system on import, so no import rotation is needed.
`use_triangles=True` makes UE receive exactly the triangulation that was validated. Normals are exported per corner
(split normals); no tangents (UE computes MikkTSpace). No absolute paths are embedded (gate `no_local_paths_in_outputs`).

glTF (`bpy.ops.export_scene.gltf`, one `<ASSET_ID>.glb` with all LOD0 meshes assembled, no collision):

```python
export_format='GLB', use_selection=True, export_apply=True, export_yup=True,
export_materials='EXPORT', export_cameras=False, export_lights=False, export_extras=False,
export_texcoords=True, export_normals=True, export_animations=False
```

## 9. UE 5.8 import settings (to verify in the pending import test)

Import `SM_HV_<…>_01.fbx` (Interchange is the 5.8 default; the legacy FBX importer gives the same result):

| Setting | Value | Why |
|---|---|---|
| Import uniform scale | **1.0** | FBX is already in centimetres |
| Import rotation / Force Front X Axis | none / **off** | axis system is declared in the file; Blender +X → UE +X |
| Combine meshes | **off** | one static mesh per file; keeps `UCX_`/`SOCKET_` matched to it |
| Auto-generate collision | **off** | use the authored `UCX_` hulls (Interchange: import collision according to mesh name; legacy: "One Convex Hull Per UCX") |
| Sockets | import `SOCKET_` nodes (default) | functional attachment points |
| Normals | **import normals** (do not recompute); recompute tangents | split normals are authoritative |
| Lightmap UVs | generate, source UV0 → destination UV1 | UV0 keeps the 0–1 screen faces |
| Materials | create/reuse by name (`M_HV_*`) | replace with project master materials |
| Nanite | **off** | ADR-002 (SM5 machine) |
| LODs | import LOD0 file, then add `_LOD1.fbx` / `_LOD2.fbx` as LOD 1 / 2 (Static Mesh Editor → LOD Import, or the editor scripting `import_lod` call) | separate authored files |

Destination folders: `ue_asset_path` in each `metadata.json` (e.g. `/Game/OpticalComponents/Lenses/`,
`/Game/Environments/OpticalWorkbench/`, `/Game/Environments/ResearchLaboratory/…`).

Pilot import checklist (HV_OPT_003, then HV_OPT_001): bounds 8.0 × 10.0 × 17.92 cm; pivot at the base bottom centre;
`OpticalCenter` socket at (0, 0, 12.5) cm; 4 convex hulls; 8 material sections; LOD1/LOD2 triangle counts as in
`metadata.json`; the engraved +X arrow on the base points along UE +X and the status strip faces UE +Y (Blender −Y);
the carriage's `Instrument` socket receives an instrument pivot with zero offset; the aperture-wheel disc attached
to `SOCKET_WheelHub` lines up, and its selection roll sign is confirmed (left-handed UE vs right-handed Blender).

## 10. Validation gates

Hard gates (any failure → non-zero exit, `validation.json → passed: false`): `environment` (Blender ≥ 5.3.0, exporter
operators and every exporter argument present), `names`, `transforms_applied`, `normals_outward_consistent` (no
inconsistent-winding edges; every closed island has positive signed volume), `manifold_closed_parts` (0 non-manifold
edges, wire edges, loose vertices or open islands on every render LOD and hull), `uvs` (UV0 on every render mesh, < 1 %
zero-area UV faces, screen faces exactly 0–1), `material_slots` (no empty/unused slots), `triangle_budget`,
`dimensions` (assembled LOD0 within the asset's expected ranges), `pivot.*` (asset-specific: base plane at z = 0,
footprint centred, optical element centred on the axis at 0.125 m, room-face planes, …), `lod_bounds_match`,
`collision`, `previews`, `exports_exist`, `reimport_clean` (every FBX re-imported into an empty scene: names, triangle
counts, materials, bounding box and socket positions within 1 mm; GLB bounds and triangles), `fbx_units_centimetres`,
`no_local_paths_in_outputs`. Soft gates (warnings): `degenerate_faces`, `lod_reduction_targets`.

## 11. Known limitations

- UE import, collision behaviour, LOD switching and in-engine screenshots are not yet verified (no UE run in this task).
- Materials are basic PBR colours; UE master materials (glass, translucent volume, emissive driven by state,
  render-target screens) still need authoring.
- Movable parts are separate meshes only for the aperture-wheel disc and the rail carriage; other adjusters are static.
- Preview renders use a studio world (dark backdrop, neutral grey environment) that is not exported.
