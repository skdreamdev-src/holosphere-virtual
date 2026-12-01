# Scalar Wave Optics Specification

## Scope and assumptions
Initial wave-optics engine uses scalar complex fields and paraxial/scalar approximations where appropriate. It is not a full vector Maxwell solver. Every method must state its validity conditions.

## Field definition
`U(x,y) = A(x,y) exp(i phi(x,y))`  
Intensity is proportional to `|U(x,y)|^2`, with normalization convention documented.

## Initial features
- Complex amplitude and phase representation
- Plane wave
- Gaussian beam profile
- Superposition and interference
- Single- and double-slit diffraction
- Fresnel propagation
- Angular spectrum propagation
- Fourier transform visualization
- Phase and intensity inspection
- Sampling and aliasing diagnostics

## Propagation methods
Implement a CPU reference method first. For angular spectrum propagation, document spatial-frequency coordinates, transfer function, evanescent component policy, frequency sampling and padding. For Fresnel propagation, document paraxial assumptions and sampling restrictions.

## Required controls
Grid width/height, sample pitch, wavelength, propagation distance, boundary treatment, precision, algorithm, padding and normalization.

## Outputs
Complex field, amplitude, phase, intensity, coordinate arrays or metadata, diagnostics, and numerical validity indicators.

## Required safeguards
- Reject non-positive wavelength or sample pitch.
- Detect non-finite values.
- Warn when sampling is inadequate.
- Report aliasing risk and boundary wraparound risk.
- Keep physical units separate from normalized visualization values.
