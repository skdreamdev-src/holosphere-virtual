# HOLOSPHERE VIRTUAL: original sound set and mix plan

| | |
|---|---|
| Set version | 1.0.0 (generator `Tools/Audio/synthesize_audio.py`) |
| Assets | 32 WAV files: 8 ambience loops, 12 equipment cues (11 one-shots + 1 loop), 10 UI cues, 2 music loops |
| Location | `Art/Audio/<Category>/<ID>.wav` with a `<ID>.json` manifest beside each file; `Art/Audio/audio_manifest.json`, `Art/Audio/loudness_report.json` |
| Format | 48 kHz, 16-bit PCM, TPDF-dithered. Mono except music (stereo) |
| Licence | `Project-Original`. The sounds are procedurally synthesised by project code. They contain no recorded, downloaded, marketplace or AI-service audio and no voice. The narration voice is a separate set (`Art/Audio/Voice`, synthetic, see Voice below) |
| Regenerate | `python Tools/Audio/synthesize_audio.py` from the repository root (see `Tools/Audio/README.md`) |
| Status | Generated and verified offline (all gates pass). **Not yet imported into Unreal Engine** and not yet tested in Desktop or Lab mode. That integration belongs to the M02 audio foundation and M11 audio polish |

Governing requirements: `PROJECT_RULES.md` #8 (polished, safe-loudness audio with volume controls and captions), `AUDIO/*.md` (calm research atmosphere, licensing, music must not mask alerts, spatial zones, no audio-only information), `IMPLEMENTATION/ACCEPTANCE_CRITERIA.md` (separate mix controls, captions, no sudden peaks or intrusive loops, smooth zone transitions) and `DESIGN/VISUAL_DIRECTION.md` (premium, calm and precise, with cyan/amber status grammar).

## 1. Provenance and licensing

- Every file is rendered by `Tools/Audio/synthesize_audio.py` using additive tones, spectrally shaped noise and a synthetic decaying-noise reverb. No sample from any external source is used.
- The output is deterministic. Each cue uses seed = the first 4 bytes of SHA-256(cue ID), and dither uses the seed XOR `0x5EED5EED`. Re-running with the same Python, NumPy and SciPy versions produces byte-identical WAV, JSON and Markdown files. The script's SHA-256 (with LF line endings) and the library versions are recorded in every manifest.
- Melodic material is limited to generic intervals and triad arpeggios in D major (cyan cues), a descending minor third (amber cues) and tritone dyads (error cues). The cues were not modelled on any product's system sounds, any broadcast or brand jingle, or any game or film score.
- Each manifest follows `DATA/audio_manifest_template.json` (category, creator *"HOLOSPHERE VIRTUAL project (procedural synthesis)"*, `license_id` `Project-Original`, empty `source_url` and `attribution_text`, `date_verified_utc`, looping, loudness notes, caption, `local_file`). Extra fields: `duration_s`, channels, sample rate, bit depth, seed, measurements, gate result, intended mix, WAV SHA-256 and generator provenance.
- `date_verified_utc` is a fixed constant in the script (`PROVENANCE_DATE_UTC`), so regeneration stays idempotent. Update it deliberately when the licence status is re-verified.
- Voice: the guided demonstration ships a **bundled synthetic voice** (`Art/Audio/Voice/tour_step_<n>.wav`, 8 lines, 48 kHz mono, -20 LUFS, generated offline with Piper and the CC0-trained `en_US-mike-medium` voice; not a recording of a person; evidence in `voice_provenance.json`; ADR-018). User recordings in `Documents/HOLOSPHERE VIRTUAL/Narration/tour_step_<n>.wav` (16-bit PCM) take precedence; Settings → Bundled narration voice turns the voice off. Both play on the voice bus with the narration duck.

## 2. Sonic grammar (mirrors the visual status colours)

| Meaning | Visual token | Sound |
|---|---|---|
| Info / success / ready | Cyan `#48D8E8`, teal | "Glass" timbre (partials 1, 2, 3, 4.07 with faster decay for higher partials), D-major notes, rising or resolving motion, 3-6 ms raised-cosine attacks |
| Attention / warning | Amber `#FFB454` | "Warm" timbre (six rounded harmonics), descending minor third C5 → A4, slightly slower 8-10 ms attack, low-passed at 4 kHz |
| Error / failure | Warning red `#E56A6F` | Two-partial tritone dyads in a lower register, as a double pulse (UI) or stepping down and sagging (equipment). Low-passed at 3-3.2 kHz: clearly distinct from the other cues but never harsh |
| Neutral activity | Instrument grey | Filtered-noise motion (servo, scan sweep, swishes), very soft ticks |

Spectral slotting keeps alerts audible over the beds. The music pads sit under an evolving low-pass of about 0.5-2.4 kHz, and music notes use slow or felt-soft attacks, so they cannot be mistaken for UI chimes. UI fundamentals sit at 0.6-2.4 kHz with brighter partials. Ambience contains no UI-like tonal events: the computer-idle "drive" textures are noise grains, and the CGH studio grains are Hann-windowed with no attack.

## 3. Loudness standard and gates

Measurement follows ITU-R BS.1770-4 K-weighting at 48 kHz, with channel weight 1.0 for mono, L and R:
- **Integrated:** gated, using 400 ms blocks with 75 % overlap, an absolute gate at -70 LUFS and a relative gate at -10 LU.
- **Momentary and short-term:** 400 ms and 3 s windows as in EBU Tech 3341, 10 ms hop, maximum reported.
- **True peak:** 4× polyphase oversampling. Loops are measured with circular padding so the loop seam is included.
- **Meter self-test:** runs before every generation; generation is refused if it fails. It covers EBU Tech 3341 cases 1, 2, 3, 4 and 9, a mono reference, an fs/4 inter-sample-peak sine, a broken-loop detector test and a 50 Hz drone detector test.

| Category | Gate measure | Target | Per-cue hierarchy |
|---|---|---|---|
| Ambience | Integrated | **-34 LUFS** | all beds at -34; relative balance is set by the default volumes in §5 |
| Equipment one-shots | Short-term max | **-26 LUFS** | alerts -25; shutdown, scan and export -27; sensor capture -28; servo -29; progress tick -38 (very soft) |
| Equipment loop (laser idle) | Integrated | **-36 LUFS** | very subtle |
| UI | Short-term max | **-28 LUFS** | toggle on -30, toggle off -31, mode switch -29, hover -38 (very subtle) |
| Music | Integrated | **-30 LUFS** | both themes |

These gates apply to every file. The script exits non-zero if any fails:

| Gate | Limit |
|---|---|
| Loudness | within ±0.5 LU of the per-cue target, measured on the written 16-bit file |
| Per-cue target | must lie inside its category window (Ambience -38 to -30, Equipment -40 to -22, UI -40 to -24, Music -34 to -26) |
| True peak | ≤ **-3.0 dBTP** |
| Clipping | no full-scale samples |
| DC offset | ≤ -80 dBFS |
| Energy above 18 kHz | ≤ -40 dB relative to the total (catches aliasing and buzz) |
| Format | 48 kHz / 16-bit / expected channel count |
| Duration | ambience loops 20-40 s, equipment loop 8-40 s, music 60-120 s, UI one-shots ≤ 1.5 s, equipment one-shots ≤ 5 s |
| One-shots | start and end at digital silence (≤ 1 LSB); natural tail ≤ -40 dB re peak where the final 40 ms fade begins, so no chopped rings |
| Loops | see the loop-seam checks below |
| Ambience | no mains drone: mean power within ±1 Hz of 50, 60, 100 or 120 Hz ≤ 10 dB above the 5-15 Hz neighbourhood |
| Whole set | ≤ 60 MB total |

Every loop is built to be exactly periodic. Noise is generated in the frequency domain, tonal partials are quantised to whole cycles per loop, modulators complete whole cycles, events wrap around the end, and reverb is circular convolution. No crossfade is needed. The seam is then verified by three checks:
1. The sample jump across end → start must be ≤ the 99.9th percentile of all sample-to-sample steps.
2. The high-frequency "click" energy in a 5 ms window centred on the seam must be ≤ 3 dB above the 99th percentile of all windows.
3. The log-spectral distance across the seam must be ≤ 1.25 × the maximum found at 128 interior positions.

**How to read short-term max for short cues:** for cues shorter than 3 s, short-term max integrates the whole cue's energy over 3 s, which is what an EBU-mode meter shows while the cue plays once in silence. Short UI cues therefore have momentary (400 ms) maxima about 9 LU above their short-term figure, around -19 LUFS. The momentary figures are listed in the table and are what the UI bus default (0.70) compensates for. Mono files are measured as one channel, so they read about 3 LU lower than the same signal on two channels. The engine plays mono cues to both speakers.

### Cue table (generated)

<!-- BEGIN GENERATED: CUE_TABLE -->
| ID | Category | Duration (s) | Ch | Loop | Gate measure | Target (LUFS) | Measured (LUFS) | Integrated (LUFS) | Momentary max (LUFS) | True peak (dBTP) | Caption |
|---|---|---:|---:|---|---|---:|---:|---:|---:|---:|---|
| `HV_AUD_AMB_RoomTone` | Ambience | 30.00 | 1 | yes | Integrated | -34.0 | -34.00 | -34.0 | -33.1 | -20.3 | [Quiet laboratory room tone] |
| `HV_AUD_AMB_HVAC` | Ambience | 32.00 | 1 | yes | Integrated | -34.0 | -34.00 | -34.0 | -32.6 | -19.2 | [Ventilation airflow] |
| `HV_AUD_AMB_EquipmentHum` | Ambience | 24.00 | 1 | yes | Integrated | -34.0 | -34.00 | -34.0 | -29.6 | -20.1 | [Distant equipment hum] |
| `HV_AUD_AMB_ComputerIdle` | Ambience | 20.00 | 1 | yes | Integrated | -34.0 | -34.00 | -34.0 | -33.4 | -21.5 | [Computer fans idling] |
| `HV_AUD_AMB_ZoneChamber` | Ambience | 32.00 | 1 | yes | Integrated | -34.0 | -34.00 | -34.0 | -32.1 | -19.8 | [Airy chamber ambience] |
| `HV_AUD_AMB_ZoneOpticalBench` | Ambience | 24.00 | 1 | yes | Integrated | -34.0 | -34.00 | -34.0 | -33.4 | -20.4 | [Quiet optical bench ambience] |
| `HV_AUD_AMB_ZoneCGHStudio` | Ambience | 24.00 | 1 | yes | Integrated | -34.0 | -34.00 | -34.0 | -33.3 | -21.3 | [Computing studio ambience] |
| `HV_AUD_AMB_ZoneTheatre` | Ambience | 30.00 | 1 | yes | Integrated | -34.0 | -34.00 | -34.0 | -32.9 | -19.6 | [Warm theatre ambience] |
| `HV_AUD_EQ_PowerUp` | Equipment | 3.65 | 1 | no | Short-term max | -26.0 | -26.00 | -24.4 | -21.7 | -14.4 | [Power-up tone] Device online |
| `HV_AUD_EQ_Shutdown` | Equipment | 2.99 | 1 | no | Short-term max | -27.0 | -27.00 | -24.8 | -20.0 | -11.3 | [Power-down tone] Device offline |
| `HV_AUD_EQ_ServoMove` | Equipment | 0.95 | 1 | no | Short-term max | -29.0 | -29.00 | -22.9 | -20.8 | -10.5 | [Servo whir] Mount moving |
| `HV_AUD_EQ_OpticalScan` | Equipment | 3.06 | 1 | no | Short-term max | -27.0 | -27.00 | -25.3 | -21.9 | -12.7 | [Scanning sweep] Optical scan in progress |
| `HV_AUD_EQ_SimStart` | Equipment | 2.89 | 1 | no | Short-term max | -26.0 | -26.00 | -22.3 | -18.6 | -9.2 | [Rising chime] Simulation started |
| `HV_AUD_EQ_ProgressTick` | Equipment | 0.19 | 1 | no | Short-term max | -38.0 | -38.00 | n/a | -29.2 | -13.8 | [Soft tick] Progress |
| `HV_AUD_EQ_SimComplete` | Equipment | 4.06 | 1 | no | Short-term max | -26.0 | -26.00 | -24.0 | -19.8 | -11.8 | [Resolving chime] Simulation complete |
| `HV_AUD_EQ_ValidationWarning` | Equipment | 3.20 | 1 | no | Short-term max | -25.0 | -25.00 | -22.6 | -18.1 | -7.4 | [Warning tone] Validation warning |
| `HV_AUD_EQ_Failure` | Equipment | 3.30 | 1 | no | Short-term max | -25.0 | -25.00 | -22.0 | -18.1 | -7.6 | [Failure tone] Simulation failed |
| `HV_AUD_EQ_SensorCapture` | Equipment | 1.34 | 1 | no | Short-term max | -28.0 | -28.00 | -23.1 | -19.4 | -10.1 | [Capture chime] Sensor frame captured |
| `HV_AUD_EQ_DataExport` | Equipment | 3.00 | 1 | no | Short-term max | -27.0 | -27.00 | -23.8 | -20.5 | -9.8 | [Data chime] Export complete |
| `HV_AUD_EQ_LaserIdleLoop` | Equipment | 12.00 | 1 | yes | Integrated | -36.0 | -36.00 | -36.0 | -31.1 | -24.5 | [Faint laser hum] Source emitting |
| `HV_AUD_UI_Hover` | UI | 0.11 | 1 | no | Short-term max | -38.0 | -38.00 | n/a | -29.2 | -12.2 | [Soft tick] Focus |
| `HV_AUD_UI_Select` | UI | 0.53 | 1 | no | Short-term max | -28.0 | -28.00 | -21.9 | -19.2 | -4.7 | [Confirm tone] Selected |
| `HV_AUD_UI_ToggleOn` | UI | 0.52 | 1 | no | Short-term max | -30.0 | -30.00 | -23.4 | -21.2 | -8.8 | [Rising tick] On |
| `HV_AUD_UI_ToggleOff` | UI | 0.47 | 1 | no | Short-term max | -31.0 | -31.00 | -22.2 | -22.2 | -8.3 | [Falling tick] Off |
| `HV_AUD_UI_ModeSwitch` | UI | 1.07 | 1 | no | Short-term max | -29.0 | -29.00 | -22.2 | -20.3 | -8.2 | [Swish] Mode changed |
| `HV_AUD_UI_Error` | UI | 0.74 | 1 | no | Short-term max | -28.0 | -28.00 | -21.6 | -19.3 | -6.0 | [Error tone] Error |
| `HV_AUD_UI_Warning` | UI | 1.17 | 1 | no | Short-term max | -28.0 | -28.00 | -23.1 | -19.4 | -8.2 | [Warning tone] Warning |
| `HV_AUD_UI_Success` | UI | 1.08 | 1 | no | Short-term max | -28.0 | -28.00 | -21.9 | -19.4 | -9.2 | [Success chime] Success |
| `HV_AUD_UI_Notification` | UI | 1.26 | 1 | no | Short-term max | -28.0 | -28.00 | -22.9 | -19.4 | -8.9 | [Notification chime] Notification |
| `HV_AUD_UI_TaskComplete` | UI | 1.31 | 1 | no | Short-term max | -28.0 | -28.00 | -22.6 | -19.5 | -9.4 | [Completion chime] Task complete |
| `HV_AUD_MUS_ResearchThemeA` | Music | 64.00 | 2 | yes | Integrated | -30.0 | -30.00 | -30.0 | -27.4 | -18.5 | [Calm ambient music] |
| `HV_AUD_MUS_ResearchThemeB` | Music | 72.00 | 2 | yes | Integrated | -30.0 | -30.00 | -30.0 | -27.8 | -19.1 | [Calm ambient music] |
<!-- END GENERATED: CUE_TABLE -->

## 4. Cue descriptions

Each cue's design notes are in its manifest (`description`). In short:

- **Ambience:**
  - The room tone and HVAC are global beds.
  - The equipment hum uses a 71 Hz harmonic family. This is deliberately not mains-related, the energy is weighted to the 2nd and 3rd harmonics, and the partials beat slowly, which avoids a fatiguing 50/60 Hz drone.
  - The four zone beds give acoustic character: an airy chamber with slow D6-A7 shimmer partials in a long tail, a quiet optical bench with isolation-table air hiss, a CGH studio with compute fans and washed grains, and a warmer, more absorptive theatre.
- **Equipment:** power-up and shutdown, servo motion with an accelerate-cruise-decelerate profile, scan sweep, the simulation start / progress / complete family, amber validation warning, failure, sensor capture, data export, and a near-inaudible laser idle loop.
- **UI:** hover, select, toggle on/off, mode switch, error, warning, success, notification and task complete.
- **Music:**
  - *Theme A "Coherence":* Dmaj9 → Bm11 → Gmaj7♯11 → Asus4, 16 s per chord, 64 s loop.
  - *Theme B "Interference":* Am9 → Fmaj7♯11 → C/G → Em11, 18 s per chord, 72 s loop. Two soft note cycles at 1.5 s and 1.8 s drift in and out of phase and realign every 9 s.
  - Both use detuned additive pads under an evolving low-pass, a long stereo synthetic reverb, and no percussion.

## 5. Mix plan for the engine

### Buses (Sound Classes routed to Submixes)

Hierarchy: `SC_HV_Master` → `SC_HV_Ambience`, `SC_HV_Equipment`, `SC_HV_UI`, `SC_HV_Music`, `SC_HV_Voice`. Each class routes to a submix of the same name under the master submix.

| Bus | User slider default | Notes |
|---|---|---|
| Master | 100 % | Master mute in Audio Settings and on a global shortcut |
| Ambience | 80 % | Lab mode only by default (see Desktop vs Lab below) |
| Equipment | 90 % | |
| UI | 70 % | Compensates for the high momentary level of short cues |
| Music | **Low = 35 %** (-9 dB) | Settings offer Off (0 %), Low (35 %) and Medium (60 %, -4.4 dB), as `AUDIO/MUSIC_AND_VOICE.md` requires. A free slider is optional |
| Voice | 100 % | Bundled synthetic narration (8 lines, -20 LUFS) and any user-supplied narration files |

Each cue also has a per-asset default volume multiplier, listed in the mix table below. Expected levels at default settings, before distance attenuation:

| Layer | Approx. level |
|---|---|
| Room tone | ≈ -36 LUFS |
| Zone bed | ≈ -38 LUFS |
| Music, Low | ≈ -39 LUFS |
| Music, Medium | ≈ -34 LUFS |
| UI select | ≈ -22 LUFS momentary |
| Equipment cue near its station | ≈ -21 LUFS momentary |
| Alerts | ≈ -19 LUFS momentary |

Alerts therefore stay 15 LU or more above music at Medium, and about 20 LU above it at Low. These figures are planning numbers; they must be confirmed in engine.

### Ducking
- **`SCM_HV_NarrationDuck`** (Sound Class Mix): Music -6 dB, plus optionally Ambience -3 dB. Fade in 0.3 s, fade out 1.0 s. It is pushed while a narration line plays **or while a narration caption is on screen**. Ducking is driven by the guided demonstration (captions and any user narration file), not by an audio side-chain.
- **`SCM_HV_AlertDuck`**: Music -3 dB and Ambience -2 dB for 1.5 s whenever `HV_AUD_EQ_ValidationWarning`, `HV_AUD_EQ_Failure`, `HV_AUD_UI_Error` or `HV_AUD_UI_Warning` plays, so music never masks alarms.

### Spatialisation and attenuation (lab scale: stations about 6-10 m apart; UE units are cm)

| Preset | Used by | Shape / radii | Falloff | Other |
|---|---|---|---|---|
| `ATT_HV_Station` | equipment cues, computer idle | Sphere: inner 1.5 m (150 cm), falloff 6.5 m (650 cm), silent beyond 8 m | Natural Sound, -60 dB at max | Non-spatialised radius 0.5 m (no left/right flipping at the console). Distance low-pass 20 kHz → 6 kHz from 1.5 m to 8 m. Reverb send 0.1 → 0.4 with distance. A neighbouring station 6 m away hears roughly -20 dB; at 8 m or more it hears nothing |
| `ATT_HV_StationSubtle` | laser idle loop, progress tick (Lab) | Sphere: inner 0.75 m, falloff 3.25 m, silent beyond 4 m | Natural Sound | Only audible when standing at the device |
| `ATT_HV_StationAlert` | validation warning, failure (Lab) | Sphere: inner 3 m, falloff 12 m, silent beyond 15 m | Logarithmic | Alerts are audible lab-wide at reduced level. They are always mirrored visually, and also in 2D when the user's focus is on the alerting station's panel |
| `ATT_HV_ZoneBed` | zone beds, equipment hum | Box or sphere matching the zone footprint (about 4 m radius), non-spatialised inside the zone | Linear over 3 m beyond the boundary | Adjacent zones crossfade over about 3 m while walking, with no hard switches. Loops use *Play when silent* so they never restart audibly |
| none (2D) | room tone, HVAC, UI, music | n/a | n/a | Global beds play only in Lab mode |

Spatialisation method: panning by default, with HRTF/binaural optional when the user selects headphones (test on both speakers and headphones, per `AUDIO/SPATIAL_AUDIO_IMPLEMENTATION.md`). The beds are mono by design; their width comes from placement in the engine and from the zone reverb.

### Desktop mode vs Lab mode
- **Lab mode:** global beds, zone beds and station loops are active. Equipment cues play in 3D at their station, while UI and music play in 2D.
- **Desktop mode:** ambience is off by default. The option "Lab ambience in desktop mode" plays room tone at -12 dB. Equipment cues play in 2D at -3 dB with no world position, and UI and music are unchanged.
- **Reduced audio** (accessibility option): disables hover, progress tick and servo cues, lowers Ambience by 6 dB and turns music off. Alerts are kept, and they always carry their visual equivalents.

### Concurrency and repetition
The per-cue limits are listed in the mix table. In particular:
- Hover is limited to 1 voice with a 60 ms retrigger guard.
- The progress tick is limited to 1 voice with a 120 ms guard and optional ±1.5 % pitch variation to avoid repetition fatigue.
- Alerts use a 2 s retrigger guard.
- Only one music theme plays at a time, with a 4 s crossfade between themes.

### Mix and accessibility table (generated)

<!-- BEGIN GENERATED: MIX_TABLE -->
| ID | Bus | Default volume | Spatialisation | Attenuation preset | Concurrency | Visual equivalent |
|---|---|---:|---|---|---|---|
| `HV_AUD_AMB_RoomTone` | Ambience | 1.00 | 2D global bed (Lab mode only) | - | 1 instance | None needed (non-informational atmosphere) |
| `HV_AUD_AMB_HVAC` | Ambience | 0.55 | 2D global bed (Lab mode only) | - | 1 instance | None needed (non-informational atmosphere) |
| `HV_AUD_AMB_EquipmentHum` | Ambience | 0.45 | 3D at equipment racks | ATT_HV_ZoneBed | 1 per rack cluster | None needed (non-informational atmosphere) |
| `HV_AUD_AMB_ComputerIdle` | Ambience | 0.50 | 3D at workstations | ATT_HV_Station | 1 per workstation, max 3 audible | None needed (non-informational atmosphere) |
| `HV_AUD_AMB_ZoneChamber` | Ambience | 0.80 | 3D zone bed (enveloping inside the zone) | ATT_HV_ZoneBed | 1 instance | Zone name shown in the location HUD |
| `HV_AUD_AMB_ZoneOpticalBench` | Ambience | 0.70 | 3D zone bed (enveloping inside the zone) | ATT_HV_ZoneBed | 1 instance | Zone name shown in the location HUD |
| `HV_AUD_AMB_ZoneCGHStudio` | Ambience | 0.70 | 3D zone bed (enveloping inside the zone) | ATT_HV_ZoneBed | 1 instance | Zone name shown in the location HUD |
| `HV_AUD_AMB_ZoneTheatre` | Ambience | 0.75 | 3D zone bed (enveloping inside the zone) | ATT_HV_ZoneBed | 1 instance | Zone name shown in the location HUD |
| `HV_AUD_EQ_PowerUp` | Equipment | 0.90 | 3D at station (Lab mode); 2D at -3 dB (Desktop mode) | ATT_HV_Station | max 2, stop oldest | Device status strip animates to cyan 'Online'; diagnostics log entry |
| `HV_AUD_EQ_Shutdown` | Equipment | 0.90 | 3D at station (Lab mode); 2D at -3 dB (Desktop mode) | ATT_HV_Station | max 2, stop oldest | Status strip fades to graphite 'Offline' |
| `HV_AUD_EQ_ServoMove` | Equipment | 0.80 | 3D at station (Lab mode); 2D at -3 dB (Desktop mode) | ATT_HV_Station | max 3; retrigger >= 150 ms | Mount gizmo shows motion; position read-out updates live |
| `HV_AUD_EQ_OpticalScan` | Equipment | 0.85 | 3D at station (Lab mode); 2D at -3 dB (Desktop mode) | ATT_HV_Station | max 1 per device | Scan-line overlay sweeps the sensor/viewport; progress text |
| `HV_AUD_EQ_SimStart` | Equipment | 0.90 | 3D at station (Lab mode); 2D at -3 dB (Desktop mode) | ATT_HV_Station | max 1 | Simulation Controls show 'Running'; progress bar appears |
| `HV_AUD_EQ_ProgressTick` | Equipment | 0.60 | 3D at station (Lab mode); 2D at -3 dB (Desktop mode) | ATT_HV_StationSubtle | max 1; retrigger >= 120 ms; optional pitch +-1.5 % | Progress bar percentage advances |
| `HV_AUD_EQ_SimComplete` | Equipment | 0.90 | 3D at station (Lab mode); 2D at -3 dB (Desktop mode) | ATT_HV_Station | max 1 | Cyan toast 'Simulation complete' + results panel highlight |
| `HV_AUD_EQ_ValidationWarning` | Equipment | 1.00 | 3D at station (Lab mode); 2D at -3 dB (Desktop mode) | ATT_HV_StationAlert | max 1; retrigger >= 2 s | Amber status strip + amber toast with diagnostic code; Diagnostics entry |
| `HV_AUD_EQ_Failure` | Equipment | 1.00 | 3D at station (Lab mode); 2D at -3 dB (Desktop mode) | ATT_HV_StationAlert | max 1; retrigger >= 2 s | Red status strip + persistent error banner with diagnostic code and remedy |
| `HV_AUD_EQ_SensorCapture` | Equipment | 0.85 | 3D at station (Lab mode); 2D at -3 dB (Desktop mode) | ATT_HV_Station | max 2; retrigger >= 100 ms | Sensor thumbnail border flash + 'Captured' label |
| `HV_AUD_EQ_DataExport` | Equipment | 0.85 | 3D at station (Lab mode); 2D at -3 dB (Desktop mode) | ATT_HV_Station | max 1 | Toast 'Exported <file>' with a link to the output folder |
| `HV_AUD_EQ_LaserIdleLoop` | Equipment | 0.60 | 3D at the source (Lab mode only) | ATT_HV_StationSubtle | 1 per active source, max 4 | Source emissive indicator lit (cyan) while emitting |
| `HV_AUD_UI_Hover` | UI | 0.80 | 2D, non-spatialised (both modes) | - | max 1; retrigger >= 60 ms; disabled by 'Reduced audio' | Hover highlight / focus ring |
| `HV_AUD_UI_Select` | UI | 1.00 | 2D, non-spatialised (both modes) | - | max 2, stop oldest | Pressed state + selection highlight |
| `HV_AUD_UI_ToggleOn` | UI | 1.00 | 2D, non-spatialised (both modes) | - | max 2, stop oldest | Switch thumb moves right; label 'On' |
| `HV_AUD_UI_ToggleOff` | UI | 1.00 | 2D, non-spatialised (both modes) | - | max 2, stop oldest | Switch thumb moves left; label 'Off' |
| `HV_AUD_UI_ModeSwitch` | UI | 1.00 | 2D, non-spatialised (both modes) | - | max 1 | Mode badge changes (Desktop/Lab, Scientific/Cinematic) + transition |
| `HV_AUD_UI_Error` | UI | 1.00 | 2D, non-spatialised (both modes) | - | max 1; retrigger >= 500 ms | Red inline message beside the control + error icon |
| `HV_AUD_UI_Warning` | UI | 1.00 | 2D, non-spatialised (both modes) | - | max 1; retrigger >= 500 ms | Amber inline message + warning icon |
| `HV_AUD_UI_Success` | UI | 1.00 | 2D, non-spatialised (both modes) | - | max 1 | Cyan check icon + inline confirmation |
| `HV_AUD_UI_Notification` | UI | 1.00 | 2D, non-spatialised (both modes) | - | max 1; retrigger >= 1 s | Toast in the notification area + badge count |
| `HV_AUD_UI_TaskComplete` | UI | 1.00 | 2D, non-spatialised (both modes) | - | max 1 | Task list item checked + toast |
| `HV_AUD_MUS_ResearchThemeA` | Music | 1.00 | 2D stereo | - | 1 theme at a time; 4 s cross-fade between themes | Music state shown in Audio Settings (Off / Low / Medium) |
| `HV_AUD_MUS_ResearchThemeB` | Music | 1.00 | 2D stereo | - | 1 theme at a time; 4 s cross-fade between themes | Music state shown in Audio Settings (Off / Low / Medium) |
<!-- END GENERATED: MIX_TABLE -->

## 6. Accessibility mapping

- **No information is audio-only.** Every informational cue has the visual equivalent listed in the table above: status strip colour, toast, inline message, progress bar or focus ring. Scientific work, including running, validating, inspecting and exporting simulations, is fully usable with Master muted.
- **Persistent alerts.** Warnings and failures stay on screen (amber or red status strip, Diagnostics entry with code and remedy) until they are acknowledged; the sound is only a prompt.
- **Captions for sounds.** An optional "Caption sound effects" setting shows the bracketed `caption_or_transcript` text for equipment and UI cues, e.g. *[Warning tone] Validation warning*. Hover, progress tick, ambience and music captions are hidden by default because they would be noise, but every cue still has a text equivalent in its manifest and can be shown in a 'caption all sounds' mode.
- **Loudness.** True peak is at most -3 dBTP everywhere, the loudest momentary level is about -18 LUFS before bus gain, and there are no sudden peaks: every attack is a raised-cosine ramp of at least 2.5 ms, and loops are seam-verified.
- **Narration.** Captions are always shown; the bundled synthetic voice speaks them unless turned off, and user recordings replace it per step. The script is `Documentation/User/NARRATION_SCRIPT.md`.

## 7. Engine import notes (for the M02 audio foundation)

- Import into `Content/Audio/<Category>/` as SoundWaves. Tick **Looping** for every asset whose manifest says `"looping": true`. Assign the Sound Class and attenuation from the mix table. Do not re-normalise on import; the files are already level-matched.
- Compression: the default (Bink/ADPCM) is acceptable for SFX; give music and the long beds a quality of at least 80. Use streaming for music.
- Keep the manifests beside the source WAVs. A future `HoloAudio` validation test can cross-check that every imported SoundWave has a manifest with `"gates_passed": true` and that its WAV SHA-256 matches.

## 8. Limitations (shown to users and reviewers)

1. **No human listening pass yet.** Quality was checked with objective gates and spectrogram/envelope inspection only. A listening review on speakers and headphones is required before release, and some cues will likely need taste adjustments.
2. **Not yet in engine.** The assets have not been imported into UE 5.8, and the buses, attenuation presets, ducking, settings UI and captions do not exist yet. In-engine levels, zone transitions and both UX modes are therefore untested.
3. **Project-built meter.** The loudness meter is a project implementation, not a certified one. It is validated against EBU Tech 3341 cases 1-4 and 9 to within ±0.02 LU and against an inter-sample-peak sine to within 0.12 dB. True peak is a 4× oversampling approximation.
4. **Version-dependent output.** Determinism is guaranteed only for the recorded Python, NumPy and SciPy versions; random-distribution or FFT changes in other versions may alter the bytes.
5. **Stylised, not realistic.** The sounds are abstract procedural sounds, not recordings of real HVAC, servos or lasers. This is deliberate for a virtual instrument lab, but it is not a physically measured acoustic simulation.
6. **Mono beds.** Ambience beds are mono, so their spatial impression depends on engine placement and reverb.
7. **Limited music.** There are two short ambient themes (64 s and 72 s loops). Long sessions will notice the repetition; offer Off or Low, and add themes later if needed.
8. **Synthetic voice, English only.** The bundled narration is synthetic and English only (no language selection yet) and has had no human listening pass; an automatic transcription check gave 1.4 % word error rate.

## 9. Regeneration

```text
python Tools/Audio/synthesize_audio.py                 # regenerate + verify (about 90 s on the dev VM)
python Tools/Audio/synthesize_audio.py --verify-only   # re-measure the committed files
python Tools/Audio/synthesize_audio.py --selftest      # meter self-test only
```
The tables between the `BEGIN/END GENERATED` markers in this document are rewritten on every full run. Edit the text outside them.
