# Computer-Generated Holography (CGH)

## Initial algorithms
1. Fresnel hologram calculation
2. Fourier hologram calculation
3. Gerchberg–Saxton iterative phase retrieval
4. Phase-only and amplitude hologram encoding
5. Numerical reconstruction and comparison

## Pipeline
Input object/target field → define recording/reconstruction geometry → validate sampling → compute target complex field → run selected algorithm → encode phase/amplitude → reconstruct numerically → calculate metrics → save result and provenance.

## Parameters
Wavelength, pixel pitch, hologram dimensions, propagation distance, target plane, iteration count, initialization seed, constraints, phase quantization, amplitude encoding and reconstruction algorithm.

## Outputs
- Floating-point phase map
- Floating-point amplitude map
- Normalized display texture
- Reconstructed complex field
- Intensity image
- Error metrics
- Algorithm and parameter metadata

## Validation
Test reconstruction geometry, phase wrapping, convergence behavior, deterministic seed handling, resolution dependence, target-vs-reconstruction error and edge cases. Report that visual quality does not prove physical correctness.
