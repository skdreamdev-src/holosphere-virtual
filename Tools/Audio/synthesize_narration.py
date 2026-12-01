#!/usr/bin/env python3
"""HOLOSPHERE VIRTUAL - bundled guided-demonstration narration (offline synthetic voice).

Speaks the eight guided-demonstration captions with the Piper neural text-to-speech engine
(fully local, no cloud service, no credentials) and the CC0-trained "en_US-mike-medium" voice,
then masters, measures and documents the result. The voice is synthetic: no person recorded
these lines, and no real person's voice is imitated on purpose (see LICENCE_EVIDENCE below and
Art/Audio/Voice/voice_provenance.json).

Model weights are NOT part of the repository. Set up once, outside the repository:

    python -m venv <venv>
    <venv>/Scripts/python -m pip install piper-tts==1.8.0 scipy==1.18.1
    <venv>/Scripts/python -I Tools/Audio/synthesize_narration.py --download --model-dir <model-dir>

--download fetches the voice (.onnx, .onnx.json, MODEL_CARD) from huggingface.co/rhasspy/piper-voices
at a pinned commit and refuses any file whose SHA-256 differs from the value recorded below.
Existing files are re-verified, not re-downloaded. Then, from the repository root:

    <venv>/Scripts/python -I Tools/Audio/synthesize_narration.py --model-dir <model-dir>
    python -I Tools/Audio/synthesize_narration.py --verify-only     # re-measure the committed WAVs

Pipeline per caption (Documentation/User/NARRATION_SCRIPT.md, cross-checked against the `Tour`
table in HoloLabGameFramework.cpp, which is the source of truth):
    caption -> pronunciation substitutions (recorded) -> Piper, one chunk per sentence
    (onnxruntime seeded before session creation, one thread: bit-reproducible on the same
    CPU / onnxruntime build) -> trim each sentence's edge silence, join with fixed pauses ->
    resample 22.05 -> 48 kHz -> 60 Hz zero-phase high-pass -> 8 ms edge fades -> 150 ms
    digital silence at both ends -> gain to -20 LUFS integrated (ITU-R BS.1770-4) -> TPDF
    dither inside the speech span only -> 16-bit mono PCM WAV (RIFF with only `fmt ` and
    `data` chunks, as the in-app loader requires).

After writing, every WAV is re-read and gated (format, chunk layout, < 60 s, sample peak and
4x-oversampled true peak <= -1 dBFS/dBTP, no full-scale samples, loudness, leading/trailing
silence, 2.0-3.5 words/s, DC). The script exits non-zero on any failure.

Outputs (relative to the repository root):
    Art/Audio/Voice/tour_step_<n>.wav
    Art/Audio/Voice/voice_provenance.json
"""
from __future__ import annotations

import argparse
import hashlib
import importlib.util
import json
import math
import platform
import re
import struct
import sys
import time
import urllib.request
import wave
from pathlib import Path

import numpy as np
import scipy
from scipy import signal as sps
from scipy.ndimage import minimum_filter1d

# --------------------------------------------------------------------------------------
# Paths
# --------------------------------------------------------------------------------------
SCRIPT_PATH = Path(__file__).resolve()
REPO_ROOT = SCRIPT_PATH.parents[2]
NARRATION_MD = REPO_ROOT / "Documentation" / "User" / "NARRATION_SCRIPT.md"
TOUR_CPP = REPO_ROOT / "Plugins" / "HoloSphere" / "Source" / "HoloLaboratory" / "Private" / "HoloLabGameFramework.cpp"
AUDIO_SCRIPT = REPO_ROOT / "Tools" / "Audio" / "synthesize_audio.py"  # BS.1770-4 meter + self-test are reused
OUT_DIR = REPO_ROOT / "Art" / "Audio" / "Voice"
PROVENANCE_NAME = "voice_provenance.json"

GENERATOR_VERSION = "1.0.0"
MANIFEST_SCHEMA = "1.0.0"
# Date the licence evidence below was checked. Fixed (not "now") so re-running is idempotent.
DATE_CHECKED = "2026-12-01"

# --------------------------------------------------------------------------------------
# Engine and voice (pinned)
# --------------------------------------------------------------------------------------
PIPER_TTS_VERSION = "1.8.0"
PIPER_VOICES_REPO = "rhasspy/piper-voices"
PIPER_VOICES_REVISION = "a2a2ad2739cb8a08e4fca97d6d08cd635d8333b7"  # main on 2026-11-30T19:30:11Z

# Only voices whose whole training lineage (dataset and base model) is CC0 are allowed here.
VOICES = {
    "en_US-joe-medium": {
        "hf_dir": "en/en_US/joe/medium",
        "files": {
            "en_US-joe-medium.onnx": ("en_US-joe-medium.onnx", 63221984,
                                      "abf4b998e34045cbd00eaf050de2de620f81ded6eb8b85a24b022a1c2b3f08d2"),
            "en_US-joe-medium.onnx.json": ("en_US-joe-medium.onnx.json", 6284,
                                           "9b91a652090ffa8a49e36569afa9acc8ead2b3a22a950e8e6ca11914f3e85d56"),
            "MODEL_CARD": ("en_US-joe-medium.MODEL_CARD", 423,
                           "4b319248135916e8f5433ce7a9fe5271026b05cb598bab05807b22cb17fd129b"),
        },
        "speaker": "joe (U.S. English; first name only, contributor of a crowdsourced CC0 TTS dataset)",
    },
    "en_US-mike-medium": {
        "hf_dir": "en/en_US/mike/medium",
        "files": {
            "en_US-mike-medium.onnx": ("en_US-mike-medium.onnx", 63221984,
                                       "6876866e3dfadc7f044bc5e4fbac16c47b5a1e79eaec04e3bb0c2c6e9da8a857"),
            "en_US-mike-medium.onnx.json": ("en_US-mike-medium.onnx.json", 6282,
                                            "8c6e040667a91624501e4b30c460ef389ad3c995164788c89dd9522151ecbc4c"),
            "MODEL_CARD": ("en_US-mike-medium.MODEL_CARD", 424,
                           "ea592884aef014bdb262cd40f8dc1bbdfa34872de4c444b3c3a56c4cdaa8dcb2"),
        },
        "speaker": "mike (U.S. English, low and even pitch: median F0 about 122 Hz, interquartile range 117-129 Hz "
                   "in these renders; first name only, contributor of a crowdsourced CC0 TTS dataset)",
    },
}
DEFAULT_VOICE = "en_US-mike-medium"
WHY_THIS_VOICE = (
    "Only two English Piper voices have a fully CC0 lineage: a CC0 dataset recorded for TTS plus a CC0 base model. "
    "They are en_US-joe-medium and en_US-mike-medium. Both read all eight captions through the same pipeline. "
    "mike was chosen. It is a neutral, low, even U.S. English read (median F0 about 122 Hz). At length scale "
    "1.0, offline Whisper small.en word error rate was 2.1 % (mike) against 3.5 % (joe; e.g. 'Holosphere' "
    "heard as 'Hollister', 'field' as 'filled'). "
    "Its peaks fit the -1 dBTP ceiling at -20 LUFS without limiting, whereas joe needed 2.4-4.7 dB of peak "
    "limiting. A length scale of 1.1 slows it slightly for a calm pace."
)

# --------------------------------------------------------------------------------------
# Spoken-text changes (pronunciation only). Every change is recorded per file.
# --------------------------------------------------------------------------------------
SUBSTITUTIONS = (
    (r"\bHOLOSPHERE\b", "Holosphere",
     "All-caps product name: read as one word, never spelled out. (The eSpeak NG phonemizer bundled with "
     "piper-tts 1.8.0 already reads both spellings the same way; kept as a safeguard.)"),
    (r"\bCGH\b", "C G H",
     "Initialism (computer-generated holography): three letters, each with its own stress."),
    (r"\bF2\b", "F 2",
     "Keyboard key: letter F, then the number two. (Same phonemes as 'F2' in this build; kept as a safeguard.)"),
)

# --------------------------------------------------------------------------------------
# Rendering and mastering parameters
# --------------------------------------------------------------------------------------
FS = 48_000
INT16_MAX = 32767
LENGTH_SCALE = 1.1           # Piper phoneme-duration scale (> 1 slower): calm, unhurried pace
SENTENCE_PAUSE_S = 0.40      # silence inserted between sentences
TRIM_THRESHOLD_DB = -50.0    # sentence edges: 10 ms RMS envelope re its maximum
TRIM_MARGIN_S = 0.030
EDGE_FADE_S = 0.008
HIGHPASS_HZ = 60.0
PAD_S = 0.150                # digital silence at the start and end of every file
TARGET_LUFS = -20.0          # integrated, BS.1770-4 gated, mono file measured as one channel
LOUDNESS_TOLERANCE_LU = 0.5
SET_SPREAD_LIMIT_LU = 1.0
PEAK_CEILING_DB = -1.0       # both sample peak (dBFS) and 4x true peak (dBTP)
LIMITER_THRESHOLD_DBTP = -1.5
LIMITER_LOOKAHEAD_S = 0.005
LIMITER_RELEASE_S = 0.080
MAX_DURATION_S = 60.0
SILENCE_LEVEL_DBFS = -60.0   # "silence" for the leading/trailing measurement
SILENCE_WINDOW_S = (0.14, 0.30)
WORDS_PER_S_WINDOW = (2.0, 3.5)
DC_LIMIT_DBFS = -80.0

SYNTHETIC_STATEMENT = (
    "Synthetic voice. Every file was generated offline by a neural text-to-speech model (Piper) from the "
    "caption text; no part of it is a recording of a person reading these lines. The model was trained on a "
    "crowdsourced, CC0-dedicated text-to-speech dataset (Nabu Casa / Open Home Foundation voice datasets; "
    "the speaker is identified by first name only), finetuned from a base model trained on a CC0 dataset. "
    "It does not imitate any public figure or any commercial voice, and it was not cloned from audio "
    "supplied by this project."
)

LICENCE_EVIDENCE = [
    {
        "subject": "Generated narration audio (this project's output)",
        "license_id": "Project-Original (synthetic output; no third-party licence attaches to it)",
        "urls_checked": ["https://www.gnu.org/licenses/gpl-faq.html#GPLOutput",
                         "https://www.gnu.org/licenses/gpl-faq.html#WhatCaseIsOutputGPL"],
        "quote": "The output of a program is not, in general, covered by the copyright on the code of the program. "
                 "So the license of the code of the program does not apply to the output, whether you pipe it into "
                 "a file, make a screenshot, screencast, or video.",
        "note": "Piper bundles no prerecorded audio, so the FAQ's exception for programs that emit their own "
                "art/audio does not apply. The FAQ also says the output's copyright status inherits that of the "
                "input; the input is this project's own caption text. The MIT licence of the voice weights covers "
                "copies of the weights, which are neither committed nor shipped.",
    },
    {
        "subject": "Piper engine (piper-tts 1.8.0, used offline as a build tool; not shipped in the app)",
        "license_id": "GPL-3.0-or-later",
        "urls_checked": ["https://pypi.org/pypi/piper-tts/1.8.0/json", "https://github.com/OHF-Voice/piper1-gpl"],
        "quote": "PyPI metadata: license \"GPL-3.0-or-later\"; GitHub licence: \"GNU General Public License v3.0\".",
        "note": "Includes eSpeak NG (GPL-3.0-or-later), used only as a phonemizer (text -> IPA). The app neither "
                "links nor redistributes Piper or eSpeak NG.",
    },
    {
        "subject": "Voice model en_US-mike-medium (weights + config)",
        "license_id": "MIT (repository licence of rhasspy/piper-voices)",
        "urls_checked": ["https://huggingface.co/rhasspy/piper-voices/blob/main/README.md",
                         "https://huggingface.co/rhasspy/piper-voices/blob/main/en/en_US/mike/medium/MODEL_CARD"],
        "quote": "README front matter: \"license: mit\". MODEL_CARD: \"Dataset * URL: "
                 "https://github.com/OHF-Voice/voice-datasets * License: CC0 ... Training: Finetuned from the rdh "
                 "base model (medium quality; nl_BE, one Flemish speaker, CC0), with MRD and SDP.\"",
        "note": "The repository-wide MIT tag also covers voices whose datasets are NC/SA-licensed, so it is not "
                "relied on alone: this voice's own card shows a CC0 dataset and a CC0 base model.",
    },
    {
        "subject": "Training dataset of the voice (speaker 'mike', added 2026-10-24)",
        "license_id": "CC0-1.0",
        "urls_checked": ["https://github.com/OHF-Voice/voice-datasets",
                         "https://raw.githubusercontent.com/OHF-Voice/voice-datasets/master/README.md"],
        "quote": "\"Crowdsourced text-to-speech voice datasets collected for Home Assistant's Year of Voice by "
                 "Nabu Casa.\" ... \"These datasets are licensed under CC0 (public domain).\"",
        "note": "The recordings were contributed specifically to build TTS voices. Individual contributor "
                "consent forms are not published; the speaker is identified by first name only.",
    },
    {
        "subject": "Base model the voice was finetuned from (nl_BE-rdh-medium) and its dataset",
        "license_id": "CC0-1.0",
        "urls_checked": ["https://huggingface.co/rhasspy/piper-voices/blob/main/nl/nl_BE/rdh/medium/MODEL_CARD",
                         "https://github.com/r-dh/dutch-vl-tts"],
        "quote": "MODEL_CARD: \"License:  CC0 1.0 Universal\"; GitHub licence: \"Creative Commons Zero v1.0 "
                 "Universal\"; README: \"This dataset contains 15.000 audio fragments of a male Dutch Flemish "
                 "voice, the sentences read are extracted from the Mozilla Common Voice project.\"",
    },
]

REJECTED_CANDIDATES = [
    {
        "candidate": "Kokoro-82M v1.0 via kokoro-onnx (first choice in the brief)",
        "decision": "Rejected; nothing downloaded.",
        "reason": "The weights are Apache-2.0, but the English voices are not documented and appear to be "
                  "trained on synthetic audio from commercial TTS voices (OpenAI, Google, ElevenLabs). Those stock "
                  "voices are based on voice actors whose authorization for this use is undocumented, and the "
                  "providers' terms on using their output to train models are not addressed. The project rules "
                  "require clear terms and forbid imitating a real person's voice without explicit authorization.",
        "evidence": [
            {"url": "https://huggingface.co/hexgrad/Kokoro-82M",
             "quote": "license: apache-2.0 ... \"Synthetic audio generated by closed TTS models from large providers\" "
                      "... footnote: \"No synthetic audio from open TTS models or \"custom voice clones\"\""},
            {"url": "https://huggingface.co/hexgrad/Kokoro-82M/raw/main/VOICES.md",
             "quote": "English voices are listed with grades only (no source, speaker or licence), e.g. af_alloy, "
                      "af_nova, am_onyx, am_echo, bm_fable, af_sky (OpenAI stock voice names), af_aoede, af_kore, "
                      "am_puck, am_fenrir (Google Gemini stock voice names), am_adam, af_bella, af_nicole, af_sarah, "
                      "bm_george, bm_daniel (ElevenLabs stock voice names)."},
            {"url": "https://huggingface.co/posts/hexgrad/418806998707773",
             "quote": "2025-01-06: asks people who have been \"calling API endpoints from OpenAI, ElevenLabs, etc\" "
                      "for \"Synthetic Audio w/ Text Labels\" in exchange for \"Trained Voicepacks\"; says nothing "
                      "about provider terms or speaker consent."},
            {"url": "https://openai.com/policies/row-terms-of-use/",
             "quote": "What you cannot do: \"Use Output to develop models that compete with OpenAI.\" (effective "
                      "2026-01-01)"},
            {"url": "https://github.com/thewh1teagle/kokoro-onnx",
             "quote": "\"kokoro-onnx: MIT\", \"kokoro model: Apache 2.0\"; no separate licence statement for "
                      "voices-v1.0.bin."},
        ],
    },
    {
        "candidate": "Other Piper English voices",
        "decision": "Not used.",
        "reason": "Datasets under NC/SA or custom licences (lessac, ryan, hfc_*, semaine, l2arctic, "
                  "northern/southern_english, jenny_dioco, mimic3 voices), CC BY lineages, or single LibriVox "
                  "readers who are named, identifiable people (ljspeech, cori, kristin, john, norman, "
                  "hifi_tts_92) and never authorized voice synthesis. en_US-kathleen-medium has CC0 data but "
                  "is finetuned from hifi_tts_92 (CC BY 4.0, a named LibriVox reader).",
        "evidence": [{"url": "https://huggingface.co/rhasspy/piper-voices/tree/main/en",
                      "quote": "Per-voice MODEL_CARD files, checked 2026-12-01."}],
    },
    {
        "candidate": "eSpeak NG (formant synthesis)",
        "decision": "Not needed; a fully CC0-lineage neural voice was available.",
        "reason": "Clear terms (its output is not covered by the GPL), but much less natural than the chosen voice.",
        "evidence": [],
    },
]


# --------------------------------------------------------------------------------------
# Small utilities
# --------------------------------------------------------------------------------------
def n_of(seconds: float, fs: int = FS) -> int:
    return int(round(seconds * fs))


def seed_for(asset_id: str) -> int:
    """Stable per-file seed: first 4 bytes of SHA-256(ID), big-endian (same rule as synthesize_audio.py)."""
    return int.from_bytes(hashlib.sha256(asset_id.encode("ascii")).digest()[:4], "big")


def rc_ramp(n: int) -> np.ndarray:
    if n <= 0:
        return np.ones(0)
    return 0.5 - 0.5 * np.cos(np.pi * np.arange(n) / n)


def db_to_lin(v: float) -> float:
    return 10.0 ** (v / 20.0)


def lin_to_db(v: float) -> float:
    return 20.0 * math.log10(v) if v > 0 else -math.inf


def r2(v):
    if v is None or (isinstance(v, float) and not math.isfinite(v)):
        return None
    return round(float(v), 2)


def file_sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def script_sha256() -> str:
    """SHA-256 of this script with LF line endings (stable across git checkouts)."""
    return hashlib.sha256(SCRIPT_PATH.read_bytes().replace(b"\r\n", b"\n")).hexdigest()


def write_json(path: Path, obj) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as fh:
        fh.write(json.dumps(obj, indent=2, ensure_ascii=True) + "\n")


def load_meter():
    """Import the project's tested BS.1770-4 meter from synthesize_audio.py (48 kHz K-weighting)."""
    spec = importlib.util.spec_from_file_location("hv_synthesize_audio", AUDIO_SCRIPT)
    mod = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = mod  # dataclasses look the module up while it executes
    spec.loader.exec_module(mod)
    assert mod.FS == FS, "meter sample rate mismatch"
    return mod


# --------------------------------------------------------------------------------------
# Captions
# --------------------------------------------------------------------------------------
ROW_RE = re.compile(r"^\|\s*`tour_step_(\d+)\.wav`\s*\|\s*([^|]+?)\s*\|\s*([\d.]+)\s*s\s*\|\s*(.+?)\s*\|\s*$")
TOUR_RE = re.compile(r'\{\s*EHoloStation::(\w+)\s*,\s*TEXT\("((?:[^"\\]|\\.)*)"\)\s*,\s*([\d.]+)f')


def parse_captions() -> list[dict]:
    rows = []
    for line in NARRATION_MD.read_text(encoding="utf-8").splitlines():
        m = ROW_RE.match(line.strip())
        if m:
            rows.append({"step": int(m.group(1)), "station": m.group(2), "default_length_s": float(m.group(3)),
                         "caption": m.group(4)})
    if [r["step"] for r in rows] != list(range(1, 9)):
        raise SystemExit(f"ERROR: expected steps 1..8 in {NARRATION_MD.name}, found {[r['step'] for r in rows]}")
    if TOUR_CPP.exists():
        tour = TOUR_RE.findall(TOUR_CPP.read_text(encoding="utf-8"))
        cpp = [bytes(t, "utf-8").decode("unicode_escape") for _, t, _ in tour]
        if cpp != [r["caption"] for r in rows]:
            for i, (a, b) in enumerate(zip([r["caption"] for r in rows], cpp), 1):
                if a != b:
                    print(f"  step {i}: md  = {a!r}\n          cpp = {b!r}")
            raise SystemExit("ERROR: NARRATION_SCRIPT.md captions differ from the Tour table in HoloLabGameFramework.cpp "
                             "(the source of truth); update the Markdown first")
    else:
        print(f"WARNING: {TOUR_CPP} not found; captions not cross-checked against the source of truth")
    for r in rows:
        r["id"] = f"HV_VOICE_TOUR_{r['step']:02d}"
        r["file"] = f"tour_step_{r['step']}.wav"
        spoken, applied = r["caption"], []
        for pattern, repl, why in SUBSTITUTIONS:
            spoken, k = re.subn(pattern, repl, spoken)
            if k:
                applied.append({"from": pattern.replace(r"\b", ""), "to": repl, "count": k, "reason": why})
        r["spoken"], r["substitutions"] = spoken, applied
        r["words"] = len(re.findall(r"[A-Za-z0-9']+(?:-[A-Za-z0-9']+)*", r["caption"]))
    return rows


# --------------------------------------------------------------------------------------
# Model download / verification
# --------------------------------------------------------------------------------------
def model_paths(model_dir: Path, voice: str) -> dict[str, Path]:
    return {key: model_dir / local for key, (local, _, _) in VOICES[voice]["files"].items()}


def verify_models(model_dir: Path, voice: str) -> list[dict]:
    out = []
    for key, (local, size, sha) in VOICES[voice]["files"].items():
        p = model_dir / local
        if not p.exists():
            raise SystemExit(f"ERROR: {p} missing; run with --download first")
        got = file_sha256(p)
        if got != sha:
            raise SystemExit(f"ERROR: SHA-256 mismatch for {local}: got {got}, expected {sha}")
        out.append({"file": local, "source_url": hf_url(voice, key), "bytes": p.stat().st_size, "sha256": got})
    return out


def hf_url(voice: str, key: str) -> str:
    return (f"https://huggingface.co/{PIPER_VOICES_REPO}/resolve/{PIPER_VOICES_REVISION}/"
            f"{VOICES[voice]['hf_dir']}/{key}")


def download_models(model_dir: Path, voice: str) -> None:
    model_dir.mkdir(parents=True, exist_ok=True)
    for key, (local, size, sha) in VOICES[voice]["files"].items():
        dest = model_dir / local
        if dest.exists() and file_sha256(dest) == sha:
            print(f"  [ok] {local} (already present, SHA-256 verified)")
            continue
        url = hf_url(voice, key)
        print(f"  downloading {url}")
        req = urllib.request.Request(url, headers={"User-Agent": "holosphere-narration-build/1.0"})
        h = hashlib.sha256()
        tmp = dest.with_name(dest.name + ".part")
        with urllib.request.urlopen(req, timeout=120) as resp, open(tmp, "wb") as fh:
            while True:
                block = resp.read(1 << 20)
                if not block:
                    break
                h.update(block)
                fh.write(block)
        if h.hexdigest() != sha:
            tmp.unlink(missing_ok=True)
            raise SystemExit(f"ERROR: SHA-256 mismatch for {local}: got {h.hexdigest()}, expected {sha}; file discarded")
        tmp.replace(dest)
        print(f"  [ok] {local} {size} B, SHA-256 verified")


# --------------------------------------------------------------------------------------
# Synthesis
# --------------------------------------------------------------------------------------
def load_voice(onnx_path: Path, config_path: Path, seed: int):
    """Fresh, seeded, single-threaded ONNX session (VITS noise is drawn by onnxruntime random ops whose
    generators are seeded when the session is created)."""
    import onnxruntime as ort
    from piper import PiperVoice
    from piper.config import PiperConfig

    ort.set_seed(seed)
    so = ort.SessionOptions()
    so.intra_op_num_threads = 1
    so.inter_op_num_threads = 1
    so.execution_mode = ort.ExecutionMode.ORT_SEQUENTIAL
    so.log_severity_level = 3
    session = ort.InferenceSession(str(onnx_path), sess_options=so, providers=["CPUExecutionProvider"])
    cfg = PiperConfig.from_dict(json.loads(config_path.read_text(encoding="utf-8")))
    return PiperVoice(session=session, config=cfg)


def trim_edges(x: np.ndarray, fs: int) -> np.ndarray:
    """Cut the model's leading/trailing near-silence (10 ms RMS envelope below TRIM_THRESHOLD_DB re its max,
    keeping TRIM_MARGIN_S), with short raised-cosine fades at the cuts."""
    w = max(1, n_of(0.010, fs))
    env = np.sqrt(np.maximum(np.convolve(x * x, np.ones(w) / w, mode="same"), 0.0))
    idx = np.flatnonzero(env >= env.max() * db_to_lin(TRIM_THRESHOLD_DB))
    s = max(0, int(idx[0]) - n_of(TRIM_MARGIN_S, fs))
    e = min(x.size, int(idx[-1]) + 1 + n_of(TRIM_MARGIN_S, fs))
    y = x[s:e].astype(np.float64).copy()
    nf = min(n_of(EDGE_FADE_S, fs), y.size // 4)
    y[:nf] *= rc_ramp(nf)
    y[-nf:] *= rc_ramp(nf)[::-1]
    return y


def limit_peaks(x: np.ndarray, meter) -> tuple[np.ndarray, float]:
    """Look-ahead peak limiter (only engaged if the 4x true peak exceeds LIMITER_THRESHOLD_DBTP).
    Gain = min(1, threshold / |4x-oversampled peak|) per sample, spread by a look-ahead max window,
    raised-cosine attack, exponential release. Returns (signal, max gain reduction in dB)."""
    thr = db_to_lin(LIMITER_THRESHOLD_DBTP)
    up = np.abs(sps.resample_poly(x, 4, 1))
    pk = np.max(np.pad(up, (0, (-up.size) % 4)).reshape(-1, 4), axis=1)[: x.size]
    need = np.minimum(1.0, thr / np.maximum(pk, 1e-12))
    if need.min() >= 1.0:
        return x, 0.0
    la = n_of(LIMITER_LOOKAHEAD_S)
    # Moving minimum over +-la samples, then a (2la+1)-tap Hann average: every average that touches a peak
    # sample only contains values <= that peak's required gain, so the peak is always fully reduced.
    held = minimum_filter1d(need, size=2 * la + 1, mode="nearest")
    win = np.hanning(2 * la + 3)[1:-1]
    smooth = np.convolve(np.pad(held, la, mode="edge"), win / win.sum(), mode="valid")
    a = math.exp(-1.0 / (LIMITER_RELEASE_S * FS))
    g = np.empty_like(smooth)
    cur = 1.0
    for i, v in enumerate(smooth):  # release: rise back slowly, fall instantly
        cur = v if v < cur else a * cur + (1.0 - a) * v
        g[i] = cur
    return x * g, -lin_to_db(float(g.min()))


def render(row: dict, voice_name: str, model_dir: Path, meter) -> tuple[np.ndarray, dict]:
    from piper import SynthesisConfig

    paths = model_paths(model_dir, voice_name)
    seed = seed_for(row["id"])
    voice = load_voice(paths[f"{voice_name}.onnx"], paths[f"{voice_name}.onnx.json"], seed)
    idmap = voice.config.phoneme_id_map
    sentences = voice.phonemize(row["spoken"])
    missing = sorted({p for s in sentences for p in s if p not in idmap})
    if missing:
        raise SystemExit(f"ERROR: {row['id']}: phonemes not in the voice's map (would be dropped): {missing}")
    syn = SynthesisConfig(length_scale=LENGTH_SCALE, normalize_audio=False, volume=1.0)
    chunks = list(voice.synthesize(row["spoken"], syn))
    fs_model = chunks[0].sample_rate
    raw_clip = sum(int(np.count_nonzero(np.abs(c.audio_float_array) >= 0.999)) for c in chunks)
    if raw_clip:
        raise SystemExit(f"ERROR: {row['id']}: {raw_clip} model output samples at full scale")
    parts = []
    for i, c in enumerate(chunks):
        if i:
            parts.append(np.zeros(n_of(SENTENCE_PAUSE_S, fs_model)))
        parts.append(trim_edges(np.asarray(c.audio_float_array, dtype=np.float64), fs_model))
    x = np.concatenate(parts)
    g = math.gcd(FS, fs_model)
    x = sps.resample_poly(x, FS // g, fs_model // g)
    x = sps.sosfiltfilt(sps.butter(2, HIGHPASS_HZ, "highpass", fs=FS, output="sos"), x)
    nf = n_of(EDGE_FADE_S)
    x[:nf] *= rc_ramp(nf)
    x[-nf:] *= rc_ramp(nf)[::-1]
    pad = np.zeros(n_of(PAD_S))
    x = np.concatenate([pad, x, pad])
    # Loudness normalisation (linear gain; the meter is exact for a gain change, iterate once more for safety)
    for _ in range(2):
        x *= db_to_lin(TARGET_LUFS - meter.loudness_stats(x)["integrated"])
    pre_tp = meter.true_peak_dbtp(x)
    gr_db = 0.0
    if pre_tp > LIMITER_THRESHOLD_DBTP:
        for _ in range(4):  # limit, restore loudness, repeat until both hold
            x, gr = limit_peaks(x, meter)
            gr_db = max(gr_db, gr)
            x *= db_to_lin(TARGET_LUFS - meter.loudness_stats(x)["integrated"])
            if meter.true_peak_dbtp(x) <= LIMITER_THRESHOLD_DBTP + 0.05:
                break
    # TPDF dither inside the speech span only; the padding stays exact digital silence.
    rng = np.random.default_rng(seed)
    d = rng.random(x.size) - rng.random(x.size)
    active = np.flatnonzero(np.abs(x) * INT16_MAX >= 0.5)
    mask = np.zeros(x.size)
    if active.size:
        mask[active[0]:active[-1] + 1] = 1.0
    qf = np.round(x * INT16_MAX + d * mask)
    clipped = int(np.count_nonzero((qf > INT16_MAX) | (qf < -INT16_MAX - 1)))
    q = np.clip(qf, -INT16_MAX - 1, INT16_MAX).astype(np.int16)
    info = {
        "seed": seed,
        "model_sample_rate": fs_model,
        "sentences": len(chunks),
        "phonemes": ["".join(s) for s in sentences],
        "pre_limiter_true_peak_dbtp": r2(pre_tp),
        "limiter_max_gain_reduction_db": r2(gr_db),
        "quantisation_clipped_samples": clipped,
    }
    return q, info


def write_wav(path: Path, q: np.ndarray) -> None:
    """Plain RIFF/WAVE: `fmt ` (PCM, 1 ch, 48 kHz, 16-bit) + `data`. The wave module writes nothing else."""
    path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(FS)
        w.writeframes(q.astype("<i2").tobytes())


# --------------------------------------------------------------------------------------
# Analysis
# --------------------------------------------------------------------------------------
def riff_layout(path: Path) -> dict:
    b = path.read_bytes()
    if b[:4] != b"RIFF" or b[8:12] != b"WAVE":
        return {"chunks": [], "riff_size_ok": False, "fmt": None}
    pos, ids, fmt = 12, [], None
    while pos + 8 <= len(b):
        cid = b[pos:pos + 4].decode("latin-1")
        size = int.from_bytes(b[pos + 4:pos + 8], "little")
        ids.append(cid)
        if cid == "fmt ":
            tag, ch, fs, byte_rate, align, bits = struct.unpack("<HHIIHH", b[pos + 8:pos + 24])
            fmt = {"format_tag": tag, "channels": ch, "sample_rate": fs, "byte_rate": byte_rate,
                   "block_align": align, "bits": bits}
        pos += 8 + size + (size & 1)
    return {"chunks": ids, "riff_size_ok": int.from_bytes(b[4:8], "little") == len(b) - 8 and pos == len(b),
            "fmt": fmt}


def analyze(row: dict, path: Path, meter) -> dict:
    layout = riff_layout(path)
    with wave.open(str(path), "rb") as w:
        ch, sw, fs, nf = w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes()
        raw = w.readframes(nf)
    q = np.frombuffer(raw, dtype="<i2").astype(np.int32)
    x = q / INT16_MAX
    dur = nf / fs
    st = meter.loudness_stats(x)
    tp = meter.true_peak_dbtp(x)
    peak = float(np.max(np.abs(x)))
    thr = db_to_lin(SILENCE_LEVEL_DBFS) * INT16_MAX
    loud = np.flatnonzero(np.abs(q) > thr)
    lead = loud[0] / fs if loud.size else dur
    trail = (nf - 1 - loud[-1]) / fs if loud.size else dur
    nz = np.flatnonzero(q)
    zero_lead = nz[0] / fs if nz.size else dur
    zero_trail = (nf - 1 - nz[-1]) / fs if nz.size else dur
    speech = max(dur - lead - trail, 1e-9)
    span = x[loud[0]:loud[-1] + 1] if loud.size else x
    m = {
        "duration_s": round(dur, 3),
        "sample_rate": fs,
        "channels": ch,
        "bit_depth": 8 * sw,
        "riff_chunks": layout["chunks"],
        "peak_dbfs": r2(lin_to_db(peak)),
        "true_peak_dbtp": r2(tp),
        "rms_dbfs": r2(lin_to_db(float(np.sqrt(np.mean(x * x))))),
        "rms_dbfs_speech_span": r2(lin_to_db(float(np.sqrt(np.mean(span * span))))),
        "integrated_lufs": r2(st["integrated"]),
        "short_term_max_lufs": r2(st["short_term_max"]),
        "momentary_max_lufs": r2(st["momentary_max"]),
        "leading_silence_s": round(lead, 3),
        "trailing_silence_s": round(trail, 3),
        "leading_digital_zero_s": round(zero_lead, 3),
        "trailing_digital_zero_s": round(zero_trail, 3),
        "speech_span_s": round(speech, 3),
        "words": row["words"],
        "words_per_s": round(row["words"] / speech, 2),
        "full_scale_samples": int(np.count_nonzero((q >= INT16_MAX) | (q <= -INT16_MAX - 1))),
        "dc_offset_dbfs": r2(lin_to_db(abs(float(np.mean(x)))) if np.mean(x) != 0 else -200.0),
    }
    gates = []

    def gate(name, ok, value, limit):
        gates.append({"gate": name, "pass": bool(ok), "value": value, "limit": limit})

    f = layout["fmt"] or {}
    gate("format", fs == FS and sw == 2 and ch == 1 and f.get("format_tag") == 1 and f.get("block_align") == 2
         and f.get("byte_rate") == FS * 2, f"{fs} Hz/{8 * sw}-bit/{ch} ch/tag {f.get('format_tag')}",
         f"{FS} Hz/16-bit/1 ch/PCM tag 1")
    gate("riff_chunks_fmt_data_only", layout["chunks"] == ["fmt ", "data"] and layout["riff_size_ok"],
         layout["chunks"], "['fmt ', 'data'], consistent RIFF size")
    gate("duration", 0.5 < dur < MAX_DURATION_S, m["duration_s"], f"< {MAX_DURATION_S} s")
    gate("sample_peak", m["peak_dbfs"] <= PEAK_CEILING_DB, m["peak_dbfs"], f"<= {PEAK_CEILING_DB} dBFS")
    gate("true_peak", m["true_peak_dbtp"] <= PEAK_CEILING_DB, m["true_peak_dbtp"], f"<= {PEAK_CEILING_DB} dBTP")
    gate("no_clipping", m["full_scale_samples"] == 0, m["full_scale_samples"], "0 full-scale samples")
    gate("loudness_integrated", st["integrated"] is not None and abs(st["integrated"] - TARGET_LUFS) <= LOUDNESS_TOLERANCE_LU,
         m["integrated_lufs"], f"{TARGET_LUFS} +- {LOUDNESS_TOLERANCE_LU} LU")
    lo, hi = SILENCE_WINDOW_S
    gate("leading_silence", lo <= lead <= hi, m["leading_silence_s"], f"{lo}-{hi} s below {SILENCE_LEVEL_DBFS} dBFS")
    gate("trailing_silence", lo <= trail <= hi, m["trailing_silence_s"], f"{lo}-{hi} s below {SILENCE_LEVEL_DBFS} dBFS")
    gate("starts_and_ends_at_zero", int(q[0]) == 0 and int(q[-1]) == 0, [int(q[0]), int(q[-1])], "first/last sample 0")
    wlo, whi = WORDS_PER_S_WINDOW
    gate("speaking_rate", wlo <= m["words_per_s"] <= whi, m["words_per_s"], f"{wlo}-{whi} words/s (caption words / speech span)")
    gate("dc_offset", m["dc_offset_dbfs"] <= DC_LIMIT_DBFS, m["dc_offset_dbfs"], f"<= {DC_LIMIT_DBFS} dBFS")
    return {"measurements": m, "gates": gates, "pass": all(g["pass"] for g in gates)}


# --------------------------------------------------------------------------------------
# Main
# --------------------------------------------------------------------------------------
def main(argv=None) -> int:
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--model-dir", type=Path, help="folder holding the voice files (outside the repository)")
    ap.add_argument("--voice", default=DEFAULT_VOICE, choices=sorted(VOICES), help="pinned voice to use")
    ap.add_argument("--download", action="store_true", help="download + SHA-256-verify the voice into --model-dir, then exit")
    ap.add_argument("--verify-only", action="store_true", help="re-measure the WAVs in --out-dir; do not synthesize or write")
    ap.add_argument("--out-dir", type=Path, default=OUT_DIR, help="output folder (default Art/Audio/Voice)")
    args = ap.parse_args(argv)

    if args.download:
        if not args.model_dir:
            ap.error("--download needs --model-dir")
        download_models(args.model_dir, args.voice)
        verify_models(args.model_dir, args.voice)
        print("Voice files present and verified.")
        return 0

    meter = load_meter()
    print(f"HOLOSPHERE VIRTUAL narration synthesis v{GENERATOR_VERSION} (python {platform.python_version()}, "
          f"numpy {np.__version__}, scipy {scipy.__version__})")
    st = meter.selftest()
    st_ok = all(ok for _, ok, _ in st)
    print(f"  [{'PASS' if st_ok else 'FAIL'}] meter self-test from synthesize_audio.py ({sum(ok for _, ok, _ in st)}/{len(st)} checks)")
    if not st_ok:
        print("ERROR: meter self-test failed")
        return 2

    rows = parse_captions()
    out_dir = args.out_dir.resolve()
    failures: list[str] = []
    results: dict[str, dict] = {}
    infos: dict[str, dict] = {}
    gen = {"script": "Tools/Audio/synthesize_narration.py", "script_sha256_lf": script_sha256(),
           "generator_version": GENERATOR_VERSION, "python": platform.python_version(),
           "numpy": np.__version__, "scipy": scipy.__version__}

    if not args.verify_only:
        if not args.model_dir:
            ap.error("--model-dir is required (or use --verify-only)")
        try:
            from importlib.metadata import version as pkg_version
            import onnxruntime
            piper_v = pkg_version("piper-tts")
        except Exception as exc:  # noqa: BLE001
            print(f"ERROR: piper-tts is not importable in this interpreter ({exc}); see the setup notes in --help")
            return 2
        if piper_v != PIPER_TTS_VERSION:
            print(f"WARNING: piper-tts {piper_v} installed; this set was made with {PIPER_TTS_VERSION}")
        gen.update({"piper_tts": piper_v, "onnxruntime": onnxruntime.__version__})
        model_files = verify_models(args.model_dir, args.voice)
        for row in rows:
            t0 = time.perf_counter()
            q, info = render(row, args.voice, args.model_dir, meter)
            if info["quantisation_clipped_samples"]:
                failures.append(f"{row['id']}: {info['quantisation_clipped_samples']} samples clipped in quantisation")
            write_wav(out_dir / row["file"], q)
            infos[row["id"]] = info
            print(f"  rendered {row['file']} [{time.perf_counter() - t0:.1f} s]")

    for row in rows:
        p = out_dir / row["file"]
        if not p.exists():
            failures.append(f"{row['id']}: missing {p.name}")
            continue
        res = analyze(row, p, meter)
        res["sha256"] = file_sha256(p)
        results[row["id"]] = res
        m = res["measurements"]
        bad = [g for g in res["gates"] if not g["pass"]]
        failures += [f"{row['id']}: gate '{g['gate']}' failed (value {g['value']}, limit {g['limit']})" for g in bad]
        print(f"  [{'PASS' if not bad else 'FAIL'}] {row['file']:<16} {m['duration_s']:6.2f} s  I {m['integrated_lufs']:6.2f} LUFS  "
              f"RMS {m['rms_dbfs']:6.2f} dBFS  pk {m['peak_dbfs']:6.2f} dBFS  TP {m['true_peak_dbtp']:6.2f} dBTP  "
              f"lead/trail {m['leading_silence_s']:.3f}/{m['trailing_silence_s']:.3f} s  {m['words_per_s']:.2f} w/s")
    lufs = [r["measurements"]["integrated_lufs"] for r in results.values()]
    spread = (max(lufs) - min(lufs)) if lufs else None
    if spread is not None and spread > SET_SPREAD_LIMIT_LU:
        failures.append(f"set: integrated loudness spread {spread:.2f} LU > {SET_SPREAD_LIMIT_LU} LU")

    prov_path = out_dir / PROVENANCE_NAME
    if args.verify_only:
        if prov_path.exists():
            prov = json.loads(prov_path.read_text(encoding="utf-8"))
            recorded = {f["id"]: f["sha256"] for f in prov.get("files", [])}
            for rid, res in results.items():
                if recorded.get(rid) != res["sha256"]:
                    failures.append(f"{rid}: SHA-256 differs from {PROVENANCE_NAME}")
        else:
            failures.append(f"{PROVENANCE_NAME} missing")
    else:
        rel = lambda p: p.relative_to(REPO_ROOT).as_posix() if p.is_relative_to(REPO_ROOT) else p.name  # noqa: E731
        cmd = ["python", "-I", "Tools/Audio/synthesize_narration.py", "--model-dir", "<model-dir>"]
        if args.voice != DEFAULT_VOICE:
            cmd += ["--voice", args.voice]
        if args.out_dir.resolve() != OUT_DIR:
            cmd += ["--out-dir", "<out-dir>"]
        files = []
        for row in rows:
            res = results.get(row["id"])
            if res is None:
                continue
            m = res["measurements"]
            files.append({
                "id": row["id"],
                "local_file": rel(out_dir / row["file"]),
                "station": row["station"],
                "caption_text": row["caption"],
                "spoken_text": row["spoken"],
                "spoken_text_changes": row["substitutions"],
                "default_step_length_s": row["default_length_s"],
                "duration_s": m["duration_s"],
                "sample_rate": m["sample_rate"],
                "channels": m["channels"],
                "bit_depth": m["bit_depth"],
                "peak_dbfs": m["peak_dbfs"],
                "true_peak_dbtp": m["true_peak_dbtp"],
                "rms_dbfs": m["rms_dbfs"],
                "rms_dbfs_speech_span": m["rms_dbfs_speech_span"],
                "integrated_lufs": m["integrated_lufs"],
                "leading_silence_s": m["leading_silence_s"],
                "trailing_silence_s": m["trailing_silence_s"],
                "words": m["words"],
                "words_per_s": m["words_per_s"],
                "sha256": res["sha256"],
                "render": infos.get(row["id"], {}),
                "measurements": m,
                "gates": res["gates"],
                "gates_passed": res["pass"],
            })
        cfg = json.loads(model_paths(args.model_dir, args.voice)[f"{args.voice}.onnx.json"].read_text(encoding="utf-8"))
        inf = cfg.get("inference", {})
        prov = {
            "schema_version": MANIFEST_SCHEMA,
            "set_name": "HOLOSPHERE VIRTUAL guided-demonstration narration (synthetic voice)",
            "date_checked": DATE_CHECKED,
            "synthetic_voice_statement": SYNTHETIC_STATEMENT,
            "creator": "HOLOSPHERE VIRTUAL project (offline text-to-speech)",
            "license_id": "Project-Original",
            "attribution_text": f"Narration: synthetic voice generated offline with Piper {gen['piper_tts']} "
                                f"(OHF-Voice, GPL-3.0-or-later) and the {args.voice} voice (rhasspy/piper-voices, MIT; "
                                "trained on the CC0 Nabu Casa voice dataset). Attribution is a courtesy, not a requirement.",
            "engine": {
                "name": "Piper", "package": "piper-tts", "version": gen["piper_tts"],
                "source_url": "https://github.com/OHF-Voice/piper1-gpl", "license_id": "GPL-3.0-or-later",
                "runtime": f"onnxruntime {gen['onnxruntime']} (CPUExecutionProvider, 1 thread, seeded per file)",
                "phonemizer": "eSpeak NG bundled in piper-tts (voice 'en-us')",
                "network_use": "None during synthesis. Network is used only by --download, which fetches the pinned files.",
            },
            "model": {
                "voice": args.voice,
                "speaker": VOICES[args.voice]["speaker"],
                "language": cfg.get("language", {}).get("code"),
                "quality": cfg.get("audio", {}).get("quality"),
                "model_sample_rate": cfg.get("audio", {}).get("sample_rate"),
                "piper_training_version": cfg.get("piper_version"),
                "source_repo": f"https://huggingface.co/{PIPER_VOICES_REPO}",
                "revision": PIPER_VOICES_REVISION,
                "files": model_files,
                "dataset": {"name": cfg.get("dataset"), "url": "https://github.com/OHF-Voice/voice-datasets",
                            "license_id": "CC0-1.0"},
                "base_model": {"name": "nl_BE-rdh-medium", "dataset_url": "https://github.com/r-dh/dutch-vl-tts",
                               "license_id": "CC0-1.0"},
                "inference": {"length_scale": LENGTH_SCALE, "noise_scale": inf.get("noise_scale"),
                              "noise_w": inf.get("noise_w"), "source": "noise values are the voice's own defaults (.onnx.json)"},
                "why_this_voice": WHY_THIS_VOICE,
            },
            "voices_evaluated": [
                {"voice": v, "used": v == args.voice,
                 "files": [{"file": local, "source_url": hf_url(v, key), "bytes": size, "sha256": sha}
                           for key, (local, size, sha) in VOICES[v]["files"].items()]}
                for v in sorted(VOICES)],
            "licences": LICENCE_EVIDENCE,
            "rejected_candidates": REJECTED_CANDIDATES,
            "pronunciation_substitutions": [{"from": p.replace(r"\b", ""), "to": r, "reason": w} for p, r, w in SUBSTITUTIONS],
            "processing": {
                "sentence_pause_s": SENTENCE_PAUSE_S,
                "sentence_edge_trim": f"10 ms RMS envelope below {TRIM_THRESHOLD_DB} dB re max, {TRIM_MARGIN_S * 1000:.0f} ms margin, "
                                      f"{EDGE_FADE_S * 1000:.0f} ms raised-cosine fades",
                "resampling": f"scipy.signal.resample_poly {cfg.get('audio', {}).get('sample_rate')} -> {FS} Hz",
                "high_pass": f"{HIGHPASS_HZ:.0f} Hz 2nd-order Butterworth, zero-phase",
                "padding_s": PAD_S,
                "loudness_target": f"{TARGET_LUFS} LUFS integrated +- {LOUDNESS_TOLERANCE_LU} LU",
                "peak_ceiling": f"{PEAK_CEILING_DB} dBFS sample peak and {PEAK_CEILING_DB} dBTP true peak; look-ahead limiter "
                                f"({LIMITER_LOOKAHEAD_S * 1000:.0f} ms / {LIMITER_RELEASE_S * 1000:.0f} ms release) engages above "
                                f"{LIMITER_THRESHOLD_DBTP} dBTP; per-file gain reduction recorded under render",
                "dither": "TPDF +-1 LSB inside the speech span only (padding stays digital zero), seeded per file",
                "format": "RIFF/WAVE, PCM 16-bit, mono, 48 kHz, chunks 'fmt ' + 'data' only",
            },
            "loudness_method": "ITU-R BS.1770-4 K-weighting (48 kHz coefficients), 400 ms blocks, 75 % overlap, absolute gate "
                               "-70 LUFS, relative gate -10 LU (meter and self-test from Tools/Audio/synthesize_audio.py). Mono "
                               "files are measured as one channel (the same file on two speakers reads ~3 LU higher). "
                               "rms_dbfs is the plain RMS of the whole file re a full-scale square wave (a full-scale sine "
                               "reads -3.01 dBFS); rms_dbfs_speech_span excludes the leading and trailing silence.",
            "reproducibility": "Bit-identical on re-run with the same voice files, piper-tts, onnxruntime, numpy and scipy "
                               "versions on the same CPU instruction set. Other onnxruntime builds or CPUs may change "
                               "low-order bits (the gates still apply).",
            "generation_command": " ".join(cmd),
            "setup_commands": [
                "python -m venv <venv>",
                f"<venv>/Scripts/python -m pip install piper-tts=={PIPER_TTS_VERSION} scipy=={scipy.__version__}",
                "<venv>/Scripts/python -I Tools/Audio/synthesize_narration.py --download --model-dir <model-dir>",
            ],
            "generator": gen,
            "files": files,
            "summary": {"files": len(files), "integrated_lufs_spread_lu": r2(spread), "failures": failures,
                        "all_passed": not failures},
        }
        write_json(prov_path, prov)
        print(f"Wrote {rel(prov_path)}")

    if spread is not None:
        print(f"Files: {len(results)}  loudness spread: {spread:.2f} LU")
    if failures:
        print("GATE FAILURES:")
        for f in failures:
            print(f"  - {f}")
        return 1
    print("All gates passed.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
