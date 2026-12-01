# Milestone 00 — Repository & Environment Audit

| | |
|---|---|
| **Date** | 2026-11-30 |
| **Status** | Complete — awaiting review before Milestone 01 |
| **Scope** | Audit only. No product code written. One throwaway toolchain probe was compiled and run. |
| **Governing docs** | `HOLOSPHERE_VIRTUAL_CLAUDE_CODE_PACKAGE/PROJECT_RULES.md`, `MASTER_PRODUCT_SPEC.md` |

## 1. Verdict

The machine can build and test HOLOSPHERE VIRTUAL's C++ core today. **Unreal Engine 5.8.3 + MSVC 14.44.35229 compile a C++ module, and a headless automation test runs and passes**, including from a project path that contains spaces and parentheses.

The main constraint is **graphics**. The only GPU is an Intel UHD Graphics 630 integrated GPU (2020 driver), used over Remote Desktop. UE runs it at **SM5 only**, so Nanite and the high-end UE5 rendering path are unavailable. CPU-side work (foundation, solvers, validation, CGH) is unaffected. Lab visuals, cinematic mode and GPU acceleration (M02, M06, parts of M11) are constrained until a discrete GPU is available. See question Q1.

## 2. Environment inventory

| Item | Found | Evidence |
|---|---|---|
| OS | Windows 11 Pro 25H2, build 26200, x64 | `Win32_OperatingSystem` |
| CPU | Intel Core i7-8700, 6C/12T, 3.2 GHz | `Win32_Processor`, UE log |
| RAM | 64 GB | `Win32_ComputerSystem` |
| Disk free | C: 353 GB, D: 637 GB | `Get-PSDrive` |
| GPU (active) | Intel UHD Graphics 630, 128 MB dedicated + shared memory, driver 26.20.100.7642 (2020-01-22) | UE `LogD3D12RHI` |
| GPU capability | D3D12 FL 12_1, SM 6.5, wave ops yes, **64-bit atomics no** → UE selects **SM5** | UE `LogRHI: Using Highest Feature Level of D3D12: SM5` |
| Session | Remote Desktop (RDP); UE still renders on the Intel adapter | `query session`, UE log |
| Stale device entries | GeForce GT 710, Ryzen 5 3600, QEMU display adapter appear in PnP with status *Unknown* (not present: leftovers from previous hardware) | `Get-PnpDevice` |
| Unreal Engine | **5.8.3** (CL 58210709), Launcher binary build, `C:\Program Files\Epic Games\UE_5.8` | `Engine/Build/Build.version` |
| UE plugins (launcher) | Fab 5.8, Quixel Bridge 5.8 | `LauncherInstalled.dat` |
| Compiler | VS 2022 **Build Tools** 17.14.37710; MSVC **14.44.35229** (folder `14.44.35207`) | UBT toolchain banner |
| Windows SDK | 10.0.22621.0 (UE main version), 10.0.26100.0 | `Windows Kits\10\Include` |
| .NET | SDK 10.0.403 (UE uses its bundled .NET 10) | `dotnet --list-sdks` |
| Blender | **5.3.0** (Python 3.13.13); headless OK; FBX and glTF export operators present | `blender -b --python-expr` |
| Git / LFS | git 2.55.0, git-lfs 3.7.1 | CLI |
| Python | 3.12.10 | CLI |
| Other | GitHub CLI, Node.js; no CMake; no full Visual Studio IDE / Rider | CLI |

### Toolchain compatibility (UE 5.8 `Engine/Config/Windows/Windows_SDK.json`)

- UE 5.8 bans MSVC `14.44.0–14.44.35210`. The *folder* is named `14.44.35207`, but UBT reports the actual compiler as **14.44.35229**, which is outside the banned range and inside the preferred range `14.44.35207–14.44.99999`. **Compatible** (proven by build).
- Windows SDK 10.0.22621.0 = UE's `MainVersion`. **Compatible.**
- Clang/LLVM not installed (optional for UE on Windows).
- Build Tools has no debugger. For C++ debugging, use VS Code with the C/C++ extension (`cppvsdbg`), or install VS 2022 Community. Not blocking.

## 3. Repository inventory

The working folder contained only the handoff package (`HOLOSPHERE_VIRTUAL_CLAUDE_CODE_PACKAGE.zip`, 64 files). There was no existing Unreal project, source, content or git history, so nothing was overwritten. Created in this milestone:

- git repository (branch `main`, Git LFS enabled), `.gitignore`, `.gitattributes`
- `CLAUDE.md` (persistent project prompt, as required by `START_HERE_CLAUDE_CODE.md`)
- `Documentation/Audit/MILESTONE_00_AUDIT.md` (this file)
- `Tools/Validation/ToolchainProbe/` (minimal UE C++ project used for the compile/test proof)
- `Tools/GitSync/` + `.claude/settings.json` (owner-requested automatic GitHub sync; see §11)

## 4. Build and test proof

| Check | Command (abridged) | Result |
|---|---|---|
| Compile editor target | `Engine\Build\BatchFiles\Build.bat HoloProbeEditor Win64 Development -Project=<probe>\HoloProbe.uproject -WaitMutex` | **Succeeded**: 7 actions, 70 s cold (UBA, 6 processes) |
| Same, path with spaces + parentheses | project copied to `...\(p 1) q(r s)\hp\` | **Succeeded** |
| Headless automation test | `UnrealEditor-Cmd.exe <probe> -ExecCmds="Automation RunTests HoloProbe;Quit" -nullrhi -unattended -nopause -nosplash -NoSound -ReportExportPath=<dir>` | **Passed**: `HoloProbe.Toolchain.DftRoundTrip`, max abs error 5.2e-15, exit code 0, 74 s total (mostly editor start-up) |
| Rendering init (offscreen) | `UnrealEditor-Cmd.exe <probe> -game -RenderOffscreen -ExecCmds=quit` | D3D12 on Intel UHD 630, **SM5**, ray tracing off, exit code 0 |

Implications:
- Editor-hosted automation costs ~75 s per launch. Pure numerical modules should also get a fast standalone test executable (UE LowLevelTests / Catch2 is present in this install; to be proven in M01).
- `-nullrhi` makes solver and serialization tests independent of the weak GPU.

## 5. Plugin and dependency risk report

| Dependency | Status | Risk | Note |
|---|---|---|---|
| UE 5.8.3 binary build | Installed | Low | Pin `EngineAssociation: "5.8"`; record patch version in every run record. |
| Kiss_FFT (UE ThirdParty) | Present | Medium | BSD-licensed; UE builds it as float. Not suitable as the double-precision reference without verifying build flags. |
| Eigen (UE ThirdParty) | Present | Low | Available for small linear algebra if needed. |
| `SignalProcessing` FFT | Present | Medium | Float, audio-oriented, 1-D. Not a reference implementation. |
| LowLevelTests + Catch2 | Present | Medium | Must prove it builds against the *installed* engine in M01; fall back to Automation-only. |
| Fab / Quixel Bridge | Installed | **High (licensing)** | Fab-licensed content may not be redistributed in source form. **The repository is public** (owner decision), so Fab/Megascans assets must not be committed. See §8. |
| Nanite / Lumen / VSM | Hardware-limited | **High (dev GPU)** | SM5 on this GPU means no Nanite. Design content so it does not depend on Nanite: authored LODs, scalable lighting. |
| GPU compute (RDG / global shaders) | SM5 compute available | Medium | Kernels can be written and validated here; performance numbers will not represent target hardware. |
| Blender 5.3 FBX/glTF export | Present | Low | Validate one asset round-trip into UE (Interchange) before batch production. |
| Git LFS on a public GitHub repo | Enabled | Medium | Free LFS storage/bandwidth quotas are limited; keep large binaries lean. |
| Remote Desktop session | Active | Medium | Editor UI over RDP on an iGPU will be sluggish. Headless builds/tests are unaffected. |

## 6. Specification issues found (preserve the stricter rule; report the conflict)

1. **Component type IDs disagree between files.** `DATA/experiment_templates.json` references `source.coherent`, `aperture.rectangular`, `aperture.double_slit` and `source.ray_bundle`. None of these exist in `DATA/optical_component_catalog.json`. `ARCHITECTURE/PROJECT_FILE_FORMAT.md` uses `source.coherent_gaussian` with `beam_waist_m`; the catalog has `source.gaussian` with `waist_radius_m`. **Proposal:** the catalog is canonical. Add the missing types and fix the other files during M01.
2. **Catalog is incomplete against `DESIGN/COMPONENT_LIBRARY_SPEC.md`.** The spec lists 15 initial components; the catalog defines 10. Missing: point source, spherical mirror, rectangular aperture, amplitude modulator, complex-field sensor.
3. **Validation rules are under-specified.** `amplitude` parameters have no bounds. `splitter.ideal` does not require `transmission + reflection ≤ 1`, although `GEOMETRIC_OPTICS.md` requires energy accounting. Stricter rule adopted: enforce `T + R ≤ 1` (equality for a lossless ideal splitter).
4. **Two simulation presets violate their own solver's sampling limits.** These are exactly the cases the sampling diagnostics must catch:
   - `preset_double_slit` (Fresnel, N = 1024, Δx = 5 µm, λ = 532 nm, z = 0.5 m). Grid width L = 5.12 mm. The transfer-function form of Fresnel propagation needs Δx ≥ λz/L ≈ 52 µm, so it would alias here. Use the impulse-response / single-FFT form, or widen the grid. The single-slit envelope (λz/a) is also likely to exceed the 5.12 mm window, causing wraparound.
   - `preset_gaussian_beam` (angular spectrum, N = 512, Δx = 10 µm, λ = 633 nm, z = 0.1 m). The unpadded angular-spectrum transfer function is alias-free only for z ≤ NΔx²/λ ≈ 0.081 m. Needs 2× zero-padding or band-limited angular spectrum (Matsushima & Shimobaba, 2009).
   - `preset_plane_wave_demo` (z = 0.05 m vs limit ≈ 0.062 m) is within limits.
5. **`DESIGN/concept_images/HOLOSPHERE_DESKTOP_UI_WIREFRAME.svg` is not well-formed XML** (unescaped `&` in "Lenses & Mirrors"), so browsers will not render it. Trivial fix (`&amp;`); left untouched pending approval to edit the package.
6. **Persistence has two candidate sources of truth.** `DATA_MODEL.md` asks for versioned JSON *and* a UE-native save strategy. Proposal ADR-004 makes JSON canonical.
7. **Units.** The spec mandates SI metres internally; UE world units are centimetres and Blender defaults to metres. A single explicit conversion boundary is needed (ADR-003).

## 7. Proposed module boundaries

One plugin, `Plugins/HoloSphere/`, inside a new UE project at the repository root (`HoloSphereVirtual.uproject`). Modules are created **only when their milestone starts**: no empty shells.

| Module | Type | Depends on | Created in |
|---|---|---|---|
| `HoloCore` | Runtime, **Core-only** (no UObject) | Core, Json | M01 |
| `HoloServices` | Runtime | HoloCore, CoreUObject, Engine | M01–M02 |
| `HoloOptics` | Runtime, Core-only | HoloCore | M03 |
| `HoloWaveOptics` | Runtime, Core-only | HoloCore (+ FFT, ADR-005) | M04 |
| `HoloVisualization` | Runtime | HoloCore, HoloServices, Engine, RenderCore | M03–M05 |
| `HoloCGH` | Runtime, Core-only | HoloCore, HoloWaveOptics | M07 |
| `HoloCompute` | Runtime | HoloCore, RenderCore, RHI | M06 |
| `HoloUI` | Runtime | HoloServices, UMG, Slate | M02 |
| `HoloLaboratory` | Runtime | HoloServices, HoloVisualization | M02 |
| `HoloDeviceDesigner` | Runtime (+ Editor sub-module if needed) | HoloServices, HoloOptics | M08 |
| `HoloExperiments` | Runtime | HoloServices, solver modules | M10 |
| `HoloAudio` | Runtime | HoloServices, AudioMixer | M02 (foundation), M11 |
| `HoloTests` | Editor / developer-only | everything (integration tests) | M01 |

"Core-only" modules implement the spec rule that *solvers must not depend on Actors, Widgets, Materials or Niagara* at the build-system level: they physically cannot include Engine headers. This keeps them testable without the editor. `HoloServices` holds the UObject subsystems named in `SYSTEM_ARCHITECTURE.md` (`UHoloProjectSubsystem`, `UHoloExperimentSubsystem`, `UHoloComponentRegistry`, `UHoloAssetRegistry`, …).

## 8. Proposed architecture decisions (pending your review)

| ADR | Decision | Why |
|---|---|---|
| ADR-001 Engine | UE 5.8.3 launcher build, Win64, MSVC 14.44 / SDK 22621. No engine source build. | Proven by probe; simplest to reproduce. |
| ADR-002 Rendering baseline | Content must look correct at **SM5 without Nanite**: authored LODs, scalable lighting, a "low effects" profile. Nanite/Lumen are optional enhancements on capable GPUs. | The dev GPU cannot run Nanite; spec already requires a low-effects mode. |
| ADR-003 Units & axes | Solvers use SI metres (double). UE world = cm. Conversion only in `HoloServices`/`HoloVisualization`. Component-local optical axis = +X (UE forward), Z up, left-handed (UE convention), documented and tested. Blender exports in metres with an explicit import scale. | One boundary; spec DATA_MODEL rule. |
| ADR-004 Persistence | Canonical project = versioned JSON (`*.holo.json`) with semver `schema_version`. Large arrays go in binary sidecars with a header + SHA-256. A UE SaveGame is used only for user settings, never for project data. Unknown major versions are refused. | Avoids two sources of truth; meets checksum/migration rules. |
| ADR-005 FFT | CPU reference: double-precision FFT, either vendored pocketfft (BSD-3-Clause, header-only, arbitrary sizes) or an in-house radix-2 + Bluestein. Either way, tested against a naive DFT and analytic transforms. Licence verified at acquisition. GPU FFT decided in M06. | UE's bundled FFTs are float / audio-oriented. |
| ADR-006 Complex layout | CPU: `std::complex<double>` (standard guarantees `{re, im}` array layout). GPU upload: explicit `float2` buffers via a documented conversion; never `memcpy` of CPU structs. | Spec DATA_MODEL rule. |
| ADR-007 Async | Solver runs on `UE::Tasks` workers with an atomic cancellation token and progress callback. Results are published as immutable `TSharedRef<const FResult>` snapshots on the game thread. | Never block the game thread; immutable snapshots. |
| ADR-008 Tests | Two tiers: (a) fast standalone LowLevelTests (Catch2) for Core-only modules; (b) UE Automation (`-nullrhi`) for subsystem, serialization and integration tests. Both run from one script. | Editor start-up costs ~75 s per launch. |
| ADR-009 Assets in a public repo | Commit only **original** (Blender-script-generated) or **CC0 / CC-BY** assets with provenance manifests. No Fab/Megascans/marketplace source files in the repository. | Public repository + licence policy. |

## 9. Asset acquisition strategy

1. **Original-first.** The `BLENDER/asset_tasks.csv` items are distinctive instruments with no off-the-shelf equivalent. Generate them with idempotent `bpy` scripts in `Tools/Blender/` (Blender 5.3 headless, verified). Each run emits `.blend` (LFS), `.fbx`/`.glb`, preview render, metadata JSON and a validation report.
2. **External only for generic materials and textures**, from CC0 sources (e.g. Poly Haven, ambientCG). Verify the licence on the actual asset page at download time and record it with `DATA/asset_manifest_template.json`.
3. **Pilot first:** build one asset (`HV_OPT_003` Adjustable Lens Mount) end-to-end, Blender → UE Interchange import → scale/pivot/collision/LOD checks, before any batch.
4. **Audio:** CC0 sound sources, or synthesised/procedural UE MetaSounds, with `DATA/audio_manifest_template.json` entries. No generated voice without checking the service terms.

## 10. Milestone plan (sizes are relative; risks drive order)

| # | Milestone | Size | Key risks / dependencies |
|---|---|---|---|
| M01 | Foundation: project + plugin, IDs, units, schema/migration, test tiers, build script | M | LowLevelTests on installed engine; fix catalog/template IDs (§6.1–6.3) |
| M02 | Desktop shell + lab blockout, mode switching, shared services | L | iGPU over RDP; **VR or desktop-only lab (Q2)** |
| M03 | Geometric optics CPU + overlays + analytic tests | M | Sign conventions, TIR/grazing edge cases |
| M04 | Scalar wave optics CPU (Fresnel, ASM, sampling diagnostics) | L | Sampling validity (§6.4), FFT choice (ADR-005) |
| M05 | Validation harness, metrics, reproducibility records | M | Gate for all later solver work |
| M06 | GPU acceleration of measured bottlenecks | L | **Dev GPU is SM5 iGPU (Q1)** |
| M07 | CGH: Fresnel/Fourier, Gerchberg–Saxton, encoding, reconstruction | M | Depends on M04/M05 |
| M08 | Device designer: placement, ports, undo/redo, presets | L | UX complexity |
| M09 | Advanced display research demos (scope-labelled) | M | Claim discipline |
| M10 | Experiments: templates, sweeps, comparison, reports | M | — |
| M11 | Audio, accessibility, profiling, packaging, clean-install test | L | Needs a clean second machine/VM; asset licence audit |
| — | Asset pipeline (cross-cutting, starts with the M02 pilot) | L | Interchange import validation |

## 11. Repository publication (owner instruction)

The owner asked for the repository, including Claude Code session transcripts, to be published **publicly** under GitHub account `skdreamdev-src` after every prompt and daily.

- `.claude/settings.json` runs `Tools/GitSync/github_sync.ps1` as a Stop hook after every Claude turn. A daily scheduled sync covers idle days while a session is open.
- Transcripts are copied to `ClaudeSessions/` with personal identifiers replaced by `[REDACTED]`, using a local-only list in `.git/info/sync-redactions.txt`.
- Commits use the `skdreamdev-src` GitHub noreply identity (repository-local git config).
- **Pending:** the GitHub CLI is not logged in as `skdreamdev-src`, so commits stay local until it is.

## 12. Questions that genuinely block implementation

- **Q1 — GPU.** Will a discrete DirectX 12 GPU with SM6 and 64-bit atomics be available, on this machine or a target machine? *Default if no:* SM5-first content (ADR-002); M06 limited to correctness validation.
- **Q2 — Laboratory mode.** Is the immersive lab a VR (head-mounted display) experience, or first-person on a monitor? This decides input, comfort settings, UI placement and the XR plugin set. *Default if unanswered:* desktop first-person, with XR deferred.
- **Q3 — Package edits.** May I correct the handoff package in place (catalog/template ID mismatches, invalid presets, broken SVG), or should fixes live only in the new project data?

Not blocking (defaults assumed): Windows desktop is the only release platform; commercial release is possible, so NonCommercial licences are excluded.

## 13. Reproducing this audit

- Probe source: `Tools/Validation/ToolchainProbe/` (build products are git-ignored).
- Build: `"C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat" HoloProbeEditor Win64 Development -Project="<repo>\Tools\Validation\ToolchainProbe\HoloProbe.uproject" -WaitMutex`
- Test: `"C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "<repo>\Tools\Validation\ToolchainProbe\HoloProbe.uproject" -ExecCmds="Automation RunTests HoloProbe;Quit" -nullrhi -unattended -nopause -nosplash -NoSound`
- Package self-check: `python -I HOLOSPHERE_VIRTUAL_CLAUDE_CODE_PACKAGE/SCRIPTS/validate_package.py` → passed (it checks JSON and required files only; it does not check SVG well-formedness).
