# Core Data Model

## Identity and units
Use stable GUIDs for project, component, experiment and asset identities. Use SI units internally unless a field explicitly documents another convention. Store unit metadata in serialized project data and convert only at UI boundaries.

## Core structures
- `FHoloProject`: schema version, project ID, name, created/modified timestamps, unit convention, component graph, experiments, asset references.
- `FOpticalComponent`: ID, type ID, transform, enabled state, typed parameters, ports and metadata.
- `FOpticalMaterial`: refractive-index model, absorption metadata, wavelength validity range and provenance.
- `FOpticalSource`: wavelength, power/amplitude convention, polarization scope, coherence model and spatial profile.
- `FOpticalField2D`: width, height, sample pitch, coordinate origin, complex amplitude buffer, wavelength, propagation metadata.
- `FOpticalSimulationSettings`: algorithm, grid, boundary conditions, precision, propagation distance, sampling and solver version.
- `FHoloExperimentRecord`: input snapshot/hash, settings, solver version, outputs, metrics, validation status and timestamps.
- `FHoloAssetRecord`: source URL, creator, license, attribution, local path, import settings and verification date.

## Complex field representation
Represent complex values in C++ as a pair of real floating-point values or an explicitly supported complex type. Define memory layout and alignment before GPU upload. Do not assume `std::complex` binary layout matches shader buffers.

## Serialization
Use versioned JSON for interchange and a UE-native save strategy for runtime persistence. Include schema migration. Reject malformed or unsafe file paths. Store large arrays in binary sidecar files with checksums rather than bloating JSON.
