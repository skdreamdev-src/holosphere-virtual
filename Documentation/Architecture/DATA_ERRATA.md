# Data errata: handoff package → canonical project data

The handoff package (`HOLOSPHERE_VIRTUAL_CLAUDE_CODE_PACKAGE/`) is preserved unmodified (ADR-012, Q3). The canonical data used by the application lives in `Plugins/HoloSphere/Resources/Data/`. This file lists every difference and why. Where documents conflicted, the stricter scientific or data-integrity rule was kept (START_HERE).

## optical_component_catalog.json (schema 1.0.0 → 1.1.0)
| # | Change | Reason |
|---|---|---|
| 1 | Added `source.point`, `mirror.spherical`, `aperture.rectangular`, `modulator.amplitude`, `sensor.complex_field` | Required by DESIGN/COMPONENT_LIBRARY_SPEC.md (15 initial components; package catalogue had 10). Audit §6.2 |
| 2 | Added `source.ray_bundle`, `aperture.double_slit` | Referenced by DATA/experiment_templates.json but missing. Audit §6.1 |
| 3 | `modulator.phase` renamed in the UI to "Phase-Only SLM (abstraction)" and given pixel pitch, pixel counts and quantisation levels | COMPONENT_LIBRARY_SPEC "Phase-only SLM abstraction"; CGH needs pitch and levels |
| 4 | Every parameter now has a default, bounds, SI unit and a display unit; `amplitude` bounded to [0, 1e6] | API_CONTRACTS: parameter schema with units and ranges. Audit §6.3 |
| 5 | `splitter.ideal`: rule `transmission + reflection ≤ 1` | GEOMETRIC_OPTICS energy accounting (stricter rule). Audit §6.3 |
| 6 | `aperture.double_slit`: rule `slit_width < slit_separation`; `mirror.spherical`: `|R| > aperture radius` | Physically meaningful geometry |
| 7 | Every component declares ports, supported solvers, a mesh path and assumptions | API_CONTRACTS component contract |

## experiment_templates.json
| Template | Package component IDs | Canonical IDs |
|---|---|---|
| exp_single_slit | source.plane_wave, aperture.rectangular, plane.observation | unchanged (aperture.rectangular now exists) |
| exp_double_slit | **source.coherent**, aperture.double_slit, plane.observation | **source.plane_wave**, aperture.double_slit, plane.observation |
| exp_lens_focus | source.ray_bundle, lens.thin, sensor.intensity | unchanged (source.ray_bundle now exists) |

Added: solver id, analytical reference, default layout, grid and sweep per template; two new templates (`exp_gaussian_propagation`, `exp_cgh_fourier_gs`) so every V1 solver has a guided experiment.

## simulation_presets.json
| Preset | Package | Canonical | Reason |
|---|---|---|---|
| preset_plane_wave_demo | ASM, N=512, Δx=8 µm, z=0.05 m | unchanged | Within the unpadded ASM limit N·Δx²/λ = 0.0616 m |
| preset_double_slit | **Fresnel transfer function**, N=1024, Δx=5 µm, z=0.5 m | **Fresnel single-FFT (impulse-response form)** | TF form needs Δx ≥ λz/L = 52 µm; single-FFT is valid for z ≥ N·Δx²/λ = 0.048 m. Audit §6.4 |
| preset_gaussian_beam | **unpadded ASM**, N=512, Δx=10 µm, z=0.1 m | **band-limited ASM, 2× padding** | Unpadded ASM alias-free only for z ≤ 0.081 m. Audit §6.4 |
| diagnostic_* (new) | — | the two original presets, kept verbatim | Regression cases: the sampling diagnostics must flag them |

## Project file format (ARCHITECTURE/PROJECT_FILE_FORMAT.md)
The illustrative example is treated as schema **1.0.0** and migrated on load to 1.1.0: `source.coherent_gaussian` → `source.gaussian`, `beam_waist_m` → `waist_radius_m`, `source.coherent` → `source.plane_wave`; `connections` and `coordinate_convention` added. Covered by `HoloSphere.Core.Persistence.MigratesPackageDraftSchema`.

## DESIGN/concept_images/HOLOSPHERE_DESKTOP_UI_WIREFRAME.svg
Not well-formed XML (unescaped `&` in "Lenses & Mirrors"), so browsers do not render it. A corrected copy (`&amp;`) is at `Documentation/Design/HOLOSPHERE_DESKTOP_UI_WIREFRAME.fixed.svg`. Audit §6.5.

## Units (audit §6.7)
SI internally; UE centimetres only at the visualisation boundary; Blender metres with an explicit FBX unit scale. ADR-003.

## Complete edition (2026-12-01): generated concept board
The owner supplied `HOLOSPHERE_VIRTUAL_COMPLETE_CLAUDE_CODE_PACKAGE.zip` (kept in `111/`). It is identical to the first package except for `DESIGN/concept_images/HOLOSPHERE_GENERATED_MASTER_CONCEPT_BOARD.png`, `DESIGN/GENERATED_IMAGE_REFERENCE_GUIDE.md` and the two index files that point to them. The package folder was updated to this edition; nothing else in it changed.

The guide makes the board a mood reference only: written specifications take priority, and its numbers are not requirements. Where the board conflicts with the written specification, the written rule is kept:

| Board content | Decision | Governing rule |
|---|---|---|
| §4 physical dimensions, §5 hardware components (GPU model, laser projector, 2000 W supply, cooling), §7 manufacturing and assembly | Not implemented | PROJECT_RULES #1: virtual only, no hardware construction |
| §3 "Resolution 8K per eye, FOV 360°, 120 Hz, 2000 nits"; "True 3D holographic display" | Not claimed. The chamber shows numerical reconstructions labelled as simulation; cinematic slices are labelled illustrative | No unsupported scientific claims; SCIENCE/LIMITATIONS_AND_ASSUMPTIONS |
| "Hybrid environment (real + virtual)", VR/AR widgets | Desktop first-person laboratory; VR deferred | ADR-012 (Q2) |
| "AI systems (NPC + assistant)", "AI-powered content", "multi-user support" | Not implemented | Not in MASTER_PRODUCT_SPEC scope |
| §6 "Lumen, Nanite" | SM5 baseline without Nanite or Lumen on the reference machine | ADR-012 (Q1) |
| Unreal Engine logo, "RTX 4090" product name | Not reproduced in the product | GENERATED_IMAGE_REFERENCE_GUIDE: no rights to third-party brands |
| Visual direction: dark blue laboratory with cyan accents, transparent sphere on a lit base with a projection ring, globe-like hologram, spatial audio | Adopted as art direction (owner approved 2026-12-01, ADR-015): navy room, cool lighting, haze, glass sphere on a projection base in the halo ring. The globe is not reproduced; the chamber shows the latest numerical result. Spatial audio was already implemented | Guide: "recreate the concept as a coherent virtual laboratory" |

Provenance: the board was generated in the owner's ChatGPT session (stated in the guide). It is a design reference inside the specification folder. It is not a product asset, is not packaged, and is not in the asset registry.
