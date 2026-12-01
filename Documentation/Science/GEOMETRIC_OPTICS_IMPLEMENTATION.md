# Geometric optics — CPU reference ray tracer (implementation notes)

Governing specification: `HOLOSPHERE_VIRTUAL_CLAUDE_CODE_PACKAGE/SCIENCE/GEOMETRIC_OPTICS.md`, `VALIDATION_TEST_PLAN.md`,
`LIMITATIONS_AND_ASSUMPTIONS.md`, `ARCHITECTURE/API_CONTRACTS.md`. Engineering rules: `Documentation/Engineering/CODING_CONVENTIONS.md`.

| File | Content |
|---|---|
| `Plugins/HoloSphere/Source/HoloOptics/Public/Science/HoloRayTypes.h` | Data model: `Pose`, `LocalFrame`, `ElementSpec`, `OpticalSystem`, `RaySource`, `TraceSettings`, `RaySegment`, `SensorHit`, `SensorImage`, `RayTraceResult`, enums |
| `.../Public/Science/HoloRayPhysics.h`, `Private/Science/HoloRayPhysics.cpp` | Physics helpers (reflection, Snell, Fresnel, thin lens, sphere, grating, sensor pixels, extents) |
| `.../Public/Science/HoloRayTracer.h`, `Private/Science/HoloRayTracer.cpp` | `ValidateSystem`, `EstimateResources`, `GenerateSourceRays`, `TraceRays`, `GetRayTracerInfo` |
| `Plugins/HoloSphere/Source/HoloTests/Private/Science/TestOpticsPhysics.cpp` | 11 helper tests |
| `Plugins/HoloSphere/Source/HoloTests/Private/Science/TestOpticsTracer.cpp` | 20 system tests |

Namespace `holo::ray`. Engine-agnostic C++20 (ADR-010): no UE headers, no exceptions, float64, `/fp:precise`, deterministic.
Solver id `ray.nonsequential_cpu`, version 1.0.0, precision `float64_cpu_reference`.

## 1. Coordinate and sign conventions

- **Solver frame** (ADR-003): right-handed, SI metres, +X default optical axis, +Z up. Directions are unit vectors
  (normalised internally). The UE boundary (`UE = (X, -Y, Z) * 100`) is applied outside this module.
- **Element frame** from `Pose{PositionM, Axis, Up}`: `X = normalize(Axis)`, `Z = normalize(Up - (Up.X) X)`,
  `Y = Z x X` (equals `Up x Axis` when Up is perpendicular to Axis). `X x Y = Z`, so the frame is right-handed.
  Example: Axis = +Y, Up = +Z gives local Y = -X (tested). `Up` must not be within 1 µrad of (anti)parallel to `Axis`
  (error `ray.element.up_invalid`). Round trip local↔world is tested to 1e-12 m.
- **Surface placement**: every element's functional surface is its local `X = 0` plane (vertex plane for the spherical
  mirror). Lateral surface coordinates are `(U, V) = (local Y, local Z)`.
- **Axis direction = nominal direction of light travel.** One-sided elements (plane mirror, spherical mirror, sensor)
  have their functional face on the **−Axis side**: light travelling along +Axis (`d · Axis > 0`) meets the front.
  So with default poses (Axis = +X) every element works for a beam travelling along +X. A 45° fold mirror turning
  +X into +Y has Axis = (1, −1, 0)/√2. Back-side hits are absorbed and diagnosed.
- **Spherical mirror**: `CurvatureRadiusM` R is signed. R > 0: concave towards light arriving along +Axis (converging,
  focal length R/2); R < 0: convex. Centre of curvature `C = vertex − R·Axis` (in front for R > 0). Front normal at a
  point P: `(C − P)/R`. This matches the component catalogue ("positive = concave towards the incoming beam") and is
  the "real-is-positive" mirror convention (it differs from the optical-design convention where such a mirror has R < 0).
- **Thin lens**: `FocalLengthM` f ≠ 0, f < 0 diverging. `ThinLensImageDistance(f, s)` uses 1/f = 1/s + 1/s′ with
  s > 0 for a real object on the incoming side and s′ > 0 for a real image on the outgoing side (s′ < 0: virtual image
  on the incoming side). s = f returns +∞; s = ∞ returns f; f = 0 returns NaN.
- **Refractive interface**: `IndexBefore` on the −Axis side, `IndexAfter` on the +Axis side.
- **Grating**: grooves along local Z, grating vector along local Y. Positive orders deflect towards +local Y.
- **Sensor**: columns along U (local Y), rows along V (local Z), image stored row-major `PowerW[row * PixelsX + col]`.
  Pixel `i` of `N` is centred at `(i − N/2)·pitch` (integer division) — the project grid convention, so `U = 0` is the
  centre of pixel `N/2` for even and odd N. Pixel bins are half-open `[centre − p/2, centre + p/2)`. The active area is
  therefore `U ∈ [−(N/2 + ½)p, (N − N/2 − ½)p)`: symmetric for odd N, shifted by half a pixel for even N.
- **Wavelength** `WavelengthM` is the vacuum wavelength. **OPL** = Σ n·L along each ray from the source
  (`RaySegment::OplEndM = OplStartM + MediumIndex·|EndM − StartM|`).

## 2. Element models

The extent rule: apertures → square opaque screen of half-size `ScreenHalfSizeM` (0 = unbounded plane) containing the
opening fixed by the type (the `Shape` field is ignored for aperture types); Sensor → its pixel array; all other types →
`Shape` (Circle: `ApertureRadiusM`; Rectangle: `WidthM` along U × `HeightM` along V). Rays outside the extent miss the
element entirely. Boundaries are closed (points on the edge are inside), except sensor pixel bins (half-open).

| Type | Model | Power bookkeeping | Assumptions |
|---|---|---|---|
| ThinLens | `out = normalize(d/|d·a| − h/f)` (h = in-plane hit offset). Centre ray undeflected; parallel rays meet at `C + d f/|d·a|` (f > 0) or diverge from it (f < 0); both travel directions. | Lossless | Ideal (perfect imaging of every object point, zero thickness). Warning `ray.lens.non_paraxial` when the clear-aperture radius exceeds |f|. |
| PlaneMirror | `r = d − 2(d·n)n` | `Reflectivity·P` reflected, rest absorbed; back side absorbed | One-sided, angle-independent reflectivity |
| SphericalMirror | Exact ray–sphere intersection on the cap containing the vertex; reflection about the local normal | as PlaneMirror | Cap smaller than a hemisphere: clear-aperture extent < |R| (error otherwise). Spherical aberration is included. |
| CircularAperture / RectangularAperture | Pass inside the opening, block on the screen | Blocked → `BlockedW` | Infinitely thin, perfectly opaque, no edge diffraction |
| BeamSplitter | Transmitted child keeps d; reflected child `Reflect(d, Axis)` | `T·P`, `R·P`, absorption `1 − T − R`; T + R ≤ 1 enforced | Zero thickness, no lateral shift, polarisation- and angle-independent, two-sided |
| Grating | `d′_y = d_y + mλ/(nΛ)`, `d′_z = d_z`, `d′_x = sign(d_x)√(1 − d′_y² − d′_z²)` (conical form; in the plane ⟂ grooves: n sinθ_m = n sinθ_i + mλ/Λ). n = current ray medium index. Orders with `d′_x² ≤ 0` are evanescent and skipped (diagnosed). | Default: incident power split equally among propagating requested orders (**idealised**). With `OrderEfficiencies` (one per order, each in [0,1], sum ≤ 1): order m gets `η_m·P`; the remainder and evanescent orders' shares are absorbed. | Thin transmission grating; no blaze, polarisation or Rayleigh-anomaly model; reflective gratings not modelled |
| Sensor | Records `SensorHit` (U, V, power, OPL, direction, pixel) and accumulates the hit map | Front → `DetectedW`; back → absorbed | Ideal linear detector; no QE/noise/crosstalk |
| RefractiveInterface | Snell (vector form) + unpolarised Fresnel `R = (Rs + Rp)/2`, `T = 1 − R`; refracted child first, reflected child second. TIR (incl. exactly critical incidence) → single reflected continuation (`ETermination::TotalInternalReflection`). | Refracted `(1 − R)P`, reflected `RP` | Polarisation is not tracked between interfaces (each interface uses the unpolarised average); no absorption. If the ray's current index differs from the declared incident-side index, the declared indices are used and `ray.trace.index_mismatch` is warned once per element. |
| Block | Absorbs | → `AbsorbedW` | Two-sided |

Fresnel power coefficients: `Rs = ((n1 cosi − n2 cost)/(n1 cosi + n2 cost))²`, `Rp = ((n2 cosi − n1 cost)/(n2 cosi + n1 cost))²`,
`Ts = 4 n1 n2 cosi cost/(n1 cosi + n2 cost)²`, `Tp = 4 n1 n2 cosi cost/(n2 cosi + n1 cost)²` (the `(n2 cost/n1 cosi)|t|²`
forms without division by cos i, so grazing incidence is well defined). Rs + Ts = Rp + Tp = 1 is an algebraic identity
and is tested numerically.

## 3. Sources

`RaySource` types: `CollimatedBundle` (parallel rays on a disk of `BeamRadiusM` perpendicular to `Direction`),
`PointSource` (cone of half-angle `HalfAngleRad` ∈ [0, π/2] around `Direction`), `SingleRay` (exactly one ray;
`RayCount` ignored with info `ray.source.single_ray_count`). `PowerW` is split equally among emitted rays.
Patterns: `Uniform` = Vogel (golden-angle) spiral — `r_k = R√((k + ½)/N)` on the disk (equal area per ray), or
`cosθ_k = 1 − (1 − cosθ_max)(k + ½)/N` in the cone (equal solid angle per ray); `Fan` = N rays equally spaced along the
source's Up axis in the meridional plane (`−R … R` or `−θ_max … θ_max`). `RayCount = 1` emits the chief ray. Sampling
is deterministic (no RNG).

## 4. Trace algorithm

- Non-sequential: each ray finds the nearest intersection with any element at `t > kSurfaceEpsilonM` (1 nm); the
  planar element the ray just left is skipped (a straight ray cannot meet the same plane again); a spherical mirror may
  be re-hit via its far root. Ties go to the element listed first.
- **Ray ids**: primary rays get ids `0 … N−1` in emission order. An interaction with exactly one surviving outgoing ray
  continues the same `RayId`; with two or more, every surviving branch becomes a child ray with a new id
  (`ParentRayId` = incident ray). Primary rays have `ParentRayId = kNoParentRay`.
- **Output order** is deterministic: primary rays in emission order, each ray tree depth-first, children in creation
  order (refracted/transmitted before reflected; grating orders in `Orders` order).
- **Limits** (`TraceSettings`): `MaxInteractionsPerRay` (counted along the lineage, children inherit the count),
  `MaxTotalRays` (primary + children; primaries must fit), `MinRelativePower` (outgoing rays below this fraction of the
  primary ray power are culled), `MaxPathLengthM` (cumulative geometric length per lineage; escaped segments are drawn
  to this length), `bRecordSegments` (false: no segment output, energies/hits/images unchanged),
  `MaxMemoryBytes` (validation limit on the upper-bound estimate, default 4 GiB).
- **Cancellation** is polled before every primary ray and every 4096 segments; a cancelled run returns
  `ESolverStatus::Cancelled`, info `ray.trace.cancelled`, and no partial outputs. Progress is reported about every 1 % of
  primary rays (`"trace"`) and once at 1.0 (`"complete"`).
- Invalid input → `ESolverStatus::Failed` with the validation report; nothing is traced.

## 5. Energy accounting

`EmittedW = DetectedW + AbsorbedW + BlockedW + EscapedW + TruncatedW` (checked after every run; a residual above
1e-9·EmittedW raises the internal warning `ray.trace.energy_balance`; tests require ≤ 1e-12 relative).

| Bucket | Sources |
|---|---|
| DetectedW | Sensor front-face hits |
| AbsorbedW | Block; mirror `1 − Reflectivity`; mirror/sensor back sides; splitter `1 − T − R`; grating non-diffracted efficiency and evanescent orders (explicit-efficiency mode) |
| BlockedW | Aperture screens |
| EscapedW | Rays leaving the system with no further intersection |
| TruncatedW | `MinRelativePower` culling, `MaxInteractionsPerRay`, `MaxPathLengthM`, `MaxTotalRays` |

Splitter T + R and grating efficiency sums that exceed 1 by ≤ 1e-12 (rounding) are renormalised; larger excesses are
validation errors.

## 6. Diagnostics

Errors block the run; warnings/infos are copied into `RayTraceResult::Diagnostics`. Every message states the problem,
the numbers and the remedy.

| Code | Sev. | Condition |
|---|---|---|
| `ray.settings.max_interactions` | E | MaxInteractionsPerRay ∉ [1, 1e6] |
| `ray.settings.max_total_rays` | E | MaxTotalRays < 1 |
| `ray.settings.min_relative_power` | E | MinRelativePower ∉ [0, 1) or non-finite |
| `ray.settings.max_path_length` | E | MaxPathLengthM ≤ 0 or non-finite |
| `ray.settings.max_memory` | E | MaxMemoryBytes = 0 |
| `ray.system.medium_index` | E | medium index ≤ 0 or non-finite |
| `ray.system.medium_index_below_one` | W | medium index < 1 |
| `ray.source.non_finite` | E | non-finite origin/direction/up |
| `ray.source.direction_zero_length` | E | zero direction |
| `ray.source.up_invalid` | E | up zero or parallel to direction |
| `ray.source.wavelength` | E | wavelength ≤ 0 or non-finite |
| `ray.source.power` | E | power ≤ 0 or non-finite |
| `ray.source.ray_count` | E | RayCount < 1 (bundle/point) |
| `ray.source.single_ray_count` | I | SingleRay with RayCount ≠ 1 (ignored) |
| `ray.source.too_many_rays` | E | emitted rays > MaxTotalRays |
| `ray.source.beam_radius` | E | bundle radius < 0 or non-finite |
| `ray.source.half_angle` | E | cone half-angle ∉ [0, π/2] |
| `ray.source.chief_ray_misses` | I | the chief ray hits no element |
| `ray.element.id_empty` / `ray.element.id_duplicate` | E | empty / repeated Id |
| `ray.element.non_finite` | E | non-finite pose |
| `ray.element.axis_zero_length` | E | zero axis |
| `ray.element.up_invalid` | E | up zero or parallel to axis |
| `ray.element.aperture_radius` | E | circle radius ≤ 0 (shape or circular opening) |
| `ray.element.width_height` | E | rectangle width/height ≤ 0 |
| `ray.lens.focal_length` | E | f = 0 or non-finite |
| `ray.lens.non_paraxial` | W | clear-aperture radius > |f| |
| `ray.mirror.reflectivity_range` | E | reflectivity ∉ [0, 1] |
| `ray.mirror.curvature_radius` | E | R = 0 or non-finite |
| `ray.mirror.aperture_exceeds_radius` | E | clear-aperture extent ≥ |R| |
| `ray.aperture.screen_size` | E | screen half-size < 0, non-finite, or smaller than the opening |
| `ray.splitter.coefficient_range` | E | T or R ∉ [0, 1] |
| `ray.splitter.energy` | E | T + R > 1 |
| `ray.grating.period` | E | period ≤ 0 or non-finite |
| `ray.grating.orders_empty` / `ray.grating.order_duplicate` | E | no orders / repeated order |
| `ray.grating.efficiency_count` / `_range` / `_sum` | E | efficiencies: wrong count / ∉ [0,1] / sum > 1 |
| `ray.grating.no_diffracted_orders` | W | λ/(nΛ) ≥ 2: no order m ≠ 0 can propagate at any incidence |
| `ray.sensor.pixels` / `ray.sensor.pixel_pitch` | E | < 1 pixel / pitch ≤ 0 |
| `ray.sensor.too_many_pixels` | E | more than 8192 × 8192 pixels |
| `ray.interface.index` | E | index ≤ 0 or non-finite |
| `ray.interface.index_below_one` | W | index < 1 |
| `ray.resources.memory` | E | upper-bound memory estimate > MaxMemoryBytes |
| `ray.geometry.coincident_elements` | W | two planar elements coplanar within 1 µm and overlapping |
| `ray.geometry.grazing_incidence` | W | the chief ray meets its first element beyond 89.94° |
| `ray.trace.grazing_incidence` | W | any hit beyond 89.94° (|cos| < 1e-3) during the trace |
| `ray.trace.mirror_back_side` / `ray.trace.sensor_back_side` | W | rays hit the back of a mirror / sensor (absorbed) |
| `ray.trace.evanescent_order` | W | requested grating orders were evanescent |
| `ray.trace.index_mismatch` | W | ray medium index ≠ interface's declared incident index |
| `ray.trace.max_interactions` / `max_path_length` / `max_total_rays` | W | power truncated by that limit |
| `ray.trace.below_min_power` | I | rays culled below MinRelativePower |
| `ray.trace.energy_balance` | W | internal consistency check failed (should never occur) |
| `ray.trace.cancelled` | I | run cancelled; no outputs |

## 7. Metrics

Per sensor (`<id>` = sensor Id): `<id>.detected_power` (W), `<id>.hit_count`, `<id>.centroid_u`, `<id>.centroid_v` (m,
power-weighted), `<id>.rms_spot_radius` (m, power-weighted RMS distance from the centroid, two-pass). Centroid and RMS
are flagged `bDefined = false` when the sensor detected nothing. Global: `trace.rays_emitted`, `trace.rays_total`,
`trace.segments`, `trace.energy_residual` (W).

## 8. Validity limits

- Geometric optics only: valid when apertures and features are ≫ λ. Focal spots are geometric (the ideal thin lens
  gives a zero spot); for diffraction-limited spots use the wave-optics solver. No diffraction except grating order
  directions.
- No polarisation tracking, coatings, multilayers, dispersion (one wavelength per run), bulk absorption, scattering,
  thick lenses, aspheres, GRIN media, reflective gratings.
- OPL through an ideal ThinLens excludes the lens's own phase (it has no physical thickness), so equal-OPL focusing is
  not represented. OPL through RefractiveInterfaces and uniform media is exact.
- Elements coplanar within ~1 nm cannot both interact with a ray at the same point (warning above 1 µm overlap).
- Grazing incidence (> 89.94°) is diagnosed; the thin-lens model is mathematically defined there but not physical.
- Resource estimate is an upper bound (rays × (interactions + 1) segments); it can reject runs that would in practice fit.

## 9. Tests (standalone: `Tools/Build/run_standalone_tests.ps1 -Modules HoloOptics -TestFiles 'TestOptics*.cpp'`)

| Test | Reference / invariant | Tolerance (justification) |
|---|---|---|
| `Optics.LocalFrameRoundTrip` | orthonormal right-handed frame; local↔world identity; invalid poses rejected | 1e-14 / 1e-12 m (rounding of O(1–10 m) coordinates) |
| `Optics.ReflectNormalIncidence` | exact retro-reflection | exact / 1e-15 |
| `Optics.ReflectObliqueAngleInEqualsOut` | |r·n| = |d·n|, normal component reversed, tangential kept, coplanar | 1e-15 / 1e-14 |
| `Optics.SnellRefractionSeveralAngles` | n1 sinθ1 = n2 sinθ2 at 0–89°, both normal orientations, 4 index pairs | 1e-14 |
| `Optics.TotalInternalReflectionAndCriticalAngle` | TIR beyond θc; refraction just below; exactly critical (constructed n1 = 2, sinθ = ½) treated as TIR with R → 1 | 1 − R ≤ 1e-6 at θc (1 − R ∝ √(θc − θ) amplifies 1e-16 rounding to ~1e-8) |
| `Optics.FresnelLimitsAndEnergy` | normal R = ((n1−n2)/(n1+n2))² = 0.04; grazing R = 1; Brewster Rp = 0 and Rs closed form; Rs+Ts = Rp+Tp = R+T = 1; agreement with sin²/tan² angle forms | 1e-15 … 1e-12 |
| `Optics.ThinLensDeflectionHelper` | centre ray undeflected; parallel rays through C + d f/|d·a| (f > 0) or virtual (f < 0); against-axis travel | 1e-15 |
| `Optics.ThinLensImageDistance` | 1/f = 1/s + 1/s′ sweep; sign-convention cases | 1e-15, 1e-12 |
| `Optics.SphericalMirrorGeometry` | sphere roots; vertex-side cap selection; C = V − R·Axis; front normal | 1e-15 |
| `Optics.GratingEquationHelper` | sinθ_m = sinθ_i + mλ/Λ (normal, oblique, conical, n = 1.33, rotated grooves); evanescent orders | 1e-15 |
| `Optics.SensorPixelConventionAndExtents` | pixel centre (i − N/2)p, half-open bins, shapes, screens | exact |
| `Optics.TracePlaneMirrorFoldAndNormalIncidence` | 45° fold → +Y; retro-reflection; back side absorbed | 1e-15 m, 1e-18 W |
| `Optics.TraceThinLensFocusOnAxis` | collimated bundle → RMS spot 0 at f; diverging lens virtual focus | RMS ≤ 1e-9 m (observed 6e-19 m); 1e-12 m |
| `Optics.TraceThinLensFocusTiltedBundle` | tilted bundle → centroid f·tanα, RMS 0 | 1e-12 m, 1e-9 m |
| `Optics.TraceThinLensPointSourceImage` | s′ = fs/(s − f), magnification −s′/s; defocus sanity | 1e-9 m RMS, 1e-12 m centroid |
| `Optics.TraceApertureClippingCircular` | passed fraction = a²/R_b² (Vogel stratification exact to one ray); finite screen vs independent count of source rays | 1/N; exact count |
| `Optics.TraceApertureClippingRectangular` | fraction = WH/(πR_b²) | perimeter·spacing/(2πR_b²) = 6e-3 (observed 4e-4) |
| `Optics.TraceOplUniformMedium` | OPL = n·L | 1e-15 m |
| `Optics.TraceOplThroughRefractiveInterface` | OPL = L1 + 1.5 L2, hit height, P(1 − R) with textbook R, reflected child direction/power, OPL continuity | 1e-14 m, 1e-15 relative |
| `Optics.TraceTotalInternalReflection` | 45° in glass → TIR continuation with full power; 30° → split; index-mismatch warning | 1e-14 |
| `Optics.TraceBeamSplitterEnergy` | T + R + absorption = 1; child directions and ids | 1e-18 W, 1e-15 |
| `Optics.TraceSphericalMirrorParaxialFocus` | per-ray exact transverse aberration (R/2)(1/cosθ − 1)tan2θ at R/2; exact axis crossings R/(2cosθ); third-order LSA bound h²/4R; convex virtual focus | 1e-14 m, 1e-12 m; RMS ≤ h³/(2R²) (grows with ray height) |
| `Optics.TraceGratingOrders` | sinθ = mλ/Λ, equal split, evanescent orders, explicit efficiencies | 1e-15, 1e-18 W |
| `Optics.TraceEnergyIdentityMultiElement` | identity across all buckets in a 9-element bench; OPL per segment; segments on/off identical | 1e-12 relative |
| `Optics.TraceCavityTruncationLimits` | P·0.9^64 truncated at 64 interactions; P·0.9^44 culled at MinRelativePower 1e-2; P·0.9^10 at 10 m path | 1e-13 relative |
| `Optics.TraceMaxTotalRaysTruncation` | children beyond MaxTotalRays truncated | 1e-15 relative |
| `Optics.TraceSensorHitMapTotals` | hit-map sum = Σ hit power = DetectedW; pixel index of a known hit; back side; undefined metrics flagged | 1e-15 relative |
| `Optics.TraceInvalidInputsReportCodes` | 34 invalid inputs → specific error code and `Failed`; 4 warnings that do not block | exact |
| `Optics.TraceCancellation` | pre-cancelled and progress-cancelled runs return `Cancelled` with no output; progress monotonic to 1 | exact |
| `Optics.TraceDeterminism` | two runs bitwise identical; primary emission order | exact |
| `Optics.SourceSamplingAndInfo` | Vogel mean r² = R²/2, cone mean cosθ = (1 + cosθ_max)/2, fan endpoints, chief ray; solver info; resource estimate | 1e-12 / 1e-14 relative |
