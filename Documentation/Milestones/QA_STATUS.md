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
| Scientific/cinematic data separation | Done | same test + `Visualization.ImageProductAndPresentationSeparation` |
| Asset provenance audit | Done | `Tools/Validation/build_asset_registry.py`: 49 records, 0 violations; `ThirdPartyNotices.md` |
| Blender source files retained | Done | `Art/Models/*/*.blend` (Git LFS) + generator scripts |
| UE asset import and collision checks | Done | `Saved/HoloSphere/import_report.json` (sizes match metadata in cm), `finalize_report.json` (3 LODs, box collision) |
| Audio mix controls and mute | Done | Settings panel; `UHoloAudioSubsystem::ApplySettings`; live volume changes |
| Captions/transcripts | Done | Every cue has a caption in its manifest; on-screen captions; guided demonstration is caption-only |
| Performance and memory profiling | Partial | CPU timings and GPU comparison recorded (M06); resource estimates enforced before allocation; no frame-time budget study across hardware |
| Accessibility options | Done | UI scale, high contrast, CVD-safe maps, reduced motion, low effects, captions, keyboard layout editing |
| Clean packaging/install test | Partial | Shipping package runs from a separate folder on the development machine; no clean second machine/VM was available |
| Documentation and known limitations | Done | User guide, troubleshooting, limitations register, milestone reports, ADRs, science implementation docs |
