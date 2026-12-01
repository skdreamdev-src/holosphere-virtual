# HoloWaveOptics: CPU reference scalar wave optics

Status: implemented and tested in the standalone runner (Milestone 04 scope, CPU reference). The UE integration layer is not part of this module.
Governing specs: `SCIENCE/WAVE_OPTICS.md`, `SCIENCE/NUMERICAL_METHODS_AND_SAMPLING.md`, `SCIENCE/VALIDATION_TEST_PLAN.md`, `SCIENCE/LIMITATIONS_AND_ASSUMPTIONS.md`, `ARCHITECTURE/API_CONTRACTS.md`, `ARCHITECTURE/COMPUTE_ARCHITECTURE.md`, ADR-004/005/006/010/011.

This is a **scalar** model. It does not solve the vector Maxwell equations and does not model polarisation, high-NA vector effects, or any physical device.

## 1. Source map

| Header (`Plugins/HoloSphere/Source/HoloWaveOptics/Public/Science/`) | Content |
|---|---|
| `HoloFft.h` | `FftPlan`, `FftPlan2D`, `Fft1D/2D`, `FftShift*/IfftShift*`, `SignedFrequencyIndex` |
| `HoloField.h` | `GridSpec`, `Field2D`, `ValidateGrid/ValidateField/CreateField`, `kMaxSamplesPerAxis = 16384` |
| `HoloWaveSources.h` | Plane wave, Gaussian beam, point source; apertures, slits, gratings, thin lens, masks, superposition |
| `HoloPropagation.h` | `EPropagationMethod`, `PropagationSettings`, `AnalyzeSampling`, `ValidatePropagation`, `EstimatePropagation`, `Propagate`, `PropagationPlan`, `LensFourierPlan/LensFourierTransform`, `GetPropagatorInfo` |
| `HoloWaveReference.h` | Analytic references (Gaussian beam, Fraunhofer slit/aperture/Airy) and error metrics |
| `HoloFieldIO.h` | Binary field sidecar `SaveFieldBinary` / `LoadFieldBinary` (ADR-004) |

Implementation files have the same names in `Private/Science/`. Each file-local helper namespace is uniquely named (`fft_detail`, `src_detail`, `prop_detail`, `ref_detail`, `fieldio_detail`) so UBT unity builds stay valid.

## 2. Conventions

### Units and sign
- SI units throughout: metres, radians, cycles per metre (spatial frequency), m⁻¹ for wavenumbers.
- `WavelengthM` is the wavelength **in the propagation medium** (λ₀/n). k = 2π/λ.
- Time dependence is exp(−iωt). A wave travelling towards +z therefore accumulates exp(+ikz), and a diverging spherical wave is exp(+ikr)/r. All propagators include the global phase exp(ikz) (reduced modulo 2π before it is combined with small terms).

### Grid (CODING_CONVENTIONS §3)
- Sample i of N with pitch d sits at **x_i = (i − ⌊N/2⌋)·d**, so x = 0 is sample ⌊N/2⌋ for both even and odd N.
- Data is row-major: `index = j·Nx + i`, column i ↔ x, row j ↔ y.
- Extent L = N·d; frequency step Δf = 1/(N·d); Nyquist f_N = 1/(2d).
- Centred frequency coordinates f_i = (i − ⌊N/2⌋)·Δf (after `FftShift`).

### Field normalisation
- U(x, y) = A·exp(iφ), in arbitrary amplitude units (the square root of power per area).
- Intensity = |U|² in the same arbitrary units, unless a caller states otherwise.
- `Power()` = Σ|U|²·dx·dy is the discrete approximation of ∬|U|² and is the quantity that unitary propagators conserve.
- `Phase()` is wrapped to (−π, π]; arg(0) = 0.
- Visualisation normalisation (for example, dividing by the maximum) is never applied to stored science data.

### FFT (ADR-005: in-house, double precision)
- Forward: X[k] = Σₙ x[n]·exp(−2πikn/N), unnormalised.
- Inverse: x[n] = (1/N)·Σₖ X[k]·exp(+2πikn/N), so Inverse(Forward(x)) = x.
- 2-D: rows first, then columns, gathered in blocks of 16 for cache locality.
- Power-of-two N uses iterative radix-2 Cooley–Tukey. Every other N uses Bluestein's chirp-z algorithm on a power-of-two convolution of length M ≥ 2N − 1. Twiddles and chirps come directly from cos/sin; the chirp angle uses n² mod 2N.
- Natural FFT order: bin k holds the signed index s(k) = ((k + ⌊N/2⌋) mod N) − ⌊N/2⌋.
- `FftShift` rolls by +⌊N/2⌋ (zero frequency → index ⌊N/2⌋). `IfftShift` rolls by −⌊N/2⌋. They are exact inverses for even and odd N and match numpy.
- Continuous-FT approximation on a centred grid: G(f_m) ≈ dx·dy·`FftShift`(FFT(`IfftShift`(g)))[m].
- Multithreading: none. The conventions forbid thread-owned pools, so all CPU timings below are single-threaded.

## 3. Sources and thin elements (`HoloWaveSources.h`)

| Function | Field / transmission | Checks |
|---|---|---|
| `MakePlaneWave` | A·exp(i2π(αx + βy)/λ), α = sin(TiltX), β = sin(TiltY), α² + β² < 1 | `wave.source.invalid_direction`; `wave.sampling.source_undersampled` if α/λ or β/λ > f_N |
| `MakeGaussianBeam` | A·(w₀/w)·exp(−r²/w²)·exp(i[kz + kr²/(2R) − ψ]), z_R = πw₀²/λ, w = w₀√(1 + (z/z_R)²), 1/R = z/(z² + z_R²), ψ = atan(z/z_R) | Undersampled waist (w < 2d); curvature aliasing within r ≤ 2.63w; truncation (`wave.source.truncated` if edge amplitude > 10⁻³) |
| `MakePointSource` | Exact: A·(\|z\|/r)·exp(i·s·kr). Paraxial: A·exp(i·s·k(\|z\| + ρ²/(2\|z\|))). s = sign(z); z > 0 diverging, z < 0 converging | Local fringe frequency at the grid edge vs Nyquist |
| `ApplyRectangularAperture`, `ApplySingleSlit`, `ApplyDoubleSlit` | Binary, half-open sample test −W/2 ≤ x − x_c < W/2 (10⁻⁶-sample tolerance), so width M·d covers exactly M samples | `wave.element.slits_overlap` (d ≤ a), `wave.sampling.feature_undersampled` (< 2 samples), `wave.element.exceeds_grid`, `wave.element.blocks_all` |
| `ApplyCircularAperture` | Sample-point test ρ ≤ D/2 | Same family |
| `ApplyBinaryAmplitudeGrating` | t = 1 if frac(p/Λ) < duty, else 0, p = x·cosθ + y·sinθ − offset | Period ≥ 2 projected pitches and each bar ≥ 1 pitch |
| `ApplySinusoidalPhaseGrating` | t = exp(i(m/2)·sin(2πp/Λ)); order q carries J_q(m/2)² | Orders up to \|q\| ≈ m/2 + 1 must lie below Nyquist |
| `ApplyThinLens` | t = exp(−ik((x − x_c)² + (y − y_c)²)/(2f)), optional circular pupil | `wave.sampling.lens_undersampled` unless \|f\| ≥ 2·r_max·d/λ (r_max is limited by the pupil) |
| `ApplyTransmissionMask`, `ApplyPhaseMask`, `ApplyAmplitudeMask` | Arbitrary complex, exp(iφ), or real a ≥ 0 | Size match and finiteness; `wave.element.non_passive` if \|t\| > 1 |
| `AddField` | Coherent superposition U += w·V | Same grid, wavelength and plane, otherwise `wave.element.grid_mismatch` |

A sampled hard-edged aperture is a whole number of samples wide. Its exact discrete transform is a Dirichlet kernel. The continuous sinc differs from it by the factor (πfd)/sin(πfd), which the tests account for explicitly.

## 4. Propagation methods (`Propagate`, `PropagationPlan`)

Common definitions: z = `DistanceM` (signed; negative means back-propagation), P = `PaddingFactor` ∈ {1, 2}, and z_c = N·d²/λ per axis.

| Method (`SolverInfo.Id`) | Operator | Model | Alias-free condition (per axis) |
|---|---|---|---|
| `AngularSpectrum` (`wave.angular_spectrum`) | H = exp(i2πz·√(1/λ² − fx² − fy²)) | Exact scalar Helmholtz (≡ Rayleigh–Sommerfeld) | Transfer-function phase sampled on Δu = 1/(P·L) up to f_max: u_lim = 1/(λ√((2Δu·z)² + 1)) ≥ min(f_N, 1/λ). Paraxially this is z ≤ P·z_c. |
| `BandLimitedAngularSpectrum` (`wave.angular_spectrum_band_limited`) | H as above, zeroed for \|fx\| > u_x or \|fy\| > u_y with u from the line above (Matsushima & Shimobaba 2009) | Exact scalar, band-limited | Alias-free by construction. Content above u is removed (it would leave the window) and the removed power is reported. Use P = 2 as in the paper. |
| `FresnelTransferFunction` (`wave.fresnel_transfer_function`) | H = exp(ikz)·exp(−iπλz(fx² + fy²)) | Paraxial | z ≤ P·z_c (equivalently λz·f ≤ P·L/2 for all present f) |
| `FresnelImpulseResponse` (`wave.fresnel_impulse_response`) | h = exp(ikz)/(iλz)·exp(ik(x² + y²)/(2z)); H = dx·dy·FFT(h) | Paraxial | z ≥ P·z_c (kernel chirp sampled up to the padded window edge) |
| `FresnelSingleFft` (`wave.fresnel_single_fft`) | U₂ = exp(ikz)/(iλz)·exp(ik·x₂²/(2z))·dx·dy·F[U₁·exp(ik·x₁²/(2z))] | Paraxial | z ≥ 2·a·d/λ (a = support half-width; a = L/2 gives z_c) |
| `Fraunhofer` (`wave.fraunhofer`) | Same as single-FFT without the input chirp | Far field | Fraunhofer number a²/(λz) ≤ 1/8, i.e. z ≥ 2D²/λ with D = 2a |

Implementation details:
- **Convolution methods** (the first four) embed the field centred in a P·N window (zero padding, offset ⌊PN/2⌋ − ⌊N/2⌋), apply FFT → ×H → IFFT, and crop back. Because circular convolution commutes with circular shifts, no explicit shift is needed. The impulse-response kernel is sampled in natural (ifftshifted) order, offset s(q)·d.
- **Single-FFT and Fraunhofer** write the (chirped) input directly into ifftshifted positions, take one FFT (an inverse FFT × N_total for z < 0, which evaluates the kernel at −f), and read the output in fftshifted order.
  - The output grid is stated explicitly in `Output.Grid`: P·N samples at pitch **λ\|z\|/(P·N·d)**; the window λ\|z\|/d is independent of P.
  - With P = 2 the full 2N × 2N output is returned; nothing is cropped silently.
- **Normalisation:**
  - The single-FFT and Fraunhofer forms conserve Σ|U|²dA exactly (Parseval with the dx·dy/(λz) factors).
  - The angular-spectrum and Fresnel-TF forms with |H| = 1 conserve it exactly.
  - Cropping after padding, the band limit, and dropped evanescent waves reduce it. The `power_ratio_out_in` metric reports the result.
- **Evanescent policy** (angular-spectrum methods only; relevant when d < λ/2):
  - `Drop` (default) sets H = 0 for f² > 1/λ².
  - `KeepDecaying` uses H = exp(−2πz·√(f² − 1/λ²)) for z ≥ 0.
  - `KeepDecaying` with z < 0 would amplify these components exponentially, so it is rejected (`wave.evanescent.growing`).
  - The Fresnel and Fraunhofer forms are paraxial and have no evanescent concept; the paraxial check covers them.
- **No silent fallback.** The requested method always runs (unless an *error* blocks it). Sampling problems are warnings that name the alternative with numbers.
- `PropagationPlan` validates once (grid-only), caches the transfer function, kernel spectrum or chirps, and then executes repeatedly. CGH and the display demos use it. `Execute` is const and allocates its own work buffer.
- `LensFourierPlan` / `LensFourierTransform` implement the exact 2f lens Fourier relation:
  - Forward: U_f = 1/(iλf)·∬U·exp(−i2π(x₁x₂ + y₁y₂)/(λf)), output pitch λf/(N·dx).
  - The forward map is unitary in Σ|U|²dA; the inverse is its exact inverse.
  - A paraxial-accuracy warning is raised when the grid's largest angle makes the quarter-wave error exceed π/2.

## 5. Sampling analysis (`AnalyzeSampling`, `SamplingReport`)

`AxisSampling` records, per axis:
- N and padded N; pitch, extent L, Δf (of the computational grid), Nyquist, and z_c;
- the alias-free band and the alias-free distance limits;
- the output samples, pitch and extent;
- the support interval, spectral extent and lateral spread;
- `bGridAliasFree`, `bAliasFree` and `bWithinWindow`.

`SamplingReport` adds the Fresnel number, the paraxial phase error, evanescent and band-limited power fractions, `bValid` (no warnings and no errors) and `ToText()`.

- **Grid-only** (`AnalyzeSampling(grid, λ, settings)`): conservative. It assumes content up to Nyquist and the whole window as support, and it cannot judge wraparound. This is the form used for presets.
- **Field-aware** (`AnalyzeSampling(field, settings)`, used by `Propagate`):
  - **Support** = the bounding box of samples with |U| ≥ 10⁻³·max|U|.
  - **Spectral extent** = the frequency containing 99.99 % of the marginal power per axis, computed from one unpadded FFT.
  - **Aliasing** uses the spectral extent. If only the empty part of the band would alias, the result is the Info `wave.sampling.aliasing_grid_limit`.
  - **Wraparound** (convolution methods): the support widened by the lateral spread z·tan θ (sin θ = λ·f_extent) must fit the P·N window ± 1 sample.
  - **Paraxial validity** (Fresnel family and Fraunhofer): the neglected phase k\|z\|·[√(1 − s²) − 1 + s²/2] = k\|z\|·s⁴/(2(1 + √(1 − s²))²), with s = λ·f_extent (radial), must stay below π/2. This is the Rayleigh quarter-wave criterion.
- Thresholds (10⁻³ amplitude, 99.99 % power, π/2, 1/8) are heuristics chosen for this reference implementation and are stated in every message.
- The memory limit (`EstimatePropagation` vs `MaxBytes`) is checked **before** the field-aware analysis allocates its spectrum copy.

### Presets (`DATA/simulation_presets.json`, audit §6.4), grid-only

| Preset | Method | Result |
|---|---|---|
| `preset_double_slit` (N = 1024, d = 5 µm, λ = 532 nm, z = 0.5 m) | `wave.fresnel` → Fresnel TF | `wave.sampling.aliasing` on both axes: alias-free only for z ≤ 0.04812 m. The message gives "dx >= lambda z / L = 51.95 um at the same window L = 5.12 mm, or dx >= sqrt(lambda z / (P N)) = 16.12 um at the same N" and names IR / single-FFT (valid for z ≥ 0.0481 m), P = 2 and BL-ASM. A paraxial warning is also raised (23.7 rad at the grid corner frequency). The single-FFT and IR forms are alias-free at z = 0.5 m. |
| `preset_gaussian_beam` (N = 512, d = 10 µm, λ = 633 nm, z = 0.1 m) | ASM, unpadded | `wave.sampling.aliasing`: alias-free for z ≤ 0.08084 m (z_c = 0.08088 m). "Use PaddingFactor 2 (limit 0.1617 m) or BandLimitedAngularSpectrum"; both remedies pass. |
| `preset_plane_wave_demo` (N = 512, d = 8 µm, λ = 532 nm, z = 0.05 m) | ASM | Valid, with no diagnostics (limit 0.0616 m) |

`ParsePropagationMethod` maps the preset alias `"wave.fresnel"` to `FresnelTransferFunction`. This is documented here because the preset id does not say which Fresnel form it means.

## 6. Metrics (`HoloWaveReference.h`)

Every metric returns `Metric{Name, Value, bDefined, Unit, Note}` and is **never NaN**. An undefined metric (size mismatch, empty input, zero reference norm, nothing above threshold, non-finite input) has `bDefined = false`, `Value = 0` and a Note. An optional mask restricts any metric.

| Name | Definition |
|---|---|
| `max_abs_error` | max\|c − r\| |
| `relative_l2_error` | √(Σ\|c − r\|²/Σ\|r\|²) |
| `nmse` | Σ\|c − r\|²/Σ\|r\|² |
| `nmse_optimal_scale` | min_s Σ(s·c − r)²/Σr², with s* = Σrc/Σc². s* = 0 (giving 1) if c ≡ 0. s* is recorded in the Note. |
| `phase_error_rms_rad` | d = arg(c·conj(r)) ∈ (−π, π], optionally minus the global piston arg(Σc·conj(r)); \|r\|-weighted RMS over samples where \|r\| and \|c\| both exceed the threshold (default 10⁻³) times their maxima |
| `power_deviation` | (P_c − P_r)/P_r |
| `pearson_correlation` | Pearson r; undefined if either input has zero variance |

`CompareFields` (API_CONTRACTS `Compare`) returns the first five. Mismatched grids return `wave.compare.grid_mismatch`.

## 7. Binary sidecar format (ADR-004, `HoloFieldIO.h`)

- A 64-byte little-endian header: magic `HOLOFLD1`, version 1, header size 64, Nx, Ny (int32), dx, dy, λ, z (float64), payload bytes (uint64).
- The payload: float64 re/im interleaved, row-major.
- A 32-byte **SHA-256 of header + payload**.
- Byte order is explicit, so files are host-independent.
- The loader rejects:
  - truncated files, bad magic, unsupported versions and inconsistent headers;
  - trailing bytes, checksum mismatches, and mismatches against an expected checksum (case-insensitive hex);
  - non-finite samples, and fields over the memory limit.
- A partially written file is deleted on failure.
- Paths are UTF-8. On Windows they are converted strictly to UTF-16 for `_wfopen_s`.
- Path policy (allowed folders, traversal) belongs to the UE service layer.

## 8. Diagnostic codes

- **Errors:**
  - Grid and field: `wave.grid.invalid_size`, `wave.grid.invalid_pitch`, `wave.field.invalid_wavelength`, `wave.field.invalid_plane`, `wave.field.size_mismatch`, `wave.field.non_finite`.
  - Settings and resources: `wave.settings.invalid_distance`, `wave.settings.invalid_padding`, `wave.settings.invalid_method`, `wave.settings.zero_distance`, `wave.evanescent.growing`, `wave.resource.memory_limit`, `wave.resource.dimension_limit`.
  - Run and output: `wave.run.failed`, `wave.output.non_finite`, `wave.lens.invalid_focal_length`, `wave.compare.grid_mismatch`.
  - Sources and elements: `wave.source.invalid_parameter`, `wave.source.invalid_direction`, `wave.element.invalid_parameter`, `wave.element.slits_overlap`, `wave.element.mask_size_mismatch`, `wave.element.non_finite`, `wave.element.grid_mismatch`.
  - Sidecar I/O: `wave.io.invalid_field`, `wave.io.path_encoding`, `wave.io.open_failed`, `wave.io.write_failed`, `wave.io.truncated`, `wave.io.bad_magic`, `wave.io.unsupported_version`, `wave.io.invalid_header`, `wave.io.trailing_data`, `wave.io.checksum_mismatch`, `wave.io.expected_checksum_mismatch`, `wave.io.non_finite`.
- **Warnings:** `wave.field.zero_power`, `wave.sampling.aliasing`, `wave.sampling.wraparound`, `wave.sampling.fraunhofer_invalid`, `wave.model.paraxial_invalid`, `wave.sampling.source_undersampled`, `wave.sampling.lens_undersampled`, `wave.sampling.feature_undersampled`, `wave.source.truncated`, `wave.element.exceeds_grid`, `wave.element.blocks_all`, `wave.element.non_passive`.
- **Info:** `wave.sampling.aliasing_grid_limit`, `wave.sampling.band_limited`, `wave.sampling.evanescent_present`, `wave.sampling.output_pitch_changed`, `wave.sampling.output_phase_undersampled`, `wave.run.cancelled`.

## 9. Tests (`HoloTests/Private/Science/TestWave*.cpp`, suite `Wave`)

Measured values are from the standalone Release build (MSVC 14.44, /O2 /fp:precise).

| Test | Reference | Tolerance and justification | Measured |
|---|---|---|---|
| `FftMatchesNaiveDft` | Independent naive DFT (angle uses kn mod N), 25 sizes incl. primes, odd sizes and 1 | 10⁻¹³ relative: both are backward stable, errors ~ε·log N and ε·√N | pass |
| `FftRoundTripAndParseval` | Invariants: round trip, Σ\|X\|² = N·Σ\|x\|², up to N = 4099 | 10⁻¹⁴ / 10⁻¹³ | pass |
| `Fft2DMatchesNaiveSeparable` | Direct 2-D double sum incl. 1 × N and N × 1 | 10⁻¹³ | pass |
| `FftAnalyticGaussianAndShiftedDelta` | exp(−π(x²/a² + y²/b²)) ↔ ab·exp(−π(a²fx² + b²fy²)) with dx·dy scaling (radix-2 and Bluestein grids); δ[n − m] ↔ exp(−2πikm/N) | 10⁻¹² of the peak (truncation and aliasing < 10⁻¹³ by construction) | pass |
| `FftShiftEvenOddAndGridConvention` | fftshift ordering, shift inverses, x_i, extents, Δf, Nyquist | exact | pass |
| `PlaneWavePropagationPhaseAdvance` | exp(ikz) (normal); exp(i2π(fx·x + z√(1/λ² − fx²))) for ASM and exp(ikz − iπλz·fx²) for Fresnel TF (tilted, exact grid frequency) | Intensity 10⁻¹², phase 10⁻⁹ (kz ≈ 1.3·10⁴ rad) | pass |
| `GaussianBeamVsAnalytic` | Analytic paraxial Gaussian (incl. through the waist) | ASM / BL-ASM 10⁻⁵ (non-paraxial corrections O(θ²) of the reference); Fresnel TF / IR / single-FFT 10⁻¹⁰ | ASM 2.5·10⁻⁷; TF 7.9·10⁻¹⁶; IR 1.8·10⁻¹⁵; single-FFT 8.6·10⁻¹⁶ |
| `SingleSlitFarFieldVsAnalytic` | 32 × 32-sample aperture, Fraunhofer at 2 m. Exact Dirichlet; continuous sinc²; absolute on-axis field A·W·H/(λz)·exp(ikz)/i; zeros at λz/W; single-FFT at 20 m | 10⁻¹² (exact); 4·10⁻³ (sinc², sampling factor ≤ 3.3 %); zeros < 10⁻²⁰; 5·10⁻⁴ (single-FFT residual chirp) | 5.6·10⁻¹⁶; 3.3·10⁻⁴; 4.3·10⁻⁵ |
| `DoubleSlitFringesVsAnalytic` | a = 32 µm, d = 128 µm. Fringe spacing λz/d = 16 output samples exactly; dark fringes at m = 8 + 16k; missing 4th order; exact and continuous references; Fraunhofer and single-FFT | Exact 10⁻¹² / 10⁻³; continuous 1.5·10⁻² (\|m\| ≤ 32: sampling factor ≤ 1.3 %) | 6.7·10⁻¹⁶ / 1.6·10⁻⁴; 5.3·10⁻³ |
| `EnergyConservationAndEvanescentPolicy` | Parseval: ratio = 1 for ASM/TF (d > λ/2); Drop removes exactly the evanescent power fraction; back-propagation inverts | 10⁻¹² | ratio 1 ± 10⁻¹⁴; evanescent 51.08 % |
| `BandLimitedAsmFixesAliasedCase` | w₀ = 16 µm Gaussian at z = 3·z_c vs analytic | Plain ASM > 0.1, BL-ASM(2×) < 5·10⁻³, ratio > 30 | 0.29 vs 1.4·10⁻³ |
| `PresetSamplingDiagnostics` | Section 5 table | Codes and limits | pass |
| `WraparoundAndParaxialDiagnostics` | Narrow slit → wraparound + paraxial warnings; contained Gaussian → valid | — | pass |
| `InvalidInputsRejected` | λ ≤ 0, d ≤ 0 / NaN, NaN samples, size mismatch, ∞ distance, P = 3, z = 0 (Fraunhofer), memory limit, bad source/element parameters (field unmodified) | Codes | pass |
| `CancellationAndProgress` | Pre-cancelled, cancelled mid-run, monotone progress ending at 1 | — | pass |
| `AperturesCoverExactSampleCounts`, `GratingsLensAndSources` | Sample counts; J_q(m/2)² grating orders (10⁻¹²); lens phase; point-source exact vs paraxial; Gaussian power πw₀²A²/2; two-wave fringes 4cos² | As stated in the tests | pass |
| `MetricsDefinitionsAndUndefinedCases`, `LensFourierTransformGaussian`, `FieldBinaryRoundTripAndCorruption` | Hand-computed metrics; 2f transform of a Gaussian (w_f = λf/(πw₀), peak πw₀²/(λf)) and inverse; bit-exact round trip and 9 corruption cases | Lens 10⁻¹⁰ of the peak | pass |
| `PerformanceBaselineAsm` | Timing notes only (never asserted) | — | Section 10 |

## 10. Performance baseline (CPU reference, single thread)

Hardware: Intel Core i7-8700 (6C/12T, 3.2 GHz). Build: standalone Release (/O2, /fp:precise, float64). Each value is the median of 5 runs. Other builds were running on the machine at the same time, so individual runs varied by about 25 %.

| Grid | `Propagate()` total | Field-aware analysis (1 FFT + spectrum statistics) | Transfer-function preparation | Execute (2 FFTs + multiply) |
|---|---|---|---|---|
| 512 × 512 ASM | ~47 ms | ~13 ms | ~12 ms | ~20 ms |
| 1024 × 1024 ASM | ~200 ms | ~59 ms | ~46 ms | ~88 ms |

For iterative use, `PropagationPlan` amortises the preparation step, and the analysis runs once per call to `Propagate()`.

## 11. Limitations (shown to users)

- Scalar, monochromatic, coherent fields in a homogeneous, isotropic, lossless medium. No polarisation, no vector or high-NA effects, no nonlinear or dispersive media.
- Thin-element approximation for every element. Sampled hard edges are whole numbers of samples.
- Periodic boundary for convolution methods; padding is limited to 2×. Wraparound and aliasing are **reported, not hidden**.
- The sampling thresholds are documented heuristics. The grid-only analysis is conservative; the field-aware one depends on the 99.99 % spectral-containment estimate.
- Single-threaded CPU reference: performance is a baseline for GPU work (Milestone 06), not a target.
- Visual plausibility is not validation. Only the tests listed in section 9 constitute evidence.
