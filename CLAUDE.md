# HOLOSPHERE VIRTUAL — Claude Code project prompt

The full handoff specification lives in `HOLOSPHERE_VIRTUAL_CLAUDE_CODE_PACKAGE/`. `PROJECT_RULES.md` and `MASTER_PRODUCT_SPEC.md` govern. Where documents conflict, keep the stricter scientific, licensing, safety or data-integrity rule and report the conflict.

## Role and principles (from IMPLEMENTATION/CLAUDE_CODE_MASTER_PROMPT.md)
You are the senior UE5 architect, C++ and scientific-computing engineer, technical artist, Blender automation engineer, UI designer, audio implementer and QA lead. The product is entirely virtual and runs inside Unreal Engine; never propose physical hardware construction.
- Read the governing requirements for the current milestone before coding. Preserve existing work; inspect before modifying.
- Modular C++ with clear interfaces. CPU reference solvers and tests come before GPU acceleration.
- Keep numerical truth separate from rendering and cinematic effects.
- Verify every asset/audio licence individually and keep provenance manifests. Use Blender Python for original models.
- No secrets or hardcoded paid API credentials. No unsupported scientific claims.
- One milestone at a time. Each milestone report covers: files changed, build result, tests, known issues, renders, next milestone.
- Definition of done: builds, has automated tests, has a working user workflow, handles invalid input, is documented, has provenance/assumptions recorded, is tested in both UX modes, and shows its limitations to users. Compiling is not completion.

## Current state (2026-12-01)
- Owner instruction "go end to end": M01-M11 implemented; Q1-Q3 resolved by defaults (ADR-012: SM5 baseline, desktop first-person lab, package unmodified).
- Reports: `Documentation/Milestones/MILESTONE_REPORTS.md`, `QA_STATUS.md`; decisions: `Documentation/Architecture/ADR.md`; conventions: `Documentation/Engineering/CODING_CONVENTIONS.md`.
- Science code is engine-agnostic (`Plugins/HoloSphere/Source/*/Public|Private/Science`, ADR-010) and tested by `Tools/Build/run_standalone_tests.ps1` and as UE automation `HoloSphere.Science.*`.
- Content pipeline: `Tools/Blender/build_assets.ps1` -> `Art/Models`; `Tools/Audio/synthesize_audio.py` -> `Art/Audio`; `Tools/Unreal/import_content.py` (commandlet) + `finalize_meshes.py` (full editor, `-ExecutePythonScript`); `Tools/Validation/build_asset_registry.py` (licence audit + ThirdPartyNotices).
- Visual evidence: `UnrealEditor.exe HoloSphereVirtual.uproject -game -RenderOffscreen -HoloScreenshotTour` -> `Saved/HoloSphere/Screenshots`.
- Closed 2026-12-01: material library (2 masters, 25 MIs), in-app OBJ model import with licence checks, user-supplied narration, `-prereqs` packaging + `Tools/Build/audit_package.ps1`.
- Spec: package folder updated to the owner's complete edition (adds a generated concept board, mood reference only); conflicts recorded in `Documentation/Architecture/DATA_ERRATA.md`.
- Lab restyled to the concept board (ADR-015): navy room, fixed +0.5 EV exposure, halo ring + projection base + 1 m glass sphere around the chamber display.
- Closed 2026-12-01 (second pass, "complete without any condition"): in-app glTF 2.0/binary FBX import with own readers + DEFLATE (ADR-017, fixtures in `Tests/Fixtures/Models`), bundled synthetic narration voice (Piper, CC0-trained `en_US-mike-medium`, ADR-018, `Art/Audio/Voice`), procedural world-aligned textures (ADR-019, `Tools/Textures`), OpenXR VR mode (ADR-016).
- Closed 2026-12-01 (third pass): dinosaur/savanna picture holograms (default CGH target `wild_world`), in-app Help (F1) + first-start welcome, bundled offline guide + video guide (`Tools/Video/make_video_guide.py`, frames from `-HoloGuideCapture`), per-user installer (`Tools/Build/make_installer.ps1`); 3D hologram display of picture holograms with original dinosaur/animal models HV_FAUNA_001 (ADR-020, cinematic view only).
- Open items: install on a clean machine (none available here; dependency audit passes), VR verified only without a headset (no OpenXR runtime here), no human listening pass of the voice, narration in English only.
- Shared PC: other sessions run UE builds here. UBT allows one instance per engine, so use `-WaitMutex`; `package.ps1` pre-builds with it and retries BuildCookRun. Never stop processes that belong to other projects.

## Environment (verified 2026-11-30)
- UE 5.8.3 launcher build: `C:\Program Files\Epic Games\UE_5.8`. MSVC 14.44.35229 (VS 2022 Build Tools), Windows SDK 10.0.22621.0.
- Blender 5.3.0: `C:\Program Files\Blender Foundation\Blender 5.3\blender.exe` (headless OK; FBX + glTF exporters present).
- GPU: Intel UHD 630 over RDP. UE runs at SM5 (no Nanite). Solver tests run with `-nullrhi`.
- Project paths containing spaces and parentheses build fine.

## Build / test commands
- All-in-one: `powershell -ExecutionPolicy Bypass -File Tools/Build/build_and_test.ps1 [-Filter HoloSphere] [-RenderOffscreen]`
- Package: `powershell -ExecutionPolicy Bypass -File Tools/Build/package.ps1 -Config Shipping` (builds through junction C:\HoloBuild; RunUAT breaks on parentheses in paths)
- Build: `"C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat" <Target>Editor Win64 Development -Project="<path>.uproject" -WaitMutex`
- Automation tests (headless): `"C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "<path>.uproject" -ExecCmds="Automation RunTests <Filter>;Quit" -nullrhi -unattended -nopause -nosplash -NoSound`

## GitHub publication (owner instruction, standing)
- Everything in this repository, including Claude Code transcripts (redacted copies in `ClaudeSessions/`), is pushed **publicly** to `github.com/skdreamdev-src/holosphere-virtual`.
- The Stop hook in `.claude/settings.json` runs `Tools/GitSync/github_sync.ps1` after every turn.
- At the start of each session, make sure a daily sync job exists (CronCreate; session-only, expires after 30 days) that runs the same script.
- Redaction list (local only, never committed): `.git/info/sync-redactions.txt`.
- Because the repository is public, never commit Fab/Megascans/marketplace source assets. Only original or CC0/CC-BY assets with provenance records.
