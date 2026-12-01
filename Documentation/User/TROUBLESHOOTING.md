# HOLOSPHERE VIRTUAL — Troubleshooting

| Symptom | Cause | What to do |
|---|---|---|
| **Run** is disabled or nothing happens | Another run is active, or the layout is not valid for the chosen solver | Watch the progress in the top bar; press **Cancel** (Esc) if needed. Open **Diagnostics**: every blocking problem is listed with its remedy. |
| `layout.no_source` / `layout.no_detector` | The layout lacks an enabled source or, for wave runs, a sensor/observation plane at the end | Add them from the Component Library. |
| `layout.not_coaxial`, `layout.backwards` | Wave solver: components must lie on the source axis, in increasing distance | **Align to source axis**; move components so positions increase along the beam; or use the ray solver. |
| `layout.unsupported_in_domain` | e.g. a mirror in a wave run, a double slit in a ray run | Disable the component or choose the other solver. |
| `wave.sampling.aliasing` / `wraparound` warnings | The grid cannot represent the propagation (too coarse, too short or too long distance) | Follow the numbers in the message: more samples, another pitch, 2× padding, band-limited ASM, or the single-FFT Fresnel method for long distances. Results are still produced and the warnings are recorded with the run. |
| `wave.no_valid_method` with *Auto* | No method is valid for that distance and grid | Change the grid as suggested, or pick a method explicitly and accept the recorded warnings. |
| `wave.gpu.unavailable` | GPU compute was selected but no GPU backend is available (remote desktop without GPU, null RHI) | Select **Compute: CPU float64 reference**. |
| `wave.gpu.method` / `padding` / `grid` | The GPU backend supports unpadded angular spectrum on square power-of-two grids up to 2048 | Use the CPU reference or adjust the method/grid. |
| A parameter edit is refused | Value outside its documented range, wrong unit, or a rule (e.g. transmission + reflection > 1) | The reason appears under the field; the previous value is kept. |
| A project does not open | Not a HOLOSPHERE file, unknown major schema version, invalid values or unsafe sidecar paths | The **Console** lists every problem. Files from a newer minor version open read-only: use **Save As**. |
| "read-only" in the title | The file was written by a newer version | **Save As** creates an editable copy in the current format. |
| Lost work after a crash | — | **Open…** lists autosaves (`*.autosave.holo.json`); open one and **Save As**. |
| The laboratory is slow | Integrated GPU | Settings → **Low effects** (disables cinematic slices and glow, slower screen refresh). The desktop view stops 3D rendering while it is open. |
| Motion discomfort in the lab | — | Settings → teleport locomotion, snap turning, reduced motion, lower walking speed or a wider field of view. |
| No sound | Master mute or zero volumes | Settings → Audio. All sounds have captions; nothing requires audio. |
| Text too small / low contrast | — | Settings → UI scale, high-contrast mode. |
| **Attach model** is refused with `asset.license` / `asset.attribution` / `asset.creator` / `asset.source_url` | The licence is not accepted (NonCommercial, NoDerivatives, unknown) or required provenance is missing | Use your own work, CC0-1.0 or CC-BY-4.0; fill in the creator, the page where you checked the licence and, for CC BY, the attribution text. |
| `model.format`, `model.too_large`, `mesh.obj.*` (e.g. `mesh.obj.too_many_triangles`, `mesh.obj.too_big`) | Not an `.obj` file, a malformed line (the message gives the line number), or the model exceeds 500 000 triangles / 2 m | Export as Wavefront OBJ in metres, triangulate or decimate, check the scale. FBX/glTF models go through the editor pipeline (`Tools/Unreal/import_content.py`). |
| The Inspector says the model file is not available; the bench shows the catalogue model | The `.obj` was moved, deleted or changed so it no longer validates (e.g. the project was opened on another computer) | Put the file back at the path shown, or **Remove custom model** and attach it again. |
| A narration recording does not play | Not 16-bit PCM WAV, larger than 50 MB, wrong name, voice volume or master mute at zero | Convert to 16-bit PCM WAV; name the files `tour_step_1.wav` … `tour_step_8.wav` in `Documents/HOLOSPHERE VIRTUAL/Narration`; check Settings → Audio. The log gives the reason. |

## Developer checks
- Standalone science tests: `powershell -ExecutionPolicy Bypass -File Tools/Build/run_standalone_tests.ps1`
- Build + all automation tests: `powershell -ExecutionPolicy Bypass -File Tools/Build/build_and_test.ps1`
- GPU comparison (needs a GPU): `… build_and_test.ps1 -RenderOffscreen -Filter HoloSphere.GPU`
- Content import: `Tools/Unreal/import_content.py` (commandlet) then `Tools/Unreal/finalize_meshes.py` (full editor, `-ExecutePythonScript`).
- Packaging: `Tools/Build/package.ps1 -Config Shipping`. RunUAT fails on paths containing parentheses; the script builds through the junction `C:\HoloBuild`.
- Package dependency audit (what a clean Windows machine needs): `Tools/Build/audit_package.ps1 -Config Shipping` → `Saved/Packages/Shipping/dependency_audit.txt`.
