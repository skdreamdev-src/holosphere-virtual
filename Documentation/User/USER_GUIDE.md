# HOLOSPHERE VIRTUAL — User guide

HOLOSPHERE VIRTUAL is a virtual optics laboratory: you arrange simulated optical components, run geometric-optics and scalar wave-optics simulations, generate computer-generated holograms, and present the results in a 3D research lab. Everything is simulated; nothing here describes physical hardware.

New to the program? Watch the 3-minute video guide first: `Documentation/Media/Video/HOLOSPHERE_Video_Guide.mp4` (narrated, with captions).

## 1. Installing and starting
**Install:** unpack the download and double-click `Install HOLOSPHERE VIRTUAL.cmd`.
- It installs the program for your Windows user, so you need no administrator rights.
- It adds shortcuts on the Desktop and in the Start menu: the program, the video guide, the beginner's guide, and an uninstaller.
- It also installs the Microsoft Visual C++ runtime if it is missing; Windows asks for permission first.

**Uninstall:** use Start menu › HOLOSPHERE VIRTUAL › Uninstall, or Settings › Apps. Your projects are kept.

**Help:** the first start shows a welcome panel with the video guide, the illustrated guide, a one-click first experiment and the dinosaur hologram. **Help (F1)**, at the top right, opens the same panel at any time.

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
  - Formats: Wavefront `.obj` in **metres** with +Z up; **glTF 2.0** (`.glb`, or `.gltf` with its `.bin` buffer files next to it); **binary FBX** (`.fbx`, FBX 2011 or newer). glTF and FBX are converted from their own units and axes, so export them with your tool's defaults.
  - Model the part with its origin at the base of the mount, +X along the optical axis and +Z up. At most 64 MB (a `.gltf` and its buffer files together), 500 000 triangles and 2 m across.
  - Materials, textures, animation and skinning in the file are ignored; the model uses the instrument finish.
  - Not accepted: ASCII FBX, FBX older than 2011, glTF with Draco or meshopt mesh compression or with sparse accessors. Export again without these options, or as `.obj`.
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
Choose a **picture** (*Wild world (dinosaurs)*, the default: sauropod, T. rex, triceratops, pterosaurs and a volcano; *T. rex*; *Wild animals (savanna)*: elephant, giraffe, acacia tree) or a test **pattern** (HOLO letters, point grid, ring, checkerboard), the geometry, the algorithm and iterations, then **Generate hologram**. The phase map (cyclic colour map), the numerical reconstruction and the convergence curve appear with metrics. **Export phase map (PNG)** writes grayscale phase maps (black = 0, white = 2π) and reconstructions to `Documents/HOLOSPHERE VIRTUAL/Exports`. Numerical reconstruction quality does not prove physical correctness. The latest hologram is also shown in the laboratory, inside the glass sphere of the central chamber. In the **cinematic view** (key C), a picture hologram appears as glowing **3D models** turning slowly in the sphere:
- *Wild world*: dinosaurs (T. rex, sauropod, triceratops, stegosaurus, a flying pterosaur), an elephant, a giraffe, palms, ferns, an acacia and a smoking volcano on a floating island.
- *T. rex*: one large dinosaur.
- *Savanna*: the animals and plants without the dinosaurs.

The 3D view is an illustration of the picture, not computed light, and the data stay the same. **View in 3D (laboratory)** in the studio, or **Help › Show me the 3D dinosaur world**, takes you there directly. The pictures are original vector artwork drawn by the program at the hologram's resolution.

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

**Narration for the guided demonstration.** The demonstration has 8 steps and always shows captions.
- **Bundled voice.** The steps are spoken by a synthetic English voice. It was generated offline with the Piper text-to-speech engine from a voice model trained on public-domain (CC0) recordings; it is not a recording of a person reading these lines.
  - **Settings → Bundled narration voice** turns it off.
  - The voice plays on the voice volume and lowers the music.
- **Your own recordings.** Put them in `Documents/HOLOSPHERE VIRTUAL/Narration` as `tour_step_1.wav` … `tour_step_8.wav`: 16-bit PCM, mono or stereo, 8–192 kHz, at most 50 MB each.
  - A recording of your own always replaces the bundled voice for its step.
  - Each step waits until its recording ends, for up to two minutes.
  - A file that cannot be played is reported in the log.
  - You are responsible for the rights to any recording you add.
- The caption texts are listed in `Documentation/User/NARRATION_SCRIPT.md`.

**Virtual reality (OpenXR headset).**
- **Setup:** connect the headset and start its OpenXR runtime (for example SteamVR or Meta Quest Link) *before* starting HOLOSPHERE VIRTUAL.
- **Start:** **Settings → Virtual reality → Enter VR**. If nothing can be used, the panel says why (no runtime, or no headset connected), and nothing changes. You can also start with `-vr` on the command line.
- **What you see:** the headset shows the same laboratory and project; the window mirrors it.
- **Controls:**

| Controller | Action |
|---|---|
| Right trigger | select a bench component or a station (point with the beam) |
| Right stick click | teleport to the floor point under the beam |
| Right stick left / right | snap turn (angle from Settings) |
| Right stick up / down | move the selected component along the bench |
| Left stick | walk (when locomotion is set to smooth) |
| A or X | scientific / cinematic view |
| Menu | guided demonstration |
| B or Y | stop the demonstration |

- **Station panels:** the full panels with their controls are screen panels on the desktop; in VR each station's 3D screen shows its results, and captions appear in front of you.
- **Leaving VR:** **Settings → Back to desktop**, or press F2.
- **Not yet verified:** VR has been tested without a headset only; see the limitations register.

## 8. Settings
Bottom panel → **Settings**: UI scale, high contrast, colour map (viridis, cividis for colour-vision deficiency, inferno, grayscale), reduced motion, low effects, captions, bundled narration voice, master mute and six volume sliders, locomotion (smooth/teleport), snap turning, walking speed, mouse sensitivity, invert Y, field of view, layout snap, and virtual reality (enter / leave).

## 9. Files
| What | Where |
|---|---|
| Projects | `Documents/HOLOSPHERE VIRTUAL/Projects/*.holo.json` (+ `.bak` of the previous save) |
| Autosaves | `%LOCALAPPDATA%/HoloSphereVirtual/Saved/HoloSphere/Autosave` (every 2 minutes while there are unsaved changes; open them from **Open…**) |
| Reports / exports | `Documents/HOLOSPHERE VIRTUAL/Reports`, `…/Exports` |
| Licence notices | `ThirdPartyNotices.md` |
