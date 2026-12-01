# HOLOSPHERE VIRTUAL — User guide

HOLOSPHERE VIRTUAL is a virtual optics laboratory: you arrange simulated optical components, run geometric-optics and scalar wave-optics simulations, generate computer-generated holograms, and present the results in a 3D research lab. Everything is simulated; nothing here describes physical hardware.

## 1. Starting
Run `HoloSphereVirtual.exe`. The application opens on the **desktop** view. Press **F2** (or the *Enter Laboratory* button) to walk through the **laboratory**; press **F2** or **Tab** there to return. Both views show the same project and the same results.

## 2. Your first experiment (about two minutes)
1. Top bar → **Templates…** → *Double-Slit Interference* → **Create**. A source, a double slit and a screen appear in the **Optical Layout**.
2. Right panel → **Simulation**: the solver is *Wave propagation*, method *Fresnel single-FFT*, 1024 samples, 5 µm pitch. Press **Check** to see the sampling analysis, then **Run (F5)**.
3. The **Results** tab shows the intensity image (colour bar and units below it), a profile plot with the analytical Fraunhofer curve (dashed) and the metrics. The validation line says whether the run agrees with its reference.
4. **History** (bottom) lists the run with its seed, hashes and validation state. **Export report** writes `report.md`, `metrics.csv` and `records.json` to `Documents/HOLOSPHERE VIRTUAL/Reports`.
5. **Save As…** stores the project as `<name>.holo.json` in `Documents/HOLOSPHERE VIRTUAL/Projects`.

## 3. Building a layout
- **Component Library** (left): click a component to add it after the last one, on the source's optical axis.
- **Optical Layout**: click to select, drag to move (snapped to the layout snap step), mouse wheel to zoom, right-drag to pan. Keys: arrows nudge (Shift ×10), **R** rotates 90°, **Delete** removes, **Tab** cycles the selection, **F** fits the view, **Esc** clears the selection.
- **Inspector** (right): edit any parameter with or without a unit (`532 nm`, `0.25 mm`, `90 deg`). Invalid values are rejected with the reason shown under the field; nothing is clamped silently.
- **Auto-connect** links components in order along the beam; **Align to source axis** puts every component on the optical axis (the wave solver models coaxial systems).
- **Undo / Redo** (Ctrl+Z / Ctrl+Y) cover all design edits. Recorded experiments are never changed by undo.
- **Custom 3D model** (bottom of the Inspector): replace the laboratory look of the selected component with your own model.
  - Format: Wavefront `.obj` in **metres**, origin at the base of the mount, +X along the optical axis, +Z up. At most 64 MB, 500 000 triangles and 2 m across. Materials and textures in the file are ignored; the model uses the instrument finish.
  - Licence: choose *My own work*, *CC0-1.0* or *CC-BY-4.0*, name the creator, and for models you did not make give the web page where you checked the licence. CC BY also needs the attribution text. Models under NonCommercial or NoDerivatives licences, or with terms you cannot verify, are refused, and nothing changes.
  - The licence, creator, source and a SHA-256 fingerprint of the file are saved in the project and appear in reports.
  - The model is only a visual. The solvers keep using the component's catalogue model, so results do not change.
  - **Remove custom model** shows the catalogue model again. Undo works as for any edit. The model file stays where it is. If you open the project where the file is missing, the Inspector says so and the laboratory shows the catalogue model.

## 4. Solvers
| Solver | Use it for | Notes |
|---|---|---|
| Ray trace | lenses, mirrors, splitters, gratings, apertures | non-sequential; reports energy accounting and best focus |
| Wave propagation | diffraction, interference, Gaussian beams | scalar; choose a method or *Auto*; sampling warnings are shown before and after the run |
| CGH | phase-only holograms (Hologram Studio) | Fourier or Fresnel geometry, Gerchberg–Saxton |
| Focal stack / Light field / Multi-plane CGH | research demonstrations | always labelled with their scope |

The **Assumptions** tab lists the active solver's assumptions and limitations. The **Diagnostics** tab shows, live, whether the next run is ready and why not.

**Compute**: *CPU float64 reference* is the default. *GPU float32* (angular spectrum only) is validated against the CPU reference by automated tests; on integrated GPUs it may be slower.

## 5. Hologram Studio
Choose a target (HOLO letters, point grid, ring, checkerboard), the geometry, the algorithm and iterations, then **Generate hologram**. The phase map (cyclic colour map), the numerical reconstruction and the convergence curve appear with metrics. **Export phase map (PNG)** writes grayscale phase maps (black = 0, white = 2π) and reconstructions to `Documents/HOLOSPHERE VIRTUAL/Exports`. Numerical reconstruction quality does not prove physical correctness.

## 6. Research
Enter a sweep parameter such as `sensor.intensity/position_x_m` or `Slit/width_m` (component type or label, then parameter) or a run setting (`cgh/iterations`, `wave/pitch_m`), comma-separated values in SI units, and **Run sweep**. Each point is stored as its own experiment; the curves of every metric against the parameter are plotted. **Use template sweep** fills in the template's sweep. Compare any two runs in **History** with **A** and **B**.

## 7. The laboratory
| Key | Action |
|---|---|
| W A S D, mouse | move and look (smooth locomotion) |
| Space | teleport to the floor point you are looking at |
| Z / X | snap turn |
| E | open the station you look at, or select a bench component |
| [ / ] | move the selected bench component along the bench |
| C | scientific / cinematic view |
| P | guided demonstration (captions; the music is lowered) |
| H | help |
| F2 or Tab | back to the desktop |

Stations: arrival, optical bench (your layout at true scale), central chamber (latest reconstruction inside a decorative glass sphere; cinematic slices are illustrative), wave-optics station, CGH studio, analysis, archive and presentation theatre.

**Narration for the guided demonstration (optional).** The demonstration has 8 steps and always shows captions. HOLOSPHERE VIRTUAL ships no recorded voice. To add one, put your own recordings in `Documents/HOLOSPHERE VIRTUAL/Narration` as `tour_step_1.wav` … `tour_step_8.wav` (16-bit PCM, mono or stereo, 8–192 kHz, at most 50 MB each). Each step plays its file on the voice volume, lowers the music, and waits until the recording ends (up to two minutes). Steps without a file just show their caption. A file that cannot be played is reported in the log. You are responsible for the rights to any recording you add. The caption texts are listed in `Documentation/User/NARRATION_SCRIPT.md`.

## 8. Settings
Bottom panel → **Settings**: UI scale, high contrast, colour map (viridis, cividis for colour-vision deficiency, inferno, grayscale), reduced motion, low effects, captions, master mute and six volume sliders, locomotion (smooth/teleport), snap turning, walking speed, mouse sensitivity, invert Y, field of view and layout snap.

## 9. Files
| What | Where |
|---|---|
| Projects | `Documents/HOLOSPHERE VIRTUAL/Projects/*.holo.json` (+ `.bak` of the previous save) |
| Autosaves | `%LOCALAPPDATA%/HoloSphereVirtual/Saved/HoloSphere/Autosave` (every 2 minutes while there are unsaved changes; open them from **Open…**) |
| Reports / exports | `Documents/HOLOSPHERE VIRTUAL/Reports`, `…/Exports` |
| Licence notices | `ThirdPartyNotices.md` |
