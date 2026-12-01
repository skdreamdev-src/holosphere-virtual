# Master Product Specification

## 1. Product vision
HOLOSPHERE VIRTUAL is a modular virtual environment for constructing optical experiments, simulating holographic phenomena, generating computer-generated holograms (CGH), exploring advanced display concepts, and presenting results in a visually compelling research laboratory.

It combines:
- A professional engineering workbench for arranging virtual optical components.
- A hologram studio for creating, previewing and exporting holographic patterns.
- A research simulator for geometric optics, scalar wave optics and selected advanced display research.
- A virtual laboratory and desktop interface for the same underlying project data.

## 2. Target users
- Optical engineering learners and practitioners
- Researchers exploring scalar wave optics and CGH methods
- Technical artists and educators
- Users creating scientific demonstrations and cinematic holographic presentations

## 3. Product modes
| Mode | Purpose | Primary interaction |
|---|---|---|
| Desktop | Dense professional workflow | Panels, inspectors, graphs, project browser |
| Laboratory | Immersive spatial workspace | Walk/teleport, select, manipulate virtual equipment |
| Engineering | Construct and configure optical layouts | Component placement and parameter editing |
| Hologram Studio | Generate and inspect holograms | Object input, algorithm settings, reconstruction |
| Research | Run controlled experiments | Parameter sweeps, measurement, comparison |
| Presentation | Guided cinematic demonstrations | Timeline, annotations, narration |

## 4. Core user journeys
### Journey A — Optical experiment
Create project → add source, lens, aperture and sensor → connect/position components → set wavelength and sampling → validate layout → run CPU simulation → inspect rays/field/intensity → save experiment → compare variants.

### Journey B — CGH creation
Import or create a virtual object → choose reconstruction geometry → select CGH algorithm → configure wavelength, pixel pitch, propagation distance and resolution → generate phase/amplitude map → reconstruct numerically → inspect error metrics → save/export.

### Journey C — Research comparison
Choose experiment template → define parameter sweep → run validated solver → capture metrics → compare against analytical reference or previous run → export data and report.

### Journey D — Immersive demonstration
Open lab → load saved experiment → switch to cinematic view → show beams, wavefronts and hologram reconstruction → play spatial sound and optional narration → switch back to scientific view without changing source results.

## 5. Release strategy
**V1:** desktop/lab shell, project persistence, geometric optics, CPU scalar wave optics, scientific visualizations, basic CGH, experiment templates, validation suite, audio foundation.  
**V1.5:** GPU acceleration, expanded CGH workflows, device designer quality-of-life, profiling and export improvements.  
**V2+:** light-field experiments, volumetric visualization research, polarization/vector solvers, multi-plane CGH, advanced phase retrieval and collaboration.

## 6. Out of scope for initial release
- Physical hologram hardware construction
- Claims of full Maxwell-equation simulation
- Universal support for all optical materials and nonlinear phenomena
- Guaranteed real-world device performance
- Cloud account requirements or paid API dependencies
- Multiplayer collaboration before core data integrity is stable

## 7. Quality attributes
- Correctness and traceability
- Reproducible simulations
- Responsive interaction
- Clear scientific units and visual scales
- Accessibility and readable UI
- Stable project save/load
- Asset and audio licensing compliance
- Modular extensibility
