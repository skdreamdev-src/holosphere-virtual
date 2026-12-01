# Validation and Test Plan

## Unit tests
- Complex arithmetic and field operations
- Coordinate and frequency grid generation
- FFT forward/inverse round trip
- Reflection and refraction
- Fresnel coefficients
- Lens equation
- Aperture clipping
- Plane-wave propagation
- Gaussian-beam comparison within documented approximation
- Single-slit and double-slit patterns
- CGH phase wrapping and reconstruction
- Serialization and migration

## Integration tests
- Create project, add components, save, close, reopen
- Run solver asynchronously and cancel
- Export result and reload metadata
- Desktop and lab modes display the same experiment data
- Scientific and cinematic modes do not mutate solver results
- CPU/GPU comparison

## Performance tests
Track runtime and peak memory for agreed grid sizes. Report hardware and build configuration. Establish budgets only after baseline measurement.

## Acceptance rule
A numerical test passes only against a documented analytical reference, independently validated reference implementation, or explicit invariant. A visually plausible image is not a numerical validation.
