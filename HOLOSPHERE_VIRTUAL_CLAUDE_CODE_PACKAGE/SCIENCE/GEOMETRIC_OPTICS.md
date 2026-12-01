# Geometric Optics Specification

## Scope
Implement ray-based propagation for paraxial and non-paraxial geometric configurations where ray optics is appropriate.

## Features
- Ray emission and propagation
- Reflection
- Refraction using Snell's law
- Fresnel reflectance/transmittance for supported interfaces
- Thin-lens approximation
- Apertures and stops
- Plane and spherical mirrors
- Beam splitters with declared idealized or coefficient-based models
- Optical path length
- Sensor-plane intersections and ray hit maps

## Governing equations
Snell's law: `n1 sin(theta1) = n2 sin(theta2)`  
Reflection: incident and reflected angles are equal relative to the surface normal.  
Thin lens: `1/f = 1/s + 1/s'` under the stated sign convention.  
Optical path length: `OPL = integral n(s) ds`.

## Required implementation details
- Normalize direction vectors and validate surface normals.
- Handle grazing incidence, total internal reflection and zero-length directions.
- Document sign conventions and coordinate system.
- Preserve energy accounting for supported idealized interfaces.
- Report unsupported polarization or coating effects.
- Visualize rays with explicit units and optional ray IDs.

## Tests
Normal incidence, oblique reflection, Snell-law refraction, total internal reflection, thin-lens focus, aperture clipping, OPL in uniform medium, Fresnel coefficient limits.
