# Compute Architecture

## Phased strategy
1. Implement deterministic CPU reference solvers.
2. Establish analytical and numerical regression tests.
3. Define backend-neutral interfaces and data layouts.
4. Implement GPU acceleration for measured bottlenecks.
5. Compare GPU output to CPU reference over representative input ranges.
6. Add profiling and resource limits.

## GPU guidance
Use UE5 Render Dependency Graph / Global Shader mechanisms only after confirming the exact engine version and compiling a minimal compute pass. Keep dispatch, resource transitions and lifetime explicit. Do not assume a third-party FFT library is compatible or redistributable without verification.

## Precision
- CPU reference: double precision where it materially improves reference accuracy.
- GPU: begin with 32-bit floating-point unless analysis justifies another format.
- Half precision: preview-only unless error testing proves suitability.
- Record precision in every run.

## Performance behavior
- Never block the game thread for large transforms.
- Provide cancellation and progress.
- Enforce memory/dimension limits before allocation.
- Avoid hidden downsampling.
- Separate simulation resolution from display resolution.
