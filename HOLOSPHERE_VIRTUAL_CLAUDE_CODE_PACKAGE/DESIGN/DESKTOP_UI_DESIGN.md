# Desktop Application UI Specification

## Main layout
- Top: project title, save status, mode switch, undo/redo, run controls.
- Left: project explorer and component library.
- Center: optical layout / hologram viewport.
- Right: parameter inspector and validation diagnostics.
- Bottom: timeline/run history, console and plot tabs.

## Panels
Project Explorer, Component Library, Device Hierarchy, Parameter Inspector, Simulation Controls, Scientific Viewport, Hologram Editor, Graph/Plot Panel, Experiment History, Diagnostics, Asset Browser, Audio Settings.

## Interaction rules
- One canonical selected object.
- Parameter changes are validated before commit.
- Units are visible and editable with safe conversions.
- Invalid values show a clear reason and do not silently clamp unless the UI states the behavior.
- Long-running jobs show progress, cancel and diagnostic status.
- Undo/redo must include meaningful edits and not corrupt simulation snapshots.

## Accessibility
Keyboard navigation, scalable UI, high-contrast mode, colorblind-aware plots, captions for narration, reduced motion and adjustable sound mix.
