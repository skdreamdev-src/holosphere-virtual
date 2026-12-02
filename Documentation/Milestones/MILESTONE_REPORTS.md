# HOLOSPHERE VIRTUAL — Milestone reports M01–M11

Built on 2026-12-01 after the owner's instruction "go end to end". The audit's blocking questions were resolved with their stated defaults (ADR-012): SM5 baseline, desktop first-person laboratory (VR deferred), handoff package left unmodified.

Environment for every result below: UE 5.8.3 launcher build, MSVC 14.44.35229, Windows SDK 10.0.22621, Windows 11 Pro, i7-8700 (6C/12T), 64 GB RAM, Intel UHD Graphics 630 (D3D12, SM5, driver 26.20.100.7642, used over RDP).

## Verification summary (final run)

| Check | Command | Result |
|---|---|---|
| Standalone science tests | `Tools/Build/run_standalone_tests.ps1` | **90 tests, 0 failed, 8,932 checks, 4.3 s** (includes real Blender exports in `Tests/Fixtures/Models` and the picture holograms) |
| Editor build | `Tools/Build/build_and_test.ps1` (UBT HoloSphereVirtualEditor Win64 Development) | **Succeeded** |
| UE automation, headless | `-nullrhi`, filter `HoloSphere` | **123 passed, 0 failed** (the GPU test reports SKIPPED without an RHI) |
| UE automation, real GPU | `-RenderOffscreen`, filter `HoloSphere.GPU+HoloSphere.Lab+HoloSphere.Laboratory` | **3 passed** (GPU vs CPU angular spectrum; desktop/lab parity; VR rig, input and fallback) |
| Shipping package | `Tools/Build/package.ps1 -Config Shipping` (with `-prereqs`; waits for other UBT/UAT instances on this shared PC) | **Succeeded**, 421 MB (offline guide, video guide and the 3D hologram models included) |
| Dependency audit | `Tools/Build/audit_package.ps1 -Config Shipping` | **PASS**: 18 binaries (including the OpenXR loader), 129 imports (119 Windows, 6 packaged, 4 VC++ runtime); `vc_redist.x64.exe` staged (`Documentation/Release/DEPENDENCY_AUDIT_SHIPPING.txt`) |
| Installer round trip | `Tools/Build/make_installer.ps1` → `Install HOLOSPHERE VIRTUAL.cmd -Quiet -NoLaunch` | **PASS**: per-user install (program, guide, voice, uninstaller), Desktop + 4 Start-menu shortcuts, Settings › Apps entry; installed copy ran `-HoloScreenshotTour` (exit 0, 10 screenshots, dinosaur hologram in the chamber); uninstall removed files, shortcuts and entry and kept the projects; reinstall OK. Download ZIP 284 MB; installed copy shows the 3D dinosaur world in the chamber (06b) |
| Screenshot tour (editor, `-game -RenderOffscreen`) | `UnrealEditor.exe … -game -HoloScreenshotTour` | 10 screenshots in `Documentation/Media/Screenshots`; the log shows the bundled voice `Art/Audio/Voice/tour_step_1.wav` playing (6.23 s) and step 1 lasting 7.00 s |

Test reports are written to `Saved/TestReports/<timestamp>/` (build log, automation log, JSON summary).

---

## M01 Foundation
**Objective:** plugin foundation, stable IDs, units, logging, settings, project schema, serialisation, migration tests, build pipeline.

**Delivered**
- UE project `HoloSphereVirtual.uproject`; plugin `Plugins/HoloSphere` (17 modules, `HoloSphere.uplugin`).
- `HoloCore`: engine-agnostic science foundation (`Public/Science`: `Vec3`, `Complex`, diagnostics, solver contract, cancellation, portable RNG, SHA-256), project model, units, component catalogue, JSON persistence with migration, path safety, undo/redo, templates.
- Canonical data in `Plugins/HoloSphere/Resources/Data/` (catalogue 17 types, 5 templates, 5 presets) + `Documentation/Architecture/DATA_ERRATA.md`.
- ADRs 001–014 (`Documentation/Architecture/ADR.md`); conventions (`Documentation/Engineering/CODING_CONVENTIONS.md`).
- Build/test pipeline: `Tools/Build/run_standalone_tests.ps1`, `Tools/Build/build_and_test.ps1`.

**Tests:** `HoloSphere.Core.*` — catalogue loads and every default validates; invalid parameters rejected with codes (range, NaN, zero focal length, T+R>1, slit overlap, integer, type, non-finite transform, unknown type); save → close → reopen bit-exact round trip and stable re-serialisation; migration of the package's draft schema 1.0.0; rejection of malformed/unsafe files (bad JSON, missing/unknown-major/invalid schema, non-SI units, path traversal in sidecars, bad ports, duplicate IDs); newer-minor read-only; path safety; undo/redo never touches experiment records; unit parsing/formatting; SHA-256 NIST vectors; RNG determinism.

**Known issues:** none open. UE's `FJsonObject` keys are `UE::FSharedString` in 5.8 (handled).

## M02 UI and laboratory
**Objective:** hybrid desktop shell and virtual lab, mode switching, shared services, input/comfort settings, navigation.

**Delivered**
- `HoloServices`: `UHoloProjectSubsystem` (project lifecycle, autosave every 120 s, validated undoable edits, canonical selection), `UHoloExperimentSubsystem`, `UHoloSettingsSubsystem` (UI scale, high contrast, colour maps, reduced motion, low effects, captions, six audio buses + mute, locomotion, snap turn, speed, sensitivity, invert Y, FOV), `FHoloAssetRegistry` (licence policy).
- `HoloUI` (Slate, ADR-013): desktop shell with top bar, project explorer + component library, optical layout editor, results, hologram studio, research, inspector, simulation, diagnostics, assumptions, history, console, assets, settings, project dialog, captions, UI scaling.
- `HoloLaboratory`: lab built from `lab_layout.json` (8 zones/stations), first-person pawn, controller (desktop ⇄ lab with F2/Tab, interaction, teleport, snap turn, bench nudging, guided demonstration), game mode.
- Map `/Game/Maps/HoloLab` created headlessly (`Tools/Unreal/import_content.py`).

**Tests:** `HoloSphere.Services.*` (validated edits, undo/redo, selection, templates, save/open/autosave, settings sanitising, licence policy); `HoloSphere.Laboratory.DesktopLabParityAndPresentationSeparation` (desktop edits move lab actors to the exact converted positions, add/undo mirrored, shared selection, presentation toggles leave results unchanged).

**Renders:** `Documentation/Media/Screenshots/04_lab_vestibule.png`, `05_lab_optical_bench.png`, `07_lab_wave_station.png`, `08_lab_cgh_studio.png`, `09_desktop_layout_editor.png`.

**Known issues:** VR/XR not implemented (ADR-012 Q2). Lab station screens are read-only displays; pressing E opens the full interactive panel. The workstation console orientation is set from the layout data and was checked visually only.

## M03 Geometric optics
**Objective:** CPU geometric ray optics, component models, diagnostics, overlays, analytical tests.

**Delivered:** `HoloOptics` (`holo::ray`): non-sequential tracer, thin lens, plane/spherical mirrors, circular/rectangular apertures, beam splitter (T+R≤1), grating orders, refractive interfaces with unpolarised Fresnel split, sensors with hit maps, energy accounting, optical path length, ~60 diagnostic codes (`Documentation/Science/GEOMETRIC_OPTICS_IMPLEMENTATION.md`). Runner integration (`HoloExperiments/Private/HoloRunRay.cpp`) with best-focus measurement and thin-lens reference. Ray overlays on the desktop layout and in the lab (`AHoloRayOverlayActor`, scientific vs cinematic).

**Tests:** 31 `Optics.*` science tests (reflection, Snell, TIR incl. the critical angle, Fresnel limits and Brewster angle, thin-lens focus RMS spot 6e-19 m, spherical mirror at R/2, aperture clipping 0.250000 vs area ratio 0.25, splitter energy, grating first order, OPL, energy identity residual 1.7e-18 W, cancellation, determinism); `HoloSphere.Experiments.RayTrace.*` (lens template focuses at lens + f within 1e-9 m, reproducible hashes, invalid inputs, cancellation).

**Renders:** `03_desktop_layout_rays.png`, `09_desktop_layout_editor.png`.

## M04 Wave optics
**Objective:** scalar complex fields, sampling utilities, Fresnel and angular-spectrum propagation.

**Delivered:** `HoloWaveOptics` (`holo::wave`): in-house FFT (radix-2 + Bluestein, ADR-005), fields, sources, apertures, gratings, thin lens, six propagation methods (ASM, band-limited ASM, Fresnel TF/IR/single-FFT, Fraunhofer) with grid-only and field-aware sampling analysis, binary field sidecars with SHA-256, analytic references and metrics (`Documentation/Science/WAVE_OPTICS_IMPLEMENTATION.md`). Runner (`HoloRunWave.cpp`): coaxial chain from the design, plane-wave illumination propagated analytically to the first element, explicit method or "auto" (first valid method; otherwise the least-compromised method with a recorded warning; never silent).

**Tests:** FFT vs naive DFT (25 sizes, < 1e-13), Parseval, analytic Gaussian transform; Gaussian beam vs analytic (ASM 2.5e-7, Fresnel ~1e-15); single/double slit vs exact sampled references (6e-16); power conservation 1e-14; band-limited ASM fixes the aliased case; the two package presets are flagged and the plane-wave preset passes; end-to-end `HoloSphere.Experiments.Wave.*`: double-slit template matches the exact sampled-aperture far field (NMSE 3.6e-31) and the measured fringe spacing 1.039 mm is within one output pixel (52 µm) of λz/d = 1.064 mm; Gaussian template relative L2 < 1e-3.

**Renders:** `01_desktop_results_double_slit.png`.

**Known issues:** CPU code is single-threaded (~47 ms at 512², ~200 ms at 1024² per ASM propagation). Sampling thresholds are documented heuristics.

## M05 Validation
**Objective:** scientific visualisation, error metrics, analytical references, experiment harness, reproducibility records.

**Delivered:** `HoloVisualization` (colour maps viridis/cividis/inferno/grayscale + constant-lightness cyclic phase map, log/linear ranges, nice ticks, SI formatting, explicit display resampling, texture products, coordinate boundary ADR-003), plots with dashed references, legends with units; every run produces an immutable `FHoloRunResult` and an `FHoloExperimentRecord` (input/output SHA-256, settings JSON, design snapshot, seed, precision, environment, metrics, diagnostics, validation state `within_tolerance` / `outside_tolerance` / `unvalidated` / `failed`).

**Tests:** `Viz.*` (colour-map reference endpoints, monotonic luminance, cyclic continuity, range/log handling, ticks, resampling preserves the mean); `HoloSphere.Visualization.*` (200 random coordinate round trips, row orientation, resampling labelled, phase range fixed, rendering never alters data).

## M06 GPU
**Objective:** profile CPU solvers; GPU backend only for measured bottlenecks; verify layout, synchronisation, precision and CPU/GPU tolerances.

**Profile (CPU reference, single thread):** ASM 512² ≈ 47 ms, 1024² ≈ 200 ms (two FFTs ≈ 88 ms). FFT-heavy workloads (Gerchberg–Saxton at 1024², focal stacks) are the measured hot spots.

**Delivered:** `HoloCompute` (RDG compute passes, `Plugins/HoloSphere/Shaders/Private/HoloFFT.usf`): float32 Stockham radix-2 FFT with a double-precision twiddle table, transfer function computed in double with the phase reduced modulo 2π before conversion (ADR-006), explicit float2 upload, GPU readback with a blocking fence. Engine-agnostic contract and registry in `HoloWaveOptics/Public/Science/HoloGpuBackend.h`; selectable per run ("Compute: GPU float32"); precision recorded as `float32_gpu (CPU-validated)`. No silent fallback: unavailable backend, non-ASM method, padding or non-power-of-two grid → explicit `wave.gpu.*` errors.

**Tests:** contract tests (double-precision emulation reproduces CPU ASM to 1.5e-12; explicit failures); `HoloSphere.GPU.AngularSpectrumMatchesCpuReference` on the Intel UHD 630: relative L2 **2.03e-7 / 2.13e-7 / 2.30e-7** at 256² / 512² / 1024² (tolerance 1e-4). A first version using the GPU's hardware `sincos` measured 2.5e-4 and failed; the twiddle table fixed it.

**Outcome (honest):** on this integrated GPU, including upload, readback and transfer-function preparation, the GPU path is **slower** than the CPU (37 vs 11 ms at 256², 74 vs 47 ms at 512², 386 vs 199 ms at 1024²). The CPU reference stays the default; no speed-up is claimed. The GPU path is validated and available for discrete GPUs, where it must be re-profiled.

## M07 CGH
**Objective:** Fresnel/Fourier CGH, Gerchberg–Saxton, reconstruction, export, metadata, tests.

**Delivered:** `HoloCGH` (Fourier/Fresnel geometry, direct and Gerchberg–Saxton, phase-only/amplitude/complex encodings, quantisation, reconstruction, NMSE/correlation/efficiency/uniformity/speckle metrics, convergence curves, seeds, disclaimer) — `Documentation/Science/CGH_IMPLEMENTATION.md`. Hologram Studio (targets "HOLO", point grid, ring, checkerboard; SLM pitch/size/levels from the project's phase SLM; PNG export of phase maps and reconstructions).

**Tests:** CGH science tests (error never increases 0.195 → 0.096; Fourier correlation 0.985; Fresnel correlation 0.976 at the design distance vs ≤ 0.44 off-distance; seeds bit-identical; quantisation trend; all-zero target defined error); `HoloSphere.Experiments.Cgh.FourierGerchbergSaxtonTemplate` (correlation > 0.8, invariant holds, same seed → same output hash, different seed → different).

**Renders:** `02_desktop_hologram_studio.png`, `06a_lab_chamber_scientific.png`.

## M08 Device designer
**Objective:** component library, placement, transforms, ports, connections, validation, presets, undo/redo, model import.

**Delivered:** `HoloDeviceDesigner` (layout validation per solver domain, coaxial wave-chain builder, snapping, duplicate, align to axis, distribute, groups, port-checked connect, auto-connect, presets `*.holopreset.json`); desktop layout editor (drag with snap, keyboard nudge/rotate/delete/cycle/fit); lab bench actors with true-scale Blender meshes; model import = licence-checked registration in the asset registry (`FHoloAssetRegistry::RegisterExternal`) plus the headless Unreal import pipeline (`Tools/Unreal/import_content.py`, `finalize_meshes.py`).

In-app model import (added 2026-12-01): the inspector's "Custom 3D model" section attaches a Wavefront OBJ (metres) to the selected component as its laboratory visual. `holo::mesh::ParseObj` (engine-agnostic; triangles, quads/polygons, negative indices, limits of 64 MB, 500 000 triangles and 2 m extent), `FHoloModelImport` (licence checked by the same policy as the asset registry before anything changes: own work, CC0 or CC BY with attribution; creator and source URL required for external models; NonCommercial/NoDerivatives refused), provenance (licence, creator, source, SHA-256) saved in the project's asset references, undoable, and shown on the lab bench as a procedural mesh. The solver model of the component is not changed by a custom visual.

**Tests:** `HoloSphere.DeviceDesigner.*` (wave chain from connections or geometry, off-axis/backwards/branching/tilt/unsupported rejected, editing ops, presets round trip with validation); `HoloSphere.Science.Designer.Obj*` (parsing, malformed/unsafe input); `HoloSphere.DeviceDesigner.ModelImportLicenceAndLab` (NC, CC BY without attribution, missing source and non-OBJ refused with nothing changed; own work accepted; provenance survives save/load; bench shows the model; undo restores the catalogue mesh).

**Known issues:** imported models carry no materials/textures (the model uses the instrument finish). Since the second completion pass the application also reads glTF 2.0 and binary FBX (ADR-017); ASCII/pre-2011 FBX and Draco/meshopt/sparse glTF are refused with a reason. The model file stays at its original path; a project moved to another machine shows the catalogue mesh and a warning until the file is available.

## M09 Advanced display
**Objective:** scope-labelled light-field and volumetric research demonstrations.

**Delivered:** `HoloDisplayResearch`: synthetic light field + shift-and-add refocusing + depth map, focal stacks over the wave layout, multi-plane (layered) CGH. Every result carries a scope label ("Research demonstration — scalar paraxial model; not a model of any physical display device"). Chamber display: calibrated panel (scientific) or illustrative depth slices (cinematic).

**Tests:** light field sharpest at the point depth; focal stack peak at f and at the thin-lens image distance; each multi-plane layer best at its own depth; end-to-end `HoloSphere.Experiments.Research.*` (all within tolerance with scope labels).

**Renders:** `06b_lab_chamber_cinematic.png`.

## M10 Experiments
**Objective:** templates, runs, parameter sweeps, comparison, persistence, history, report export.

**Delivered:** five templates; asynchronous runs (UE::Tasks, cancellation, progress, immutable snapshots, ADR-007); sweeps over component parameters, positions or run settings (one record per point with a shared sweep id + summary curves); A/B comparison; history panel; report export (`report.md`, `metrics.csv`, `records.json`).

**Tests:** `HoloSphere.Experiments.SweepCompareReport` (5-point sensor sweep: minimum spot at focus, symmetric defocus, repeatable hashes, comparison, export files), `HoloSphere.Experiments.Service.AsyncRunRecordsAndSnapshots` (async run, edits during a run do not affect its snapshot, busy refusal, records appended).

## M11 Release
**Objective:** audio, accessibility, profiling, packaging, clean install test, documentation, licence audit, release acceptance.

**Delivered**
- Audio: 32 original synthesised sounds (`Tools/Audio/synthesize_audio.py`; BS.1770-4 loudness gates, true peak ≤ −3 dBTP, seamless loops; `Documentation/Audio/AUDIO_SET.md`), imported as Unreal assets; `UHoloAudioSubsystem` (bus volumes + mute live, spatial ambience zones per station, music with −6 dB ducking during narration captions). Every cue has a caption/visual equivalent; scientific work is fully usable muted.
- Accessibility: UI scale 0.75–2×, high contrast, colour-blind-safe maps, reduced motion, low effects, captions, keyboard navigation in the layout editor, severity shown as text as well as colour.
- 3D assets: 15 original Blender assets (25 meshes, 3 LODs each, box collision) — `Documentation/Assets/BLENDER_PIPELINE.md`, `ASSET_PROVENANCE.md`.
- Licence audit: `Tools/Validation/build_asset_registry.py` → `asset_registry.json` (76 records: 15 models, 27 materials, 32 sounds, 2 embedded data sets; 0 policy violations) and `ThirdPartyNotices.md`.
- Packaging: `Tools/Build/package.ps1` (Shipping, SM5, IoStore, `-prereqs`); data files and user documentation staged via `RuntimeDependencies`. The launcher `HoloSphereVirtual.exe` offers to install the staged `Engine\Extras\Redist\en-us\vc_redist.x64.exe` when the VC++ runtime is missing.
- Materials (added 2026-12-01): `Tools/Unreal/build_materials.py` builds 2 master materials (`M_HV_Master_Opaque`, `M_HV_Master_Glass`) and 25 instances from the Blender palette, and assigns them to all 148 mesh material slots (duplicates created by the importer removed by `cleanup_materials.py`).
- Narration (added 2026-12-01): optional user-supplied recordings `Documents/HOLOSPHERE VIRTUAL/Narration/tour_step_<n>.wav` (16-bit PCM) play on the voice bus with music ducking; each step waits for its recording (≤ 2 min); stopping the demonstration stops the recording. Script: `Documentation/User/NARRATION_SCRIPT.md`. Verified in a `-game` run with a 10 s test tone on the remote audio device: step 1 extended from 7.0 s to 10.5 s. No voice is bundled.
- Docs: `Documentation/User/USER_GUIDE.md`, `TROUBLESHOOTING.md`, `Documentation/Science/LIMITATIONS_REGISTER.md`, `Documentation/Milestones/QA_STATUS.md`.

**Known issues / not done**
- A clean second machine or VM was not available (no Windows Sandbox or Hyper-V on the development machine). In its place: (1) `Tools/Build/audit_package.ps1` lists every DLL the 17 packaged binaries import; all 129 are packaged, part of Windows, or the VC++ runtime installed by the staged prerequisite (`Documentation/Release/DEPENDENCY_AUDIT_SHIPPING.txt`); Media Foundation is only delay-loaded, so Windows N editions can start the game. (2) The final Shipping package was copied to `C:\HoloInstallTest` and ran the full scripted tour through the end-user launcher (exit 0, 10 screenshots in `Documentation/Media/Screenshots/PackagedShipping`). The prerequisite installer itself has not been run on a machine without the VC++ runtime.
- No voice ships with the product: narration audio is user-supplied; captions are always shown.
- No human listening pass of the audio (including the bundled narration voice). Surface textures are procedural and world-aligned (ADR-019); no decals.
- Performance budgets are measured on one integrated GPU only.

## Laboratory restyle (2026-12-01, complete package edition)
**Objective:** bring the laboratory's look in line with the master concept board added in the complete package edition (owner chose "restyle the lab"); the board's technical labels are not requirements (DATA_ERRATA).

**Delivered (ADR-015):** deep navy wall composite and cool diffusers; cool and violet lights at 30 % of their former output; a light blue height fog beyond 5 m; exposure fixed at +0.5 EV100 so unlit station screens stay readable (`lab_layout.json` `atmosphere`). The central chamber now places the existing halo ring plus two new Blender parts in HV_ENV_002: a projection base (cyan skirt band, projection ring, light-engine disc) and a 1 m glass presentation sphere around the chamber display. The glass uses a Fresnel rim added to the glass master. The display's depth slices are centred inside the sphere. The chamber caption uses the engine's unlit text material, so the "not a physical hologram" disclaimer stays readable.

**Tests / evidence:** 79 standalone tests, 108 Unreal tests (unchanged counts; layout parsing, parity and presentation tests pass), Blender validation of HV_ENV_001/002, import/LOD/material reports with 0 errors (25 instances, 148 slots), screenshots in `Documentation/Media/Screenshots`; Shipping package rebuilt (dependency audit PASS) and its tour run from `C:\HoloInstallTest` (exit 0, `Documentation/Media/Screenshots/PackagedShipping`).

**Known issues:** in-lab screen colours are approximate under exposure and tone mapping (LIMITATIONS_REGISTER); the first `-game` run after the material masters are rebuilt shows "Preparing Shaders" and the placeholder material until compilation finishes (packaged builds are precompiled).

---
## Second completion pass (2026-12-01, "complete this project without any condition")
**Objective:** close the open items that this machine allows. Out of reach here: a clean-machine install (no clean machine) and checks inside a headset (no OpenXR runtime or headset).

**Delivered:**
- **In-app glTF 2.0 and binary FBX import (ADR-017):**
  - engine-agnostic readers: glTF JSON/GLB/data URIs/external buffers/node hierarchy; FBX 7.1+ with 32/64-bit records, zlib arrays, pivots, pre/post rotation and geometric transforms;
  - an RFC 1950/1951 DEFLATE decoder;
  - a minimal strict JSON reader;
  - a shared finaliser; the Inspector accepts `.obj/.gltf/.glb/.fbx`;
  - buffer files are read only from the model's folder;
  - the provenance fingerprint covers the model and its buffers.
- **Bundled narration voice (ADR-018):**
  - 8 lines generated offline with Piper 1.8.0 and `en_US-mike-medium` (MIT weights, CC0 training data and base model), 48 kHz mono, −20 LUFS;
  - staged as plain WAV files; the user's recordings take precedence;
  - Settings → Bundled narration voice;
  - asset-registry `voice` records with captions;
  - licence evidence in `voice_provenance.json`.
- **Procedural surface textures (ADR-019):**
  - 12 original tileable textures (6 sets);
  - `M_HV_Master_Textured` with HLSL triplanar mask and whiteout normal blend, used by 8 palette materials;
  - a new breadboard table top (M6 holes, 25 mm grid);
  - explicit instanced-mesh usage on every master;
  - `/Game/Materials` always cooked.
- **VR mode on OpenXR (ADR-016):**
  - OpenXR plugin enabled;
  - VR rig on the lab pawn: floor origin, HMD camera, aim-pose hands, pointer beam, head-locked captions;
  - `XR_*` action/axis mappings for Touch, Index and Mixed Reality;
  - Settings → Enter VR / Back to desktop, which shows a reason when unavailable;
  - teleport and snap turn keep the head position.
- **Build robustness:**
  - `package.ps1` pre-builds with `-WaitMutex` and retries BuildCookRun while another UnrealBuildTool on this shared PC holds the engine-wide lock;
  - the deprecated GPU flush calls were replaced by `SubmitAndBlockUntilGPUIdle`.

**Tests / evidence:**
- **Standalone:** 88 tests, 0 failed, 8,908 checks, including 9 new Designer tests: inflate, glTF ×3, FBX ×3, dispatch, and real exporter fixtures. Six Blender exports agree on bounds, 36 triangles and outward signed volume.
- **Unreal automation:** 119 passed, 0 failed headless. New: `DeviceDesigner.ModelImportGltfAndFbx`, `Laboratory.VRRigInputAndFallback`.
- **With a renderer:** GPU parity, desktop/lab parity and the VR test pass (`-RenderOffscreen`).
- **Screenshot tour:** shows the textured lab. The log shows `Art/Audio/Voice/tour_step_1.wav` playing (6.23 s) and step 1 lasting 7.00 s.
- **Packaging:** Shipping 407 MB in 262 s; dependency audit PASS (18 binaries incl. `openxr_loader.dll`); installed copy in `C:\HoloInstallTest` ran the tour (exit 0, 70 s, 10 screenshots) with the textured materials cooked. A clean-machine run is prepared in `Tools/Build/sandbox_install_test.ps1` (needs Windows Sandbox, which requires administrator rights and a reboot).

**Known issues:**
- VR is not verified in a headset.
- No human listening pass of the voice, and no language selection.
- Imported models ignore materials and animation.
- On a PC without an OpenXR runtime, the loader prints "failed to find active runtime" at start-up (harmless).

---
## Picture holograms: wild world with dinosaurs (2026-12-01, owner request)
**Objective:** "as hologram, display wild space including wild animals such as dinosaurs".

**Delivered:**
- Three original picture targets for the hologram studio, drawn by `HoloCGH/Science/HoloCghScenes` from vector primitives (ellipses, tapered curved tubes, polygons) at any resolution with anti-aliasing.
  - **Wild world (dinosaurs), the new default target:** sauropod, T. rex, triceratops, two pterosaurs, a smoking volcano, palms, ferns, moon and stars.
  - **T. rex.**
  - **Wild animals (savanna):** elephant, giraffe, acacia, birds and sun.
- Brightness encodes depth; each animal has a single outline so overlapping animals stay distinct.
- A Picture row in Hologram Studio. The central chamber's glass sphere shows the latest hologram; its cinematic view stacks it in depth (illustrative).

**Tests / evidence:**
- `Science.Cgh.SceneTargetsRenderConsistently`: deterministic, resolution-consistent, sensible fill.
- `Science.Cgh.DinosaurHologramReconstructs`: Gerchberg-Saxton, Pearson correlation > 0.7 at 128²; measured 0.98 at 512² for all three pictures.
- `Experiments.Cgh` runs the T. rex and savanna pictures through the experiment service.
- Screenshots 02, 06a, 06b and 08 now show the dinosaur hologram, and the video guide was re-recorded with it.

**Known issues:** single-plane holograms of flat pictures; the depth effect in the chamber is cinematic only.

---
## Beginner help and installer (2026-12-01, "complete this project end to end")
**Objective:** let a first-time user install, start and learn the program without outside help.

**Delivered:**
- **Help panel:** a Help (F1) button at the top right and a first-start welcome panel, which is skipped in unattended runs. It offers:
  - the bundled video guide, which opens in the default player;
  - the offline illustrated guide (`Documentation/User/Guide`, staged with the program), which opens in the browser;
  - "Start my first experiment", which loads the double slit and runs it;
  - "Show me the dinosaur hologram", which uses the CGH template with the SLM at 512 × 512 and the wild-world picture.
- **Video guide:** re-recorded from real captures with the Help panel; 3 min 26 s, narrated by the bundled voice, with captions.
- **Per-user installer:**
  - `Tools/Build/make_installer.ps1` builds the setup folder and ZIP from Tools/Installer;
  - the install script handles shortcuts, the Apps entry and the VC++ runtime check;
  - the uninstaller keeps the user's projects and deletes only a folder that holds the program;
  - `package.ps1` waits for the engine-wide UBT/UAT locks on this shared PC.

**Tests / evidence:** `HoloSphere.UI.HelpWelcomeAndGuide` covers the bundled files, the help actions and the 512² dinosaur hologram (correlation > 0.8). The full suites, package, audit and an installer round trip (install, run, uninstall, install) are listed in the verification summary.

**Known issues:**
- A genuinely clean PC is still untested (Windows Sandbox needs administrator rights and a reboot; `Tools/Build/sandbox_install_test.ps1` is ready).
- VR is not verified in a headset.
- The voice is English only and has had no human listening pass.

---
## 3D hologram display: dinosaurs as 3D models (2026-12-01, owner request)
**Objective:** "as hologram, display wild space including wild animals such as dinosaurs as 3D models".

**Delivered (ADR-020):**
- **HV_FAUNA_001:** 11 original real-size models.
  - T. rex, sauropod, triceratops, stegosaurus, pterosaur, elephant, giraffe, palm, fern, acacia, and a 40 m floating island with a smoking volcano and rocks.
  - Built from Blender skin-modifier skeletons, with a voxel-remesh fallback that closes junction holes.
  - All hard gates pass.
- **Hologram material:** `M_HV_Master_Hologram` (additive, unlit, Fresnel rim, scan lines, flicker; `Motion` parameter) with MI_HV_HoloFauna, HoloFlora and HoloTerrain.
- **Chamber display:** in the cinematic view after a picture hologram, the glass sphere shows the picture's models from `lab_layout.json` `hologram_diorama` (scale 0.042, so the island is 1.7 m across).
  - The scene turns slowly and the pterosaur circles; both stop under reduced motion or low effects.
  - The T. rex picture shows one large T. rex; the savanna picture shows the animals and plants without dinosaurs.
- **Shortcuts:** "View in 3D (laboratory)" in Hologram Studio and "Show me the 3D dinosaur world" in Help / Welcome.
- **Video guide:** gains the 3D view (3 min 32 s).

**Tests / evidence:**
- `HoloSphere.Laboratory.HologramDiorama3D`, plus all 123 automation tests, pass.
- Screenshot `06b_lab_chamber_cinematic` shows the 3D models in the sphere.
- The asset registry has 103 records.

**Known issues:** the models are stylised (no textures, eyes or rigs), and the 3D view is an illustration, not a reconstruction of the computed hologram.

