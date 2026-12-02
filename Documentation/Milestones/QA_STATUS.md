# QA checklist status (IMPLEMENTATION/QA_CHECKLIST.md)

| Item | Status | Evidence |
|---|---|---|
| Clean compile on documented engine version | Done | `Tools/Build/build_and_test.ps1` (UE 5.8.3, MSVC 14.44.35229); Shipping package built |
| No unresolved module/plugin dependencies | Done | Editor and Shipping targets link; packaged build runs |
| Project create/save/load/migrate tests | Done | `HoloSphere.Core.Persistence.*`, `HoloSphere.Services.Project.*` |
| Solver input validation | Done | Preflight tests per solver (`HoloSphere.Experiments.*`), catalogue validation tests, ~60 ray + wave/CGH diagnostic codes |
| Analytical optics tests | Done | 31 optics + 33 wave/CGH/display science tests; end-to-end template runs within tolerance |
| Numerical sampling and aliasing warnings | Done | `Wave.PresetSamplingDiagnostics`; double-slit preflight warning test; auto-method labelling |
| CPU/GPU comparisons | Done (on one iGPU) | `HoloSphere.GPU.AngularSpectrumMatchesCpuReference` with `-RenderOffscreen`: 2.0e-7–2.3e-7 |
| Async task cancellation and error handling | Done | `Experiments.Service.AsyncRunRecordsAndSnapshots`, cancellation tests in optics/runner; failed runs are recorded |
| Desktop/lab data parity | Done | `HoloSphere.Laboratory.DesktopLabParityAndPresentationSeparation` |
| VR mode (OpenXR) | Partial (no headset available) | Rig switching, pointer, captions, refusal reason and the XR input mappings: `HoloSphere.Laboratory.VRRigInputAndFallback` (null RHI and real renderer). Rendering and controller input inside a headset not verified (ADR-016) |
| Scientific/cinematic data separation | Done | same test + `Visualization.ImageProductAndPresentationSeparation` |
| Asset provenance audit | Done | `Tools/Validation/build_asset_registry.py`: 103 records (16 models incl. the HV_FAUNA_001 hologram models, 33 materials, 12 textures, 32 sounds, 8 narration files, 2 embedded data sets), 0 violations; `HoloSphere.Services.LicencePolicy` loads the shipped registry; narration licence evidence in `Art/Audio/Voice/voice_provenance.json` |
| Blender source files retained | Done | `Art/Models/*/*.blend` (Git LFS) + generator scripts |
| UE asset import and collision checks | Done | `Saved/HoloSphere/import_report.json` (sizes match metadata in cm), `finalize_report.json` (3 LODs, box collision) |
| Surface materials | Done | `Tools/Unreal/build_materials.py`: 3 master materials (opaque, glass, textured) and 26 instances from the Blender palette, 148 mesh slots; 12 procedural textures (`Tools/Textures/generate_textures.py`) projected in world space on floor, walls, metals, polymers, fabric and the breadboard table top (ADR-019); screenshots `Documentation/Media/Screenshots` |
| User model import (licence + geometry) | Done | OBJ, glTF 2.0 (.gltf/.glb) and binary FBX in the application (ADR-017): `HoloSphere.DeviceDesigner.ModelImportLicenceAndLab`, `HoloSphere.DeviceDesigner.ModelImportGltfAndFbx`, `Science.Designer.*` (inflate, glTF, FBX, OBJ, dispatch, real Blender exports in `Tests/Fixtures/Models` agree across 6 files) |
| Audio mix controls and mute | Done | Settings panel; `UHoloAudioSubsystem::ApplySettings`; live volume changes |
| Captions/transcripts and narration | Done | Every cue has a caption in its manifest; on-screen and (in VR) head-locked captions; the guided demonstration always shows captions and is spoken by the bundled synthetic voice (ADR-018), verified playing in a `-game` run; user recordings take precedence. No human listening pass yet |
| Performance and memory profiling | Partial | CPU timings and GPU comparison recorded (M06); resource estimates enforced before allocation; no frame-time budget study across hardware |
| Accessibility options | Done | UI scale, high contrast, CVD-safe maps, reduced motion, low effects, captions, keyboard layout editing |
| Beginner help | Done | First-start welcome panel and Help (F1): bundled video guide (3½ min, narrated, captions), offline illustrated guide, one-click first experiment and dinosaur hologram (`HoloSphere.UI.HelpWelcomeAndGuide`); video rebuilt from real captures by `Tools/Video/make_video_guide.py` |
| 3D hologram display | Done (illustrative) | Picture holograms appear as 3D models in the chamber sphere in the cinematic view (ADR-020): `HoloSphere.Laboratory.HologramDiorama3D`; HV_FAUNA_001 passes the Blender gates; screenshot 06b |
| End-user installer | Done | `Tools/Build/make_installer.ps1`: per-user install, Desktop and Start-menu shortcuts, Settings › Apps entry, VC++ runtime check, uninstaller that keeps projects; install → run → uninstall → install verified on the development PC |
| Clean packaging/install test | Partial (no clean machine available) | Prerequisites staged (`-prereqs`); dependency audit PASS (`Documentation/Release/DEPENDENCY_AUDIT_SHIPPING.txt`); final Shipping package runs the full tour from `C:\HoloInstallTest` via the launcher. Not yet run on a machine without the VC++ runtime. Ready to run once Windows Sandbox is enabled (administrator + reboot): `Tools/Build/sandbox_install_test.ps1` installs the staged VC++ prerequisite in a fresh Sandbox image, runs the packaged screenshot tour and reports PASS/FAIL |
| Documentation and known limitations | Done | User guide, troubleshooting, limitations register, milestone reports, ADRs, science implementation docs |
