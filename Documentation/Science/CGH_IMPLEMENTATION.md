# HoloCGH: computer-generated holography (CPU reference)

Status: implemented and tested in the standalone runner (Milestone 07 scope). Governing specs: `SCIENCE/CGH_ALGORITHMS.md`, `SCIENCE/VALIDATION_TEST_PLAN.md`, `ARCHITECTURE/API_CONTRACTS.md`.
Depends on HoloWaveOptics; read `WAVE_OPTICS_IMPLEMENTATION.md` first for its conventions on FFTs, grids, signs and metrics.

> **Numerical reconstruction quality does not prove physical correctness.** Every `CghResult` carries this sentence in `Disclaimer`, and its `SolverInfo.Limitations` lists it first.

## 1. API (`HoloCGH/Public/Science/HoloCgh.h`, namespace `holo::cgh`)

- `CghSettings`: holds every parameter, and `CghResult::Settings` echoes it.
  - Geometry, wavelength, pitch (x, y) and Nx, Ny.
  - Focal length (Fourier) or distance (Fresnel).
  - Iterations, seed, initial phase (`Zero`/`Random`) and encoding (`PhaseOnly`/`AmplitudeOnly`/`Complex`).
  - Quantisation levels; reconstruction method, padding and evanescent policy (Fresnel); `MaxBytes`.
- `CghTarget`: target intensity (Nx·Ny, ≥ 0) plus an optional signal-window mask.
- `ComputeHologram(settings, target, cancel, progress) → CghResult`. The result contains:
  - status, `SolverInfo` and diagnostics; the echoed settings; the hologram and target grids;
  - `PhaseMapRad` in [0, 2π), `AmplitudeMap`, and `DisplayTexture` in [0, 1];
  - the encoded `Hologram` and `Reconstruction` fields, and the `NormalisedIntensity`;
  - metrics and convergence curves;
  - `TargetSha256` (input hash) and `HologramSha256` (output hash);
  - the disclaimer and elapsed time.
- `ValidateCgh`, `EstimateCgh` and `GetCghInfo` implement the API_CONTRACTS operations. `ReconstructHologram` uses the settings' geometry, and `ReconstructFresnelAt` reconstructs at any distance.
- `EvaluateReconstruction(target, reconstruction, window) → metrics`. Utilities: `WrapPhaseTwoPi`, `QuantisePhase` and `QuantiseAmplitude`.

## 2. Geometry

| Geometry | Hologram → target operator | Target-plane pitch |
|---|---|---|
| Fourier | Ideal thin lens, 2f system: U_t = 1/(iλf)·∬U_h·exp(−i2π(x·x′ + y·y′)/(λf)) (`wave::LensFourierPlan`; exact and unitary) | λf/(N·dx) |
| Fresnel | Free-space propagation by +z with a same-pitch convolution propagator (ASM default; BL-ASM, Fresnel TF or IR allowed). Single-FFT and Fraunhofer are rejected because they change the pitch. | dx (same as the hologram) |

The target intensity is defined on the target-plane grid. Illumination is a uniform, unit-amplitude, normally incident plane wave.

## 3. Algorithm

1. **Validate** the settings and target, check the memory estimate, and run the sampling analysis of the forward operator: `AnalyzeSampling` (Fresnel, grid-only), or the lens-plan paraxial check (Fourier).
2. **Target amplitude.** A = c·√I, with c chosen so that ΣA²·dA_t = N·dA_h, the power of the unit illumination. Pixels outside the target have A = 0.
3. **Initial phase.**
   - φ₀ = 2π·u, with u from `holo::Rng(Seed)` (xoshiro256**), one draw per pixel in row-major order (`Random`), or φ₀ = 0 (`Zero`, which does not consume the seed).
   - The target field A·exp(iφ₀) is back-propagated (inverse operator) to the hologram plane.
4. **Iterations = 0** gives the direct hologram h, encoded as below. This is the "Fourier/Fresnel hologram" of `CGH_ALGORITHMS.md`.
5. **Iterations ≥ 1** runs Gerchberg–Saxton error reduction (PhaseOnly only):
   - H ← exp(i·arg h) (hologram constraint).
   - T = F[H]; record the errors.
   - T′ = A·exp(i·arg T) (target constraint, zero outside the target).
   - h = F⁻¹[T′]; repeat.
   - Because F is unitary in Σ|·|²dA, the Fienup error E_k = Σ(|T_k| − A)²/ΣA² is non-increasing (Fienup 1982). Entry k of each curve describes the hologram after k updates, so a run with K iterations has K + 1 entries.
6. **Encoding** is applied once, after the iterations:
   - `PhaseOnly`: φ = `QuantisePhase`(arg H, L), wrapped to [0, 2π); with L ≥ 2 it is rounded to the nearest k·2π/L, and level L wraps to 0. Amplitude = 1. Display = φ/2π.
   - `AmplitudeOnly` ("real part with offset"): a = 0.5 + 0.5·Re(h)/max|h| ∈ [0, 1], optionally quantised to k/(L − 1); phase = 0. Display = a. The reconstruction contains the target, its point-symmetric conjugate (twin) image of equal power, and a zero-order term. Info `cgh.encoding.amplitude_twin_image` asks for an off-axis target.
   - `Complex`: the unencoded h (an ideal complex modulator). Quantisation is ignored, with the warning `cgh.settings.quantisation_ignored`.
7. **Reconstruction**: the encoded hologram goes through F again. The reconstruction plane is at 2f (Fourier) or z (Fresnel). For Fresnel holograms, the field-aware sampling report of the final hologram is attached to `Sampling`, and its new codes are added to the diagnostics.

Decision on **zero iterations**: allowed. It means the direct, non-iterative hologram. A negative count, or more than 10000, is the error `cgh.settings.invalid_iterations`. Iterations > 0 with `AmplitudeOnly` or `Complex` encoding is the error `cgh.settings.iterations_require_phase_only`.

## 4. Metrics (`EvaluateReconstruction`)

I_t is the target intensity and I_r is the reconstructed intensity |U|². The signal window is the mask, or I_t > 0 when no mask is given. "On" pixels are those with I_t ≥ 0.5·max I_t.

| Name | Definition |
|---|---|
| `nmse_optimal_scale` | min_s Σ(s·I_r − I_t)²/ΣI_t² over the whole plane (scale-free) |
| `nmse_signal_window` | The same, restricted to the signal window |
| `pearson_correlation` | Pearson correlation of I_r and I_t over the whole plane |
| `diffraction_efficiency` | Σ_window I_r / Σ_all I_r |
| `uniformity` | 1 − (max − min)/(max + min) of I_r over "on" pixels |
| `speckle_contrast` | std/mean of I_r over "on" pixels |
| `gs_iterations`, `gs_final_amplitude_error` | Iteration count; final Fienup error (unquantised) |
| `power_ratio_reconstruction` | Reconstruction-window power / hologram power (< 1 when padding crops light) |

A metric whose denominator vanishes is reported as undefined, with a Note. NaN is never returned. An all-zero target is rejected before computation (`cgh.target.all_zero`), so it produces a defined error rather than a NaN.

## 5. Diagnostic codes

- **Errors:**
  - Settings: `cgh.settings.invalid_wavelength`, `invalid_pitch`, `invalid_size`, `invalid_focal_length`, `invalid_distance`, `invalid_method`, `invalid_padding`, `invalid_geometry`, `invalid_iterations`, `invalid_quantisation`, `iterations_require_phase_only`.
  - Target: `cgh.target.size_mismatch`, `invalid_value`, `all_zero`, `window_size_mismatch`.
  - Run: `cgh.resource.memory_limit`, `cgh.run.operator_failed`, `cgh.output.non_finite`.
  - Plus `wave.*` errors from the operator.
- **Warnings:** `cgh.settings.quantisation_ignored`, `cgh.target.window_empty`, plus `wave.sampling.*` / `wave.model.*` warnings.
- **Info:** `cgh.encoding.amplitude_twin_image`, `cgh.run.cancelled`.

## 6. Tests (`HoloTests/Private/Science/TestCgh.cpp`, suite `Cgh`)

Thresholds were set from measured values, with stated margins. Measured values come from the standalone Release build.

| Test | What is checked | Thresholds | Measured |
|---|---|---|---|
| `PhaseWrappingAndQuantisation` | [0, 2π) wrapping incl. −0 and 2π; exactly L levels k·2π/L; nearest-level rounding; 2π − ε → 0; amplitude levels; computed phase maps lie in range and on the configured levels | exact | pass |
| `GerchbergSaxtonConvergence` | Fienup error non-increasing (allowance 10⁻¹²·E₀); thresholds on a two-rectangle 64² target, 40 iterations | E₄₀ < 0.12 and < 0.6·E₀; NMSE < 0.05; correlation > 0.95 | E: 0.195 → 0.096; NMSE 0.079 → 0.026; correlation 0.986 |
| `SeedDeterminism` | Same seed → bit-identical phase map, reconstruction, curves and hash. Different seed → different hologram, same target hash. Zero initial phase does not depend on the seed. | exact | pass |
| `FourierHologramReconstructsBinaryTarget` | 128² "H" glyph, GS(30). Target pitch λf/(N·dx); plane at 2f; correlation; efficiency; GS beats the direct hologram; complex encoding reproduces the target to round-off; `ReconstructHologram` reproduces the stored reconstruction | correlation > 0.95, efficiency > 0.85, complex NMSE < 10⁻²⁴ | correlation 0.985, efficiency 0.905 (direct: 0.949); uniformity 0.49; speckle contrast 0.16 |
| `FresnelHologramDepthSelectivity` | 128², z₀ = 10 mm ≤ z_c (alias-free ASM). Monotone Fienup error. Reconstruction at 0.5, 0.8, 1.25 and 1.5·z₀ is worse. | > 0.9 at z₀; every wrong distance ≥ 0.4 lower | 0.976 at z₀; ≤ 0.442 elsewhere |
| `ResolutionAndQuantisationDependence` | The same physical 1.66 mm square at N = 64 and N = 128 (target pitch halves exactly: 8 vs 16 pixels); NMSE decreases from 2 → 4 → 16 levels → continuous | correlation > 0.95; monotone (0.02 allowance for the last step) | 0.985 / 0.984; NMSE 0.397 / 0.083 / 0.037 / 0.034 |
| `AmplitudeEncodingTwinImage` | Off-axis square, amplitude-only: twin power equals target power; zero order is the global maximum; amplitude map in [0, 1] | twin/target − 1 < 10⁻⁶ | equal to 4 digits |
| `InvalidInputsAndEdgeCases` | Every error code above; all-zero target; zero iterations allowed and finite; metrics of an all-zero reconstruction (NMSE = 1 defined, correlation and efficiency undefined); quantisation-ignored warning; cancellation before and during the run; SolverInfo fields | codes | pass |

Total CGH test runtime is about 0.6 s.

## 7. Limitations

- **Simulated modulator.** The model is an ideal pixelated SLM:
  - 100 % fill factor; no pixel-aperture sinc envelope, fringing field, crosstalk or phase-response nonlinearity;
  - no zero-order leakage beyond what the encoding itself produces;
  - uniform illumination only.
- Quantisation is applied once, after the iterations; GS does not optimise for the quantised levels.
- Random-phase holograms produce speckle. The metrics describe the simulated reconstruction, not a physical display or recording.
- Fresnel holograms with unpadded propagators assume periodic boundaries. The field-aware sampling report flags wraparound, which is common for broadband random-phase holograms. With `PaddingFactor` 2 the operator is no longer unitary, so GS monotonicity is not guaranteed.
- Scalar and paraxial (Fourier lens relation). No polarisation and no thick-hologram (volume grating) effects.
- **Numerical reconstruction quality does not prove physical correctness.**
