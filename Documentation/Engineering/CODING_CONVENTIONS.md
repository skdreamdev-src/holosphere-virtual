# HOLOSPHERE VIRTUAL — Engineering conventions

These rules apply to every source file in `Plugins/HoloSphere/` and `Source/`. They implement `PROJECT_RULES.md` #9–#15 and ADR-003, ADR-006, ADR-008, ADR-010 and ADR-011.

## 1. Layout

```text
HoloSphereVirtual.uproject         UE 5.8 project (repository root)
Source/HoloSphereVirtual/          thin game module: game mode, player controller, startup
Plugins/HoloSphere/
  Resources/Data/                  canonical catalogue, templates and presets (corrected copies, see ERRATA)
  Source/<Module>/
    Public/Science/*.h             engine-agnostic science headers (no UE includes)
    Private/Science/*.cpp          engine-agnostic science implementation
    Public/*.h, Private/*.cpp      Unreal-facing code (UObjects, subsystems, Slate, actors)
  Source/HoloTests/Private/Science/Test*.cpp   science tests (shared by both runners)
Tests/Standalone/standalone_main.cpp           standalone runner entry point
Tools/Build/                       build, test and packaging scripts
Tools/Blender/                     bpy asset generators (original assets)
Documentation/                     ADRs, milestone reports, user and troubleshooting guides
```

## 2. Engine-agnostic science code (ADR-010)

Science code (`Public/Science`, `Private/Science`) is compiled twice: by UnrealBuildTool inside the module, and by `Tools/Build/run_standalone_tests.ps1` with plain MSVC. Therefore:

- **No Unreal headers.** Only the C++20 standard library and other `Science/*.h` headers.
- Namespace `holo` (sub-namespaces allowed: `holo::wave`, `holo::ray`, `holo::cgh`, `holo::display`).
- UE naming style: `PascalCase` types, functions and variables; booleans prefixed `b`.
- **No exceptions** (`throw`, `try`): UE builds use `_HAS_EXCEPTIONS=0`. Report failures through `holo::ValidationReport` or a status enum.
- **No `<iostream>`, `<sstream>`, `<regex>`, `<thread>`-owned pools.** Format strings with `holo::Format`.
- **Export macro.** Every public header declares, after its includes:
  ```cpp
  #ifndef HOLOWAVEOPTICS_API
  #define HOLOWAVEOPTICS_API
  #endif
  ```
  (use the owning module's name in upper case), then marks non-inline free functions and classes with it. UBT defines the macro as dllexport/dllimport; the standalone build leaves it empty.
- **Unity builds.** UBT concatenates a module's `.cpp` files. File-local helpers must live in a uniquely named namespace (`namespace holo::fft_detail { ... }`), never a bare anonymous namespace with common names.
- Warnings are errors in the standalone build (`/W4 /WX`): no shadowing, no unused locals, no signed/unsigned mismatches, explicit narrowing casts.
- `/fp:precise` everywhere (ADR-011). Do not rely on fast-math reassociation.
- Use `std::vector` for owning buffers; check sizes against a limit **before** allocating (`holo::ResourceEstimate`, `kDefaultMaxSolverBytes`).
- Complex values are `holo::Complex` (`std::complex<double>`). GPU layouts are converted explicitly (ADR-006).
- Randomness only through `holo::Rng` with an explicit seed recorded in results.

## 3. Units and coordinates (ADR-003)

- SI units in all science code: metres, radians, seconds. Field names carry the unit (`WavelengthM`, `PitchM`, `DistanceM`, `AngleRad`).
- Solver frame: right-handed, **+X is the default optical axis**, +Z up. 2D field grids lie in the local (Y, Z) plane of the propagation direction, but science code uses plain `(x, y)` grid coordinates with `x` = column, `y` = row.
- Grid sample `i` (0-based) of `N` with pitch `dx` sits at `x_i = (i - N/2) * dx` (integer division), so `x = 0` is sample `N/2` for both even and odd `N`. FFT outputs use the same centred convention after an explicit shift.
- UE boundary (HoloServices/HoloVisualization only): `UE = (X, -Y, Z) * 100` (left-handed centimetres).

## 4. Diagnostics

- Every solver exposes `Validate…()` returning `holo::ValidationReport`; errors block runs, warnings are recorded.
- Diagnostic codes are stable dotted identifiers (`wave.sampling.aliasing`, `ray.direction.zero_length`). Messages state the problem *and* the remedy with numbers and units.
- No silent fallback to another physical model (API_CONTRACTS). If an input is outside a method's validity, report it and name the alternative.

## 5. Tests

- Science tests: `HOLO_TEST(Suite, Name)` in `Plugins/HoloSphere/Source/HoloTests/Private/Science/Test<Area>.cpp`, using `HOLO_CHECK`, `HOLO_CHECK_NEAR`, `HOLO_CHECK_MSG`, `HOLO_NOTE`. Test names must be unique across the project.
- A numerical test passes only against an analytical reference, an independent reference implementation (e.g. naive DFT) or an explicit invariant (VALIDATION_TEST_PLAN acceptance rule). Record the tolerance's justification in a comment.
- Run: `powershell -ExecutionPolicy Bypass -File Tools/Build/run_standalone_tests.ps1 [-Filter Wave] [-Verbose]`.
- UE automation (all tests incl. integration): `Tools/Build/build_and_test.ps1`.
