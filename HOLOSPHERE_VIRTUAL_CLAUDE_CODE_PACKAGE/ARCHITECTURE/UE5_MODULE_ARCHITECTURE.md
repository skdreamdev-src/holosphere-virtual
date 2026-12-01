# UE5 Module Architecture

Suggested plugin: `Plugins/HoloSphere/`

| Module | Responsibility |
|---|---|
| HoloCore | Units, IDs, settings, events, project model, shared interfaces |
| HoloOptics | Geometric ray tracing and optical components |
| HoloWaveOptics | Complex fields, diffraction and propagation |
| HoloCGH | CGH algorithms and reconstruction |
| HoloCompute | CPU/GPU backend abstraction and dispatch |
| HoloVisualization | Scientific textures, plots, overlays and visualization actors |
| HoloDeviceDesigner | Virtual component placement, connections and inspection |
| HoloExperiments | Templates, runs, parameter sweeps, records and comparisons |
| HoloLaboratory | Immersive lab environment and interactions |
| HoloUI | Desktop panels, UMG widgets and shared UI models |
| HoloAudio | Ambience, spatial cues, mix controls and narration |
| HoloTests | Automation, numerical tests and integration tests |

## Module rules
- Keep modules small and dependencies acyclic.
- Prefer C++ for domain models and performance-sensitive algorithms.
- Use Blueprint for presentation and safe designer-facing configuration, not numerical truth.
- Expose stable, bounded data to Blueprint; do not expose giant arrays of complex samples as reflected properties.
- Use Unreal's actual APIs for the detected engine version. Do not assume a particular RDG or shader API without compiling a minimal test.
- Decide whether modules are Runtime or Editor only during the repository audit.
