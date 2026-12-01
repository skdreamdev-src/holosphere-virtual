# Numerical Methods, Units and Sampling

## Sampling
For each spatial axis, record sample count, sample pitch, extent, frequency spacing and Nyquist frequency. Warn when the chosen grid cannot represent the highest relevant spatial frequency.

## FFT conventions
Define forward/inverse transform normalization, axis ordering, shift conventions, memory layout and treatment of even/odd dimensions. Unit tests must verify round trips and known analytic transforms.

## Boundary handling
Document zero padding, periodic wraparound and any windowing. Never hide wraparound artifacts with cosmetic post-processing in scientific mode.

## Error metrics
Support absolute error, relative L2 error, normalized mean-square error, phase error with wrapping-aware comparison, and energy/power deviation where meaningful. Avoid division by zero and report undefined metrics explicitly.

## Reproducibility
Store algorithm version, settings, precision, seed, input hash, environment and output hash. Parameter sweeps must be repeatable.
