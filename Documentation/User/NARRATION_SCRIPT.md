# Guided demonstration — narration script

The captions below are always shown.

**Bundled voice**
- The application speaks them with a bundled synthetic voice (`Art/Audio/Voice/tour_step_<n>.wav`, 48 kHz mono, −20 LUFS).
- It was generated offline by `Tools/Audio/synthesize_narration.py` with Piper and the `en_US-mike-medium` voice model, which was trained on CC0 recordings. It is not a recording of a person reading these lines.
- Licence evidence and checksums are in `Art/Audio/Voice/voice_provenance.json`.
- The only spoken-text changes are for pronunciation: "HOLOSPHERE" → "Holosphere", "CGH" → "C G H", "F2" → "F 2".
- Settings → **Bundled narration voice** turns it off.

**Your own recordings**
- Record these lines and save them as `Documents/HOLOSPHERE VIRTUAL/Narration/tour_step_<n>.wav`: 16-bit PCM WAV, mono or stereo, 8–192 kHz, at most 50 MB per file.
- A recording of your own replaces the bundled voice for its step.
- A step lasts at least its default length and waits for its recording to finish, for up to two minutes.
- Only use recordings you have the rights to: your own voice, or a voice or text-to-speech output whose licence allows this use. If you redistribute a project with recordings, keep a note of that licence with it.

Source of truth: `Tour` in `Plugins/HoloSphere/Source/HoloLaboratory/Private/HoloLabGameFramework.cpp`.

| File | Station | Default length | Caption |
|---|---|---|---|
| `tour_step_1.wav` | Arrival | 7 s | Welcome to the HOLOSPHERE research laboratory. Everything here is a simulation; no physical device is modelled. |
| `tour_step_2.wav` | Optical bench | 8 s | The optical bench shows the open project's components at true scale. Edits here and on the desktop are the same edits. |
| `tour_step_3.wav` | Central chamber (cinematic view) | 9 s | The central chamber displays the latest result. In cinematic view the stacked slices are illustrative only; the data are unchanged. |
| `tour_step_4.wav` | Wave-optics station | 8 s | The wave-optics station shows field images, profiles, metrics and whether the run agrees with its analytical reference. |
| `tour_step_5.wav` | CGH studio | 8 s | The CGH studio computes phase-only holograms and reconstructs them numerically. Numerical quality does not prove physical correctness. |
| `tour_step_6.wav` | Analysis | 7 s | The analysis station runs parameter sweeps; every point is recorded as its own reproducible experiment. |
| `tour_step_7.wav` | Archive | 7 s | The archive keeps every run with its settings, seeds, hashes and validation state, and exports reports. |
| `tour_step_8.wav` | Presentation theatre | 6 s | Demonstration complete. The scientific view is restored. Press P to replay, or F2 to return to the desktop. |
