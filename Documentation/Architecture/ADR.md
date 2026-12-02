# Architecture Decision Records

Status key: **Accepted** = in force; **Superseded** = replaced by a later ADR.
ADR-001 to ADR-009 were proposed in the Milestone 00 audit (§8) and accepted on 2026-12-01 when the owner instructed "go end to end" (see ADR-012).

| ADR | Title | Status |
|---|---|---|
| 001 | Engine: UE 5.8.3 launcher build, Win64, MSVC 14.44, Windows SDK 10.0.22621 | Accepted |
| 002 | Rendering baseline SM5, no Nanite dependence, low-effects profile | Accepted |
| 003 | Units and axes: SI metres in solvers, one conversion boundary to UE centimetres | Accepted |
| 004 | Persistence: canonical versioned JSON + binary sidecars with SHA-256 | Accepted |
| 005 | FFT: in-house double-precision radix-2 + Bluestein, verified against naive DFT | Accepted |
| 006 | Complex layout: `std::complex<double>` on CPU, explicit `float2` conversion for GPU | Accepted |
| 007 | Async: worker tasks with cancellation tokens, immutable result snapshots | Accepted |
| 008 | Two test runners, one test source | Accepted (amended by 010) |
| 009 | Public repository: original or CC0/CC-BY assets only | Accepted |
| 010 | Engine-agnostic science layer | Accepted |
| 011 | Precise floating-point semantics in every target | Accepted |
| 012 | Resolution of the audit's blocking questions (Q1–Q3) | Accepted |
| 013 | UI technology: Slate in C++, shared by desktop and lab | Accepted |
| 014 | Laboratory built procedurally from data at runtime | Accepted |
| 015 | Laboratory art direction from the master concept board | Accepted |
| 016 | VR mode on OpenXR, alongside the desktop laboratory | Accepted (not verified on a headset) |
| 017 | In-app glTF 2.0 and binary FBX import with own readers | Accepted |
| 018 | Bundled synthetic narration voice (Piper, CC0-trained voice) | Accepted |
| 019 | Procedural world-aligned surface textures | Accepted |
| 020 | Illustrative 3D hologram display of picture holograms | Accepted |

---

## ADR-001 Engine
UE 5.8.3 launcher (installed) build at `C:\Program Files\Epic Games\UE_5.8`, Win64, MSVC 14.44.35229 (VS 2022 Build Tools), Windows SDK 10.0.22621.0. No engine source build. Installed-engine constraint: targets use the shared build environment, so module-level settings (not target-level) are used where needed (see ADR-011).

## ADR-002 Rendering baseline
The development GPU (Intel UHD 630 over RDP) runs D3D12 at SM5 without 64-bit atomics, so Nanite and hardware ray tracing are unavailable. Content must look correct at SM5: authored LODs, no Nanite dependence, dynamic GI off by default (`r.DynamicGlobalIlluminationMethod=0`), a "low effects" toggle. Packaging targets `PCD3D_SM5` (engine default), which also runs on SM6 hardware.

## ADR-003 Units and axes
Solvers use SI units in double precision. Solver frame: right-handed, **+X is the default optical axis**, +Z up. Component orientation is stored as `rotation_deg = (roll, pitch, yaw)` applied as `R = Rz(yaw)·Ry(pitch)·Rx(roll)` (right-hand rule; yaw +90° turns +X into +Y; pitch +90° turns +X into −Z). The only conversion to UE's left-handed centimetre frame lives in `HoloVisualization` (`UE = (X, −Y, Z) × 100`, orientation converted through the axis/up vectors, never through Euler angles). Blender exports metres with +X as the optical axis (see `Documentation/Assets/BLENDER_PIPELINE.md`).

## ADR-004 Persistence
The canonical project is `<name>.holo.json` (UTF-8 JSON, semver `schema_version`, currently 1.1.0). Rules: unknown major versions are refused; older versions are migrated (1.0.0 = the draft in `ARCHITECTURE/PROJECT_FILE_FORMAT.md`); newer minor versions open read-only. Saves are atomic (temporary file + rename) and keep one `.bak`. Large arrays (complex fields) go in binary sidecars (`HOLOFLD1` header, float64 payload) referenced by relative, path-checked names with SHA-256. A UE `USaveGame` is used **only** for user preferences (UI, accessibility, audio, comfort), never for project data, so there is one source of truth (resolves audit finding 6.6).

## ADR-005 FFT
CPU reference FFT is implemented in-house (iterative radix-2 for powers of two, Bluestein for other sizes) in double precision, avoiding third-party licence and compatibility questions. Verified against a naive DFT, Parseval's theorem and analytic transforms. GPU FFT is decided in Milestone 06.

## ADR-006 Complex layout
CPU: `std::complex<double>` (the standard guarantees `{re, im}` array layout). GPU buffers are filled by explicit conversion to `float2`; CPU structs are never `memcpy`'d to shader buffers.

## ADR-007 Async execution
Solvers run on `UE::Tasks` worker threads with a `holo::CancellationToken` and a thread-safe progress value. Inputs are immutable copies made before launch; results are published on the game thread as `TSharedPtr<const ...>` snapshots that visualisation reads but never mutates.

## ADR-008 Tests
One test source, two runners. Engine-agnostic science tests (`HOLO_TEST`) run in seconds through `Tools/Build/run_standalone_tests.ps1` and, unchanged, as UE automation tests (`HoloSphere.Science.*`). UE-dependent tests (persistence, services, UI, lab parity) are UE automation tests run headless with `-nullrhi`; GPU comparisons run with `-RenderOffscreen`. Entry point: `Tools/Build/build_and_test.ps1`. (The audit proposed UE LowLevelTests/Catch2 for tier (a); the standalone MSVC runner gives the same speed without depending on the installed engine's LowLevelTests support.)

## ADR-009 Assets in a public repository
Only original (Blender-script or synthesis-script generated) assets, or CC0/CC-BY assets with verified provenance, are committed. No Fab/Megascans/marketplace source files. Every asset has a manifest entry (`Art/**/metadata.json`, `Art/Audio/**.json`).

## ADR-010 Engine-agnostic science layer
Numerical code (`Plugins/HoloSphere/Source/*/Public|Private/Science/`) is plain C++20 with no Unreal headers, in namespace `holo`. Modules that host it depend only on `Core` (for the module boilerplate) and each other. This enforces the rule "solvers must not depend on Actors, Widgets, Materials or Niagara" at compile time, allows standalone testing, and keeps numerical truth independent of rendering. Rules: no exceptions, no iostreams, explicit export macros, unity-build-safe helper namespaces (see `Documentation/Engineering/CODING_CONVENTIONS.md`).

## ADR-011 Precise floating point
UBT compiles game targets with `/fp:fast` by default (editor targets use `/fp:precise`). That would make packaged builds produce different numbers from editor runs and from the reference tests. Every science module and HoloTests sets `FPSemantics = FPSemanticsMode.Precise` in its `Build.cs` (a module-level setting, compatible with the installed engine). Recorded in every result as part of the precision string.

## ADR-012 Resolution of the audit's blocking questions
On 2026-12-01 the owner instructed "go end to end" without answering Q1–Q3. The audit's stated defaults are therefore adopted, each chosen as the conservative option:
- **Q1 GPU →** SM5 baseline (ADR-002). Milestone 06 implements a GPU backend that runs on the available SM5 iGPU and is validated against the CPU reference; performance claims are limited to measurements on this hardware.
- **Q2 Laboratory mode →** desktop first-person (keyboard/mouse, optional teleport and snap-turn comfort settings). XR/VR is deferred; the interaction layer is kept input-agnostic so an XR pawn can be added later.
- **Q3 Package edits →** the handoff package is **not** edited (preserve existing work). Corrected canonical data lives in `Plugins/HoloSphere/Resources/Data/`; every correction is listed in `Documentation/Architecture/DATA_ERRATA.md`. The malformed SVG is reported there and a corrected copy is provided in `Documentation/Design/`.
The owner can overturn any of these; each is isolated (shader formats in config, pawn class, data directory).

## ADR-013 UI technology
The desktop shell and all in-world lab panels are Slate widgets written in C++ (`HoloUI`). Reasons: reviewable and diffable source (no binary UMG assets), testable headless, identical widgets in both modes (lab panels host the same Slate widgets through `UWidgetComponent::SetSlateWidget`), which enforces desktop/lab data parity. Styling uses the VISUAL_DIRECTION palette tokens; scaling, high-contrast and colour-blind-safe maps come from user settings.

## ADR-014 Procedural laboratory
The laboratory level is assembled at runtime from a data description (zones, stations, mesh asset paths) by `HoloLaboratory`, with engine basic shapes as placeholders when an imported mesh is missing. The map asset is a minimal shell. This keeps layout changes in reviewable source/data and lets the same description drive tests (zone/station counts, navigation reachability).

## ADR-015 Laboratory art direction from the master concept board
Status: accepted 2026-12-01 (owner chose "restyle the lab").
Context: the complete package edition adds an AI-generated concept board, a mood reference whose technical labels are not requirements (DATA_ERRATA, "Complete edition"). The laboratory looked overexposed and white next to it.
Decision: deep navy wall composite (`#1D2836`), cool blue-white diffusers, cool and violet point lights at 30 % of their former output, a light blue height fog beyond 5 m, and a fixed exposure of +0.5 EV100 (`lab_layout.json` `atmosphere`). The fixed exposure keeps the unlit station screens readable; the dimmer room light sets the mood. The central chamber gains the existing halo ring, a new projection base with cyan rings and light engine, and a 1 m glass presentation sphere (HV_ENV_002) that encloses the chamber display. The display's depth slices are centred on the sphere. The glass master has an optional Fresnel rim (RimOpacity, RimGlow). The chamber caption uses the engine's unlit text material.
Consequences: every new piece is decorative and labelled as such; data, solvers and the scientific/cinematic separation are unchanged. Not adopted from the board: hardware, display specifications, AI or multi-user features, Lumen or Nanite.

## ADR-016 VR mode on OpenXR, alongside the desktop laboratory
Status: accepted 2026-12-01 (owner: "complete this project without any condition"); amends ADR-012 Q2, which deferred XR.
Context: the spec asks for an immersive laboratory and testing "in both UX modes". ADR-012 kept the interaction layer input-agnostic so an XR rig could be added. No headset or OpenXR runtime is available on the development PC.
Decision:
- **Plugin:** the engine's OpenXR plugin is enabled. With no runtime present it reports that and the application continues without VR.
- **Rig:** the existing laboratory pawn gets a second rig: a camera locked to the headset on a floor-level origin, two aim-pose motion controllers, a pointer beam and a head-locked caption line. Selecting, teleporting, snap turning, moving the selection, the presentation toggle and the guided demonstration reuse the desktop code paths, with the trace starting from the right hand.
- **Input:** legacy action/axis mappings (`XR_*` in `Config/DefaultInput.ini`) for Touch, Index and Mixed Reality controllers. UE 5.8's OpenXR input still builds actions from them when no Enhanced Input contexts are configured; that path is deprecated, and moving to Enhanced Input mapping contexts is the upgrade path.
- **Entry and exit:** VR is entered from Settings → Virtual reality, which shows the reason when it is unavailable, or with `-vr`. It is left with Back to desktop or F2.
- **Station panels:** they stay screen-space Slate on the desktop. In VR, each station's 3D screen and captions carry the information.

Consequences: science, services and the desktop shell are unchanged. The rig, the refusal path and the input mappings are covered by automation (`HoloSphere.Laboratory.VRRigInputAndFallback`, with and without a renderer). Rendering and input inside a real headset are **not verified**; this is recorded in the limitations register and QA status.

## ADR-017 In-app glTF 2.0 and binary FBX import with own readers
Status: accepted 2026-12-01.
Context: users could attach only OBJ models in the application; FBX and glTF had to go through the editor pipeline. The engine's FBX SDK and Interchange importers are editor-side and not available in a shipped game.
Decision:
- **Readers:** engine-agnostic readers in `HoloDeviceDesigner/Science`, beside the OBJ reader (ADR-010):
  - glTF 2.0 `.gltf` and `.glb`: JSON, data URIs and external buffers, node hierarchy, triangle lists, strips and fans;
  - binary FBX 7.1+: 32- and 64-bit records, zlib-compressed arrays through an in-house DEFLATE decoder written from RFC 1950/1951, pivots, pre/post rotation, geometric transforms and the axis/unit system stored in the file.
- **Common frame:** all formats are converted to the OBJ component frame (metres, +Z up, +X optical axis).
- **Validation:** shared limits and diagnostics (64 MB, 500 000 triangles, 2 m).
- **Refused with a clear reason:**
  - Draco/meshopt compression and sparse accessors;
  - ASCII and pre-2011 FBX;
  - buffer files outside the model's folder.
- **Provenance:** the fingerprint covers the model file and its buffer files.

Consequences: the solver models are unchanged (imported models are visuals). The readers are tested on in-memory fixtures and on real Blender exports, which give identical bounds and outward winding across three FBX settings, GLB, glTF+bin and OBJ: `Tests/Fixtures/Models`, `Tools/Blender/make_import_fixtures.py`. Materials, textures, animation and skinning in imported files remain ignored.

## ADR-018 Bundled synthetic narration voice
Status: accepted 2026-12-01.
Context: MUSIC_AND_VOICE asks for optional narration with captions, prefers bundled licensed voice assets, and forbids imitating a real person without authorization and any non-opt-in cloud TTS.
Decision:
- **Generation:** the 8 caption lines are synthesised offline with Piper 1.8.0 (GPL-3.0 tool; its output is not covered) and the `en_US-mike-medium` voice. The voice weights are MIT; it was trained on the CC0 Nabu Casa / OHF crowdsourced TTS dataset and fine-tuned from a CC0 base model.
- **Format:** 48 kHz mono PCM, normalised to −20 LUFS, staged as plain WAV files.
- **Playback:** the user's own recordings take precedence, and Settings → Bundled narration voice turns the voice off.
- **Rejected alternatives:**
  - Kokoro-82M: its voices are partly derived from closed-provider TTS output and named after stock commercial voices.
  - Piper voices trained on named audiobook readers or on non-commercial data.

Consequences:
- **Provenance:** licence evidence, quotes, URLs and checksums are in `Art/Audio/Voice/voice_provenance.json`, and the files appear in the asset registry as `voice` records with their caption text.
- **Not covered:** English only (no language selection yet), and no human listening pass; an automatic Whisper transcription gave a 1.4 % word error rate.

## ADR-019 Procedural world-aligned surface textures
Status: accepted 2026-12-01.
Context: materials were flat PBR instances. The meshes are generated without production UVs, and the public repository may contain only original or CC0/CC-BY assets (ADR-009).
Decision:
- **Textures:** six original texture sets (mask + normal; resin floor, wall composite, brushed metal, polymer, fabric weave, optical breadboard with M6 holes on a 25 mm grid) are generated deterministically by `Tools/Textures/generate_textures.py`. They tile seamlessly because the noise is periodic.
- **Material:** a third master, `M_HV_Master_Textured`, projects them in world space (triplanar HLSL; whiteout normal blend) at physical tile sizes, so no UVs are needed.
- **Assignment:** eight palette materials use it, including a new breadboard top on the optical table.
- **Usage flags:** all masters set the instanced-static-mesh usage explicitly, since walls and floors are instanced.

Consequences: the textures are recorded in the asset registry (`texture` records). Glass and emissive materials stay flat. Triplanar mapping costs six texture samples per pixel; this was acceptable on the development iGPU at SM5.

## ADR-020 Illustrative 3D hologram display of picture holograms
Status: accepted 2026-12-01 (owner: "as hologram, display wild space including wild animals such as dinosaurs as 3D models").
Context: picture holograms (ADR in the milestone report, `HoloCghScenes`) are flat 2D targets of a single-plane CGH. The owner asked to see the scene as 3D models. A physically correct 3D hologram of such a scene is out of the project's validated scope (the scalar CGH is single-plane; multi-plane CGH is a research demonstration).
Decision:
- **Models:** original real-size models (HV_FAUNA_001, Blender skin-modifier skeletons; 5 dinosaurs, elephant, giraffe, 3 plants, a 40 m floating island with a volcano) through the normal asset pipeline and gates.
- **Material:** an additive, unlit hologram master (Fresnel rim, scan lines, flicker; `Motion` = 0 under reduced motion or low effects).
- **Display rules:** the chamber shows the models only in the **cinematic** view and only when the newest hologram used a picture target, so the scientific view keeps the numerical reconstruction. The scene's models come from `lab_layout.json` `hologram_diorama`; each model lists the pictures it belongs to.
- **Labelling:** the caption says the 3D view is illustrative and not computed light.

Consequences: data and solvers are unchanged, and the separation of science and decoration (PROJECT_RULES) holds. The display is tested by `HoloSphere.Laboratory.HologramDiorama3D` (scientific vs cinematic, per-picture model sets, patterns without a scene). The models carry no rigs: the animation is a turntable plus an orbiting pterosaur.

