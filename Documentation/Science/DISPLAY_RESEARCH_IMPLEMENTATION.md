# HoloDisplayResearch: scope-labelled advanced-display research demonstrations

Status: implemented and tested in the standalone runner (Milestone 09 scope). Governing specs: `IMPLEMENTATION/MILESTONE_09_ADVANCED_DISPLAY.md`, `SCIENCE/LIMITATIONS_AND_ASSUMPTIONS.md` ("guaranteed correspondence to any physical display device" is explicitly out of scope).

**Every result carries a `ScopeLabel`.** Each label starts with "Research demonstration" and contains "not a model of any physical display device". A test checks this for all three demos. The labels are the `kLightFieldScopeLabel`, `kFocalStackScopeLabel` and `kMultiPlaneScopeLabel` constants. These demos make no claims about real light-field, volumetric or holographic displays.

Volumetric visualisation is a rendering concern and belongs to HoloVisualization. This module only supplies the data: light-field samples, refocused images, intensity stacks and per-layer reconstructions.

## 1. Synthetic light field (`HoloLightField.h`)

**Scope.** This is a geometric (ray) light field: straight rays, no diffraction, no occlusion, and Lambertian Gaussian voxels.

**Parameterisation.** A ray is identified by (u, v) on the aperture plane z = 0 and (s, t) on the reference plane z = D. Its transverse position at depth z is x(z) = u + (s − u)·z/D. Both planes use the centred grid u_i = (i − ⌊N_u/2⌋)·du.

**Radiance.** L(u, v, s, t) = Σ_p I_p·exp(−|x(z_p) − x_p|²/(2σ_p²)). The storage index is ((iv·Nu + iu)·Nt + it)·Ns + is.

**Sub-aperture view.** `SubApertureView(field, iu, iv)` returns L at fixed (u, v), an Ns × Nt image. A point appears at s = u + (x_p − u)·D/z_p, so the parallax between views is u·(1 − D/z_p).

**Shift-and-add refocusing** (Ng 2005), in reference-plane coordinates with α = z_f/D:

E_α(s, t) = (1/(Nu·Nv))·Σ L(u, v, s + u(1 − 1/α), t + v(1 − 1/α))

Sampling is bilinear and is zero outside the grid. A point at depth z_p is in focus at **α = z_p/D** and is imaged at s = x_p·D/z_p.

**Refocus stack** (`ComputeRefocusStack`):
- One image per requested depth.
- **Sharpness** S = N·ΣE²/(ΣE)². It equals 1 for a uniform image and grows with concentration; `BestIndex` = argmax S.
- **Depth map** (correspondence cue, cf. Tao et al. 2013): per pixel, the depth whose angular samples agree best, i.e. the minimum coefficient of variation std/mean across (u, v). Only depths whose refocused value is at least `MinRelativeIntensity` (default 0.05) of the stack maximum are considered. `DepthValid` marks the estimated pixels.

**Diagnostics:**
- Errors: `display.lightfield.invalid_settings`, `invalid_point` (z ≤ 0, σ ≤ 0, negative or non-finite), `invalid_field`, `invalid_alpha`, `no_depths`, `invalid_depth`, `invalid_threshold`, and `display.resource.memory_limit`.
- Warnings: `display.lightfield.empty_scene`, `undersampled_point` (projected σ below half a pitch), `zero_stack`.

## 2. Wave-optics focal stack (`HoloFocalStack.h`)

**Scope.** Scalar wave optics, using `holo::wave::Propagate`.

**Computation.**
- Each plane z_k is propagated independently from the input, so no error accumulates between planes. Any method, padding or evanescent policy can be used.
- Per plane, the stack stores |U|², the peak intensity, the sharpness N·ΣI²/(ΣI)², the power ratio, and whether that plane's field-aware sampling analysis raised a warning.
- The stack also reports `BestPeakIndex` and `BestSharpnessIndex`.
- Diagnostics are the union of the per-plane diagnostics (first occurrence of each code).

**Memory.** The memory for the whole intensity stack is checked before any propagation.

**Helper.** `ThinLensImageDistance(f, s_o)` returns 1/(1/f − 1/s_o), and +∞ when s_o = f.

**Errors:** `display.focalstack.no_planes`, `too_many_planes` (> 4096), `invalid_distance`, `plane_failed`, `display.resource.memory_limit`, and the `wave.*` codes of each plane.

## 3. Multi-plane (layered) CGH (`HoloMultiPlaneCgh.h`)

**Scope.** Scalar wave model, phase-only or complex hologram. It inherits the CGH disclaimer: numerical reconstruction quality does not prove physical correctness.

**Layers.** Layers k = 1..L (L ≤ 16), each a target I_k at a distinct distance z_k > 0. A same-pitch propagator is used for both P_{+z} and P_{−z}. The amplitudes A_k = c_k·√I_k each carry the unit-illumination power N.

**Direct method** (Iterations = 0):

H = (1/L)·Σ_k P_{−z_k}[A_k·exp(iφ_k)]

The phases φ_k are seeded random (layer by layer, row-major) or zero.

**Iterative method** (Iterations ≥ 1, PhaseOnly only): averaged-projection multi-plane Gerchberg–Saxton,

H ← exp(i·arg((1/L)·Σ_k P_{−z_k}[A_k·exp(i·arg P_{z_k}H)]))

`ConvergenceMeanNmse` records the mean layer NMSE per iterate (K + 1 entries). This scheme has no monotonicity guarantee for inconsistent multi-plane targets, and that is documented in `SolverInfo`.

**Encoding.** PhaseOnly (optional quantisation, [0, 2π) map) or Complex. AmplitudeOnly is rejected.

**Evaluation.** Every depth z_j is reconstructed and compared with every target k:
- `CorrelationMatrix[j·L + k]` = Pearson correlation;
- `NmseMatrix[j·L + k]` = NMSE with optimal scale;
- `LayerCorrelation` and `LayerNmse` = the diagonals;
- `CrossTalk[k]` = max_{j≠k} Correlation[j][k].

An undefined correlation is reported as 0 together with the warning `display.multiplane.undefined_correlation`.

**Errors:** `display.multiplane.invalid_grid`, `invalid_wavelength`, `invalid_method`, `invalid_padding`, `invalid_encoding`, `invalid_iterations`, `iterations_require_phase_only`, `invalid_quantisation`, `invalid_layers`, `size_mismatch`, `invalid_value`, `all_zero`, `invalid_distance`, `duplicate_distance`, `display.resource.memory_limit`, and per-depth `wave.*` sampling diagnostics.

## 4. Tests (`HoloTests/Private/Science/TestDisplayResearch.cpp`, suite `Display`)

| Test | Reference and acceptance | Measured |
|---|---|---|
| `LightFieldRefocusAndDepth` | Geometry: 9 × 9 views at 1 mm, 64 × 64 samples at 0.1 mm, D = 0.1 m. Point at z_p = 0.15 m, depth grid 0.06–0.20 m in 0.01 m steps. Checks: centre-view centroid = x_p·D/z_p and parallax u(1 − D/z_p) (5 µm); sharpest refocus at z_p (α = 1.5) within half a step; refocused peak within one sample of (x_p, y_p)·D/z_p; shift-and-add equals the stack image (round-off); with two points (0.15 m and 0.08 m), the depth map recovers both depths at their image pixels within one step. | Sharpest at 0.150 m (α = 1.500) |
| `FocalStackThinLensFocus` | (a) Plane wave + thin lens f = 30 mm, 0.8 mm pupil (N_F = 10.7, Li–Wolf focal shift ≈ 0.3 mm), BL-ASM with 2× padding, 25–35 mm in 1 mm steps: the peak and sharpest planes lie at f within one step; the peak intensity is within 30 % of the Airy value (πa²/(λf))². (b) Point source at 60 mm + f = 30 mm lens (1.6 mm pupil, N_F = 21) on 256²: the peak lies at the thin-lens image distance 60 mm within one 2 mm step. | (a) Peak and sharpest at 30.0 mm. (b) Peak at 60.0 mm; peaks 0.18 / 0.42 / 3.0 / **4.5** / 2.8 / 0.67 / 0.20 (·10³) over 54–66 mm. |
| `MultiPlaneLayersReconstructAtOwnDepth` | Three binary targets at 6, 10 and 14 mm (all ≤ z_c = 15.4 mm), 128², direct and 10 GS iterations. For every layer, correlation is highest and NMSE lowest at its own depth. Iterating lowers the mean NMSE. | Direct: layer correlation 0.31 / 0.57 / 0.69, cross-talk ≤ 0.27. GS(10): 0.43 / 0.79 / 0.60, mean NMSE 0.666 → 0.583. |
| `InvalidInputsRejected` | Error codes for all three demos, cancellation, scope labels and SolverInfo ids | pass |

Total Display runtime is about 0.8 s.

## 5. Limitations

- These are demonstrations of principles, not device models. They include no display optics, pixel structure, viewing-zone, eye-box or vergence–accommodation modelling, and no perceptual claims.
- **Light field:**
  - ray optics only, with no diffraction-limited resolution;
  - bilinear resampling blurs by up to one sample;
  - the depth map is a heuristic that works for point-like or textured scenes; uniform regions are marked invalid only by the intensity threshold.
- **Focal stack:** it inherits every validity condition of the chosen propagator; check `PlaneSamplingValid` and the diagnostics. Peak intensity can sit slightly away from the paraxial focus for small Fresnel numbers (focal shift), which is physical and not an error.
- **Multi-plane CGH:**
  - coherent superposition makes the layers interfere, and cross-talk is reported rather than suppressed;
  - reconstruction quality is modest for direct superposition (speckle) and depends on layer separation relative to the depth of field λ/NA²;
  - averaged-projection GS has no convergence guarantee, and individual layers may get worse while the mean improves.
