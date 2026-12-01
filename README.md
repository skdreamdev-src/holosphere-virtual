# HOLOSPHERE VIRTUAL

A fully virtual holography engineering, creation and research platform built in Unreal Engine 5.8:

- an **engineering workbench** for arranging simulated optical components,
- a **hologram studio** for computer-generated holography (CGH),
- a **research simulator** for geometric and scalar wave optics,

presented through a professional desktop interface and an immersive first-person research laboratory that share one project and one service layer. Scientific results and cinematic presentation are kept strictly separate; every run records its solver, settings, seed, hashes and validation state.

![Desktop results](Documentation/Media/Screenshots/01_desktop_results_double_slit.png)
![Hologram studio](Documentation/Media/Screenshots/02_desktop_hologram_studio.png)
![Laboratory chamber](Documentation/Media/Screenshots/06a_lab_chamber_scientific.png)

## Status
Milestones M00–M11 are implemented: see [`Documentation/Milestones/MILESTONE_REPORTS.md`](Documentation/Milestones/MILESTONE_REPORTS.md) and the [QA checklist status](Documentation/Milestones/QA_STATUS.md). Final verification: 79 standalone science tests, 108 Unreal automation tests (headless) plus the GPU-vs-CPU and lab-parity tests on a real GPU, Shipping package built with prerequisites, dependency audit passed, packaged tour run from a separate folder. Known limitations: [`LIMITATIONS_REGISTER.md`](Documentation/Science/LIMITATIONS_REGISTER.md).

## Using it
- [User guide](Documentation/User/USER_GUIDE.md) · [Troubleshooting](Documentation/User/TROUBLESHOOTING.md)

## Building
Requirements: Unreal Engine 5.8 (launcher build), Visual Studio 2022 Build Tools (MSVC 14.44), Windows SDK 10.0.22621, Git LFS. Optional: Blender 5.3 (to regenerate models), Python 3.12 + NumPy/SciPy (to regenerate audio).

```powershell
git lfs pull
powershell -ExecutionPolicy Bypass -File Tools/Build/build_and_test.ps1            # standalone tests, editor build, automation tests
powershell -ExecutionPolicy Bypass -File Tools/Build/package.ps1 -Config Shipping   # Win64 package in Saved/Packages/Shipping
```

## Repository layout
| Path | Contents |
|---|---|
| `HoloSphereVirtual.uproject`, `Config/`, `Source/` | Unreal project and thin game module |
| `Plugins/HoloSphere/Source/` | 17 modules: HoloCore, HoloOptics, HoloWaveOptics, HoloCGH, HoloDisplayResearch, HoloCompute, HoloDeviceDesigner, HoloExperiments, HoloServices, HoloVisualization, HoloUI, HoloAudio, HoloLaboratory, HoloTests |
| `Plugins/HoloSphere/Resources/Data/` | Canonical component catalogue, templates, presets, lab layout, asset registry |
| `Plugins/HoloSphere/Shaders/` | GPU compute shaders (float32 FFT) |
| `Content/` | Map, imported meshes and sounds (Git LFS) |
| `Art/Models/`, `Tools/Blender/` | Original 3D assets and their Blender generators |
| `Art/Audio/`, `Tools/Audio/` | Original synthesised sounds and their generator |
| `Tools/Build/`, `Tools/Unreal/`, `Tools/Validation/` | Build, test, packaging, import and licence-audit scripts |
| `Documentation/` | ADRs, audit, milestone reports, science implementation notes, user docs, screenshots |
| `HOLOSPHERE_VIRTUAL_CLAUDE_CODE_PACKAGE/` | The original specification (unmodified; corrections in `Documentation/Architecture/DATA_ERRATA.md`) |
| `ClaudeSessions/` | Development session transcripts (Claude Code), personal identifiers redacted |

## Licences
All models and sounds are original to this project. Embedded third-party data and Unreal Engine notices: [`ThirdPartyNotices.md`](ThirdPartyNotices.md).
