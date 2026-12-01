# Limitations and Assumptions Register

Initial release is not a general-purpose full electromagnetic solver.

Explicitly limited or deferred:
- Full vector Maxwell equations
- General polarization propagation
- Nonlinear optics
- Strongly anisotropic or dispersive media beyond implemented models
- Complex multilayer coating stacks unless specifically implemented and validated
- High-NA/vector diffraction regimes
- Thermal and mechanical coupling
- Real device calibration and manufacturing tolerances
- Guaranteed correspondence to any physical display device

Every solver UI must expose a concise assumptions panel. Add new capabilities only with equations, supported domain, units, validation and tests.
