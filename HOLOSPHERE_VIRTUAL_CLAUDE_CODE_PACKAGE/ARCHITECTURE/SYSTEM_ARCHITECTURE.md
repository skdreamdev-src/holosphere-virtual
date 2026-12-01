# System Architecture

## Layer model
1. **Experience layer:** desktop UI, virtual lab, engineering workbench, studio, presentation mode.
2. **Application services:** project lifecycle, experiment orchestration, component registry, asset registry, import/export, undo/redo.
3. **Domain model:** optical components, materials, sources, sensors, fields, simulation settings and experiment records.
4. **Scientific compute:** geometric optics, scalar wave optics, CGH algorithms, numerical utilities and CPU reference solvers.
5. **Acceleration:** GPU compute kernels and asynchronous dispatch, introduced only after CPU validation.
6. **Visualization:** scientific plots, ray overlays, phase/intensity textures, wavefronts, cinematic materials and VFX.
7. **Platform integration:** UE5 runtime/editor, file system, input, audio, automation and packaging.

## Dependency direction
UI → application services → domain model / solver interfaces.  
Visualization reads immutable result snapshots.  
Solvers must not depend on Actors, Widgets, Materials or Niagara.  
GPU backends implement the same solver contracts as CPU backends.

## Service boundaries
- `UHoloProjectSubsystem`: open/create/save project; migration and autosave.
- `UHoloExperimentSubsystem`: create, validate, queue, execute and record experiments.
- `UHoloComponentRegistry`: component type metadata and factories.
- `UHoloAssetRegistry`: asset provenance and availability.
- `UHoloAudioSubsystem`: audio settings, zones, cues and accessibility.
- `IHoloSolver`: common solver interface.
- `IHoloResultProvider`: immutable result access for visualization.

## Execution model
Long-running compute must not block the game thread. Use worker tasks for CPU calculations and asynchronous GPU work. Define cancellation, progress, failure and completion states. Transfer only required display buffers to render resources.

## Data ownership
- Domain objects own configuration, not render resources.
- Solver input is immutable during a run.
- Results are versioned snapshots.
- GPU resources have explicit lifetime and synchronization.
- UI widgets never own canonical experiment data.
