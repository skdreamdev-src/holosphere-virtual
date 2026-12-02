# HOLOSPHERE VIRTUAL

A fully virtual holography engineering, creation and research platform built in Unreal Engine 5.8:

- an **engineering workbench** for arranging simulated optical components,
- a **hologram studio** for computer-generated holography (CGH),
- a **research simulator** for geometric and scalar wave optics,

presented through a professional desktop interface and an immersive first-person research laboratory that share one project and one service layer. Scientific results and cinematic presentation are kept strictly separate; every run records its solver, settings, seed, hashes and validation state.

## See it

<p align="center">
  <img src="Documentation/Media/Showcase/dinosaur_hologram_3d.gif" width="640" alt="Glowing 3D models of dinosaurs, an elephant, a giraffe, plants and a smoking volcano on a floating island, turning inside the laboratory's glass sphere">
  <br><em>The 3D hologram display: a picture hologram of a wild world shown as glowing 3D models in the central chamber (cinematic view, illustrative). Recorded in the program.</em>
</p>

<p align="center">
  <a href="Documentation/Media/Video/HOLOSPHERE_Video_Guide.mp4"><img src="Documentation/Media/Showcase/video_thumbnail.jpg" width="640" alt="Video guide: click to open the 3½-minute narrated video"></a>
  <br><strong><a href="Documentation/Media/Video/HOLOSPHERE_Video_Guide.mp4">Video guide (MP4, 3½ min, narrated)</a></strong>: on the file page, choose <em>View raw</em> or the download button to play it. <a href="Documentation/Media/Video/HOLOSPHERE_Video_Guide.srt">Subtitles (SRT)</a>.
</p>

| | |
|---|---|
| ![Dinosaurs as 3D models in the chamber](Documentation/Media/Screenshots/06b_lab_chamber_cinematic.png) <br>**3D hologram display.** Picture holograms appear as 3D models in the glass sphere (cinematic view). | ![Hologram Studio with the dinosaur picture](Documentation/Media/Screenshots/02_desktop_hologram_studio.png) <br>**Hologram Studio.** A phase-only hologram (left) and its numerical reconstruction (right) of the "Wild world (dinosaurs)" picture. |
| ![Reconstruction in the chamber](Documentation/Media/Screenshots/06a_lab_chamber_scientific.png) <br>**Scientific view.** The chamber shows the computed reconstruction with its colour bar and units. | ![Double-slit result](Documentation/Media/Screenshots/01_desktop_results_double_slit.png) <br>**Results.** Double-slit interference, validated against the textbook (Fraunhofer) formula. |
| ![Optical bench](Documentation/Media/Screenshots/05_lab_optical_bench.png) <br>**Optical bench.** The open project's parts at true size on a breadboard table. | ![Ray tracing through a lens](Documentation/Media/Screenshots/03_desktop_layout_rays.png) <br>**Optical Layout.** Rays through a 100 mm lens meeting at the sensor. |
| ![Welcome panel](Documentation/Media/Screenshots/11_desktop_welcome.png) <br>**First start.** Video guide, illustrated guide, first experiment, 3D dinosaur world. | ![Help panel](Documentation/Media/Screenshots/10_desktop_help.png) <br>**Help (F1).** The same one-click starters at any time. |

More screens: [`Documentation/Media/Screenshots`](Documentation/Media/Screenshots), including the [installed release build](Documentation/Media/Screenshots/PackagedShipping).

### Evidence

| What | Where |
|---|---|
| Video guide and subtitles | [`Documentation/Media/Video`](Documentation/Media/Video) |
| Screenshots (editor run and installed release build) | [`Documentation/Media/Screenshots`](Documentation/Media/Screenshots) · [`PackagedShipping`](Documentation/Media/Screenshots/PackagedShipping) |
| Test and build results (90 standalone, 123 Unreal automation tests, package, installer round trip) | [Verification summary](Documentation/Milestones/MILESTONE_REPORTS.md#verification-summary-final-run) · [QA status](Documentation/Milestones/QA_STATUS.md) |
| Dependency audit of the release package | [`DEPENDENCY_AUDIT_SHIPPING.txt`](Documentation/Release/DEPENDENCY_AUDIT_SHIPPING.txt) |
| Asset licences and provenance (103 records) | [`asset_registry.json`](Plugins/HoloSphere/Resources/Data/asset_registry.json) · [`ThirdPartyNotices.md`](ThirdPartyNotices.md) |
| 3D models, with previews and validation | [`Art/Models/HV_FAUNA_001`](Art/Models/HV_FAUNA_001) (dinosaurs and animals) · [`Art/Models`](Art/Models) |
| Decisions and limitations | [`ADR.md`](Documentation/Architecture/ADR.md) · [`LIMITATIONS_REGISTER.md`](Documentation/Science/LIMITATIONS_REGISTER.md) |
| Illustrated beginner's guide (offline copy) | [`Documentation/User/Guide`](Documentation/User/Guide/index.html) |

## Status
Milestones M00–M11 are implemented: see [`Documentation/Milestones/MILESTONE_REPORTS.md`](Documentation/Milestones/MILESTONE_REPORTS.md) and the [QA checklist status](Documentation/Milestones/QA_STATUS.md). Final verification: 90 standalone science tests, 123 Unreal automation tests (headless) plus the GPU-vs-CPU, lab-parity and VR-rig tests on a real GPU, Shipping package built with prerequisites, dependency audit passed, packaged tour run from a separate folder. Known limitations: [`LIMITATIONS_REGISTER.md`](Documentation/Science/LIMITATIONS_REGISTER.md). Also included: model import in the application (OBJ, glTF 2.0, binary FBX), a bundled synthetic narration voice, picture holograms with a 3D dinosaur-world display, procedural world-aligned surface textures and an OpenXR VR mode (not yet verified on a headset).

## Using it
- **Install:**
  - `Tools/Build/package.ps1 -Config Shipping`, then `Tools/Build/make_installer.ps1`, gives `Saved/Packages/Installer/HOLOSPHERE_VIRTUAL_Setup_<version>.zip`.
  - End users unpack it and double-click `Install HOLOSPHERE VIRTUAL.cmd`. It is a per-user install with Desktop and Start-menu shortcuts and an Apps entry; no administrator rights are needed.
- **In the program:** **Help (F1)** opens the video guide, the illustrated guide (bundled offline in `Documentation/User/Guide`) and one-click starters.
- [Video guide](Documentation/Media/Video/HOLOSPHERE_Video_Guide.mp4) (3½ min, narrated, captions; [subtitles](Documentation/Media/Video/HOLOSPHERE_Video_Guide.srt); regenerate with `Tools/Video/make_video_guide.py`)
- [User guide](Documentation/User/USER_GUIDE.md) · [Troubleshooting](Documentation/User/TROUBLESHOOTING.md)

## Building
Requirements: Unreal Engine 5.8 (launcher build), Visual Studio 2022 Build Tools (MSVC 14.44), Windows SDK 10.0.22621, Git LFS. Optional: Blender 5.3 (to regenerate models and import fixtures), Python 3.12 + NumPy/SciPy (to regenerate audio), Pillow (textures), Piper 1.8 (narration voice; see `Tools/Audio/synthesize_narration.py`).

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
