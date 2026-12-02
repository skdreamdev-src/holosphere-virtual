# Limitations and assumptions register

Implements SCIENCE/LIMITATIONS_AND_ASSUMPTIONS.md. The same information is shown in the application (Assumptions tab, scope labels, disclaimers, validation state of every run). New capabilities are added only with equations, supported domain, units, validation and tests.

## Global scope
| Not modelled | Status |
|---|---|
| Full vector Maxwell equations, high-NA/vector diffraction | Out of scope (scalar and geometric optics only) |
| General polarisation propagation | Not modelled; refractive interfaces use the unpolarised Fresnel average |
| Nonlinear optics, dispersion, anisotropic media | Not modelled (monochromatic, isotropic, linear) |
| Multilayer coatings, scattering, bulk absorption | Not modelled; reflectivity/transmission are scalar coefficients |
| Thermal and mechanical coupling, tolerances, calibration | Not modelled |
| Correspondence to a physical display or device | Not claimed; research demonstrations carry an explicit scope label |
| Physical hardware construction | Out of scope (virtual-only, PROJECT_RULES #1) |

## Per solver
| Solver | Validity | Main limitations | Validation used |
|---|---|---|---|
| Ray tracer (`ray.nonsequential_cpu` 1.0.0) | geometric optics where diffraction is negligible | ideal thin lens (zero spot), no aberration model except exact sphere intersection, grating efficiencies idealised (equal split), one source per run | analytical tests (Snell, TIR, Fresnel, thin lens, mirror focus, aperture area); energy-accounting invariant per run; thin-lens focus reference |
| Angular spectrum (+ band-limited) | scalar, non-paraxial, z within the sampling limit (reported) | periodic boundary without padding; evanescent policy explicit | Gaussian beam analytic, power conservation, plane-wave phase |
| Fresnel TF / IR / single-FFT, Fraunhofer | paraxial (quarter-wave check reported) | TF aliases for z > N Δx²/λ, IR/single-FFT for z < N Δx²/λ; single-FFT and Fraunhofer change the output pitch (explicit in the result) | sampled-aperture exact references (NMSE ≤ 1e-9), fringe spacing λz/d within one output pixel, sinc² envelope |
| CGH (Fourier/Fresnel, GS) | scalar, thin hologram, ideal pixelated phase modulator | no fill factor, crosstalk, flicker or polarisation; quantisation applied after iterations | GS error non-increasing; reconstruction metrics; seed reproducibility. Numerical quality does not prove physical correctness. |
| Focal stack | as the propagation method used | sampling per plane reported | thin-lens focus within one step |
| Light field | ray optics, two-plane parameterisation | depth map is a heuristic | sharpest refocus at the scene-point depth |
| Multi-plane CGH | scalar, layered targets | averaged-projection iteration without convergence guarantee; modest layer quality (correlation ~0.3–0.8) | each layer best at its own depth |
| GPU angular spectrum | as CPU ASM, float32 | square power-of-two ≤ 2048, no padding; slower than the CPU on the development iGPU | relative L2 vs CPU reference ≤ 1e-4 (measured 2e-7) |

## Visualisation
- Display images may be box-resampled to at most 512 or 1024 pixels per axis; the result is labelled and the simulation data are unchanged.
- Phase is always shown with a cyclic constant-lightness map over (−π, π].
- Cinematic view (glow, pulsing beams, chamber depth slices) is illustrative and never changes data; it is disabled by low effects / reduced motion.
- A user-imported 3D model (Inspector → Custom 3D model) is a visual only. Solvers keep the component's catalogue model (thin lens, aperture, sensor plane …), so the geometry of an imported model never enters a calculation. This is stated in the Inspector and in the attach message.
- Imported models (OBJ, glTF 2.0, binary FBX): geometry only, so materials, textures, animation and skinning are ignored.
  - Not read: ASCII or pre-2011 FBX, glTF with Draco/meshopt compression or sparse accessors.
  - FBX inherit types other than the default parent × child multiplication are approximated by that multiplication.
- Narration: the captions are the reference content.
  - The bundled voice is synthetic (Piper, CC0-trained voice model) and English only; there is no language selection yet.
  - It has been checked by automatic transcription (1.4 % word error rate) but not by a human listening pass.
- Hologram picture targets (wild world with dinosaurs, T. rex, savanna animals) are flat 2D illustrations used as target intensities. Brightness encodes depth for legibility only; the hologram reconstructs one plane, and the cinematic depth stacking in the chamber is decoration.
- The chamber's 3D hologram display (cinematic view after a picture hologram) shows original 3D models (HV_FAUNA_001) with a hologram-style material. It is an illustration of the picture: the models are not reconstructed from the computed hologram and never enter a calculation. A physical display of this kind is not claimed.
- Laboratory surface textures are procedural and illustrative (no measured materials); they never affect results.
- VR mode (OpenXR) has been tested without a headset only: rig switching, pointer logic, captions, refusal and input mappings are automated, but rendering, comfort and controller input in a real headset are not verified.
  - Station panels with full controls are available on the desktop only.
- Laboratory screens are 3D surfaces seen through the camera's fixed exposure and filmic tone mapping, so their colours are approximate (for example the dark end of viridis can look more magenta). Use the desktop view or exported images for exact colour-map values.

## Numerical environment
- Science code runs in double precision with `/fp:precise` in every build configuration (ADR-011).
- Random numbers come from a portable generator (xoshiro256**) with the seed recorded in every run.
- CPU solvers are single-threaded; typical times on an i7-8700: ASM 512² ≈ 47 ms, 1024² ≈ 200 ms.
