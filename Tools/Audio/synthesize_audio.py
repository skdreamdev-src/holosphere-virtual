#!/usr/bin/env python3
"""HOLOSPHERE VIRTUAL - deterministic procedural audio synthesis.

Generates the project's original sound set (ambience beds, equipment cues, UI cues and
two ambient music themes) from code only. No recorded or downloaded samples, no voice,
no imitation of existing works.

Every cue is rendered from a fixed seed derived from its ID, so the output is
byte-identical when re-run with the same Python / NumPy / SciPy versions. After writing,
the script re-reads every WAV and measures it (ITU-R BS.1770-4 loudness, 4x-oversampled
true peak, DC offset, clipping, loop-seam continuity). It exits non-zero if any file
violates its gate.

Usage (from the repository root):
    python Tools/Audio/synthesize_audio.py                 # regenerate + verify everything
    python Tools/Audio/synthesize_audio.py --verify-only   # re-measure existing files only
    python Tools/Audio/synthesize_audio.py --selftest      # loudness-meter self-test only
    python Tools/Audio/synthesize_audio.py --only HV_AUD_UI_Select,HV_AUD_UI_Error

Outputs (relative to the repository root):
    Art/Audio/<Category>/<ID>.wav          48 kHz 16-bit PCM
    Art/Audio/<Category>/<ID>.json         per-file provenance manifest
    Art/Audio/audio_manifest.json          combined manifest
    Art/Audio/loudness_report.json         measurements + gate results
    Documentation/Audio/AUDIO_SET.md       generated tables between BEGIN/END GENERATED markers
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
import platform
import sys
import time
import wave
from dataclasses import dataclass, field
from pathlib import Path
from typing import Callable

import numpy as np
import scipy
from scipy import signal as sps

# --------------------------------------------------------------------------------------
# Constants
# --------------------------------------------------------------------------------------
FS = 48_000
INT16_MAX = 32767
LSB = 1.0 / INT16_MAX
NYQ_GUARD = 18_000.0  # no synthesized partial may exceed this (aliasing guard)

SCRIPT_PATH = Path(__file__).resolve()
REPO_ROOT = SCRIPT_PATH.parents[2]
ART_DIR = REPO_ROOT / "Art" / "Audio"
DOC_PATH = REPO_ROOT / "Documentation" / "Audio" / "AUDIO_SET.md"

GENERATOR_VERSION = "1.0.0"
# Date the licence status of this generated set was verified. Fixed (not "now") so that
# re-running the generator is idempotent. Update deliberately when re-verifying.
PROVENANCE_DATE_UTC = "2026-12-01T00:00:00Z"
CREATOR = "HOLOSPHERE VIRTUAL project (procedural synthesis)"
LICENSE_ID = "Project-Original"
MANIFEST_SCHEMA = "1.0.0"

# Gates
TRUE_PEAK_CEILING_DBTP = -3.0
DC_LIMIT_DBFS = -80.0
LOUDNESS_TOLERANCE_LU = 0.5
MAX_TOTAL_BYTES = 60_000_000
SEAM_CLICK_LIMIT_DB = 3.0      # seam-window HF energy vs 99th percentile of all windows
SEAM_LSD_FACTOR = 1.25         # seam spectral distance vs max of reference positions
MAINS_DRONE_LIMIT_DB = 10.0    # mean power within +-1 Hz of 50/60/100/120 Hz vs 5-15 Hz neighbourhood
HF_LIMIT_DB = -40.0            # energy above 18 kHz relative to total (aliasing / buzz)
BOUNDARY_LIMIT_LSB = 1         # one-shots must start and end at digital silence
TAIL_TRIM_DB = -50.0           # one-shots are trimmed where the 20 ms RMS envelope falls below this (re peak)
NATURAL_TAIL_LIMIT_DB = -40.0  # envelope where the final fade starts must already be this far down (no chopped rings)

CATEGORY_RULES = {
    "Ambience": {"channels": 1, "target_window": (-38.0, -30.0)},
    "Equipment": {"channels": 1, "target_window": (-40.0, -22.0)},
    "UI": {"channels": 1, "target_window": (-40.0, -24.0)},
    "Music": {"channels": 2, "target_window": (-34.0, -26.0)},
}
# (min_s, max_s) duration windows
DURATION_RULES = {
    ("Ambience", True): (20.0, 40.0),
    ("Equipment", True): (8.0, 40.0),
    ("Equipment", False): (0.05, 5.0),
    ("UI", False): (0.05, 1.5),
    ("Music", True): (60.0, 120.0),
}


# --------------------------------------------------------------------------------------
# Small utilities
# --------------------------------------------------------------------------------------
def n_of(seconds: float) -> int:
    return int(round(seconds * FS))


def seed_for(cue_id: str) -> int:
    """Stable per-cue seed: first 4 bytes of SHA-256(ID), big-endian."""
    return int.from_bytes(hashlib.sha256(cue_id.encode("ascii")).digest()[:4], "big")


_PC = {"C": -9, "C#": -8, "Db": -8, "D": -7, "D#": -6, "Eb": -6, "E": -5, "F": -4,
       "F#": -3, "Gb": -3, "G": -2, "G#": -1, "Ab": -1, "A": 0, "A#": 1, "Bb": 1, "B": 2}


def hz(note: str) -> float:
    """Equal-tempered frequency, A4 = 440 Hz. e.g. hz('F#5')."""
    pc, octave = note[:-1], int(note[-1])
    return 440.0 * 2.0 ** ((_PC[pc] + (octave - 4) * 12) / 12.0)


def rms(x: np.ndarray) -> float:
    return float(np.sqrt(np.mean(np.square(x))))


def unit(x: np.ndarray) -> np.ndarray:
    r = rms(x)
    return x / r if r > 0 else x


def db(v: float) -> float:
    return 10.0 ** (v / 20.0)


def rc_ramp(n: int) -> np.ndarray:
    """Raised-cosine ramp 0 -> ~1 over n samples; ramp[0] == 0 exactly."""
    if n <= 0:
        return np.ones(0)
    return 0.5 - 0.5 * np.cos(np.pi * np.arange(n) / n)


def ease(x) -> np.ndarray:
    x = np.clip(x, 0.0, 1.0)
    return 0.5 - 0.5 * np.cos(np.pi * x)


def hz_loop(f: float, n: int) -> float:
    """Quantise a frequency to an integer number of cycles per loop of n samples."""
    return max(1, round(f * n / FS)) * FS / n


def pan_gains(p: float) -> tuple[float, float]:
    a = (np.clip(p, -1.0, 1.0) + 1.0) * np.pi / 4.0
    return float(np.cos(a)), float(np.sin(a))


def env_ahd(n: int, attack: float, hold: float, tau: float, t0: float = 0.0) -> np.ndarray:
    """Raised-cosine attack, hold, exponential decay (all seconds), starting at t0."""
    t = np.arange(n) / FS - t0
    e = np.zeros(n)
    e[t >= 0] = 1.0
    a = (t >= 0) & (t < attack)
    e[a] = ease(t[a] / attack)
    d = t > attack + hold
    e[d] = np.exp(-(t[d] - attack - hold) / tau)
    return e


def place(buf: np.ndarray, t: float, sig: np.ndarray, gain: float = 1.0) -> None:
    """Add sig into a one-shot buffer at time t (truncates at the end)."""
    s = n_of(t)
    e = min(buf.shape[-1], s + sig.shape[-1])
    if e > s:
        buf[..., s:e] += gain * sig[..., : e - s]


def add_wrapped(buf: np.ndarray, start: int, sig: np.ndarray, gain: float = 1.0) -> None:
    """Add sig into a circular (loop) buffer starting at sample `start`, wrapping around."""
    n = buf.shape[-1]
    m = sig.shape[-1]
    pos = start % n
    i = 0
    while i < m:
        take = min(m - i, n - pos)
        buf[..., pos:pos + take] += gain * sig[..., i:i + take]
        i += take
        pos = 0


def spaced_times(rng: np.random.Generator, count: int, span: float, min_gap: float) -> np.ndarray:
    """`count` sorted event times in [0, span) with a minimum circular gap."""
    for _ in range(10_000):
        ts = np.sort(rng.uniform(0.0, span, count))
        gaps = np.diff(np.concatenate([ts, [ts[0] + span]]))
        if gaps.min() >= min_gap:
            return ts
    raise RuntimeError("spaced_times: could not place events")


# --------------------------------------------------------------------------------------
# Spectral shapes, noise, LFOs, filters
# --------------------------------------------------------------------------------------
def _fs(f):
    return np.maximum(f, 1e-3)


def tilt(f, power_slope: float, ref: float = 1000.0):
    """Amplitude shape for a power spectrum ~ f^power_slope (pink = -1)."""
    return (_fs(f) / ref) ** (power_slope / 2.0)


def hp(f, fc: float, order: int = 2):
    return 1.0 / np.sqrt(1.0 + (fc / _fs(f)) ** (2 * order))


def lp(f, fc: float, order: int = 2):
    return 1.0 / np.sqrt(1.0 + (f / fc) ** (2 * order))


def bump(f, f0, width_oct: float):
    """Log-Gaussian band (width in octaves, 1 sigma)."""
    return np.exp(-0.5 * (np.log2(_fs(f) / f0) / width_oct) ** 2)


def gauss_hz(f, f0: float, sigma: float):
    return np.exp(-0.5 * ((f - f0) / sigma) ** 2)


def shaped_noise(rng: np.random.Generator, n: int, shape: Callable) -> np.ndarray:
    """Gaussian noise with magnitude spectrum shape(f), generated in the frequency domain.

    The result is exactly periodic in n samples (seamless when looped), zero-mean, unit RMS.
    """
    m = n // 2 + 1
    spec = rng.standard_normal(m) + 1j * rng.standard_normal(m)
    f = np.fft.rfftfreq(n, 1.0 / FS)
    spec *= shape(f)
    spec[0] = 0.0
    if n % 2 == 0:
        spec[-1] = spec[-1].real
    return unit(np.fft.irfft(spec, n))


def spectral_filter(x: np.ndarray, shape: Callable) -> np.ndarray:
    """Zero-phase circular filter (exact for loops) along the last axis."""
    n = x.shape[-1]
    f = np.fft.rfftfreq(n, 1.0 / FS)
    return np.fft.irfft(np.fft.rfft(x, axis=-1) * shape(f), n, axis=-1)


def periodic_lfo(rng: np.random.Generator, n: int, k_lo: int, k_hi: int, slope: float = 1.0) -> np.ndarray:
    """Smooth zero-mean modulation that completes k_lo..k_hi whole cycles per n samples. Range [-1, 1]."""
    ph = np.arange(n) * (2.0 * np.pi / n)
    out = np.zeros(n)
    for k in range(k_lo, k_hi + 1):
        out += rng.uniform(0.4, 1.0) / k ** slope * np.sin(k * ph + rng.uniform(0.0, 2.0 * np.pi))
    return out / np.max(np.abs(out))


def smooth_noise(rng: np.random.Generator, n: int, fc: float) -> np.ndarray:
    """Low-passed random modulation, unit peak (one-shots only)."""
    sos = sps.butter(2, fc, "lowpass", fs=FS, output="sos")
    x = sps.sosfilt(sos, rng.standard_normal(n + n_of(0.5)))[n_of(0.5):]
    return x / np.max(np.abs(x))


def tv_filter(x: np.ndarray, gain_fn: Callable, frame: int = 2048, hop: int = 512) -> np.ndarray:
    """Time-varying zero-phase filter via STFT overlap-add (sqrt-Hann, 75 % overlap).

    gain_fn(t_frame_centres[:, None], freqs[None, :]) -> magnitude gains. Gains are smooth in
    time, and overlapping frames interpolate between them, so there is no zipper noise.
    """
    n = x.size
    win = np.sqrt(0.5 - 0.5 * np.cos(2.0 * np.pi * np.arange(frame) / frame))
    xp = np.concatenate([np.zeros(frame), x, np.zeros(frame + hop)])
    n_frames = (xp.size - frame) // hop + 1
    starts = np.arange(n_frames) * hop
    frames = xp[starts[:, None] + np.arange(frame)[None, :]] * win
    spec = np.fft.rfft(frames, axis=1)
    f = np.fft.rfftfreq(frame, 1.0 / FS)
    tc = (starts + frame / 2 - frame) / FS
    y = np.fft.irfft(spec * gain_fn(tc[:, None], f[None, :]), n=frame, axis=1) * win
    out = np.zeros(xp.size)
    for i, s in enumerate(starts):
        out[s:s + frame] += y[i]
    return out[frame:frame + n] / 2.0  # sum of periodic Hann at 75 % overlap == 2


def tv_bandpass(x: np.ndarray, fc_fn: Callable, width_oct: float) -> np.ndarray:
    return tv_filter(x, lambda tc, f: bump(f, fc_fn(tc), width_oct))


def sos_lowpass(x: np.ndarray, fc: float, order: int = 2) -> np.ndarray:
    return sps.sosfilt(sps.butter(order, fc, "lowpass", fs=FS, output="sos"), x, axis=-1)


# --------------------------------------------------------------------------------------
# Oscillators and voices (additive synthesis: band-limited by construction)
# --------------------------------------------------------------------------------------
# (ratio, amplitude, decay-time scale)
GLASS = ((1.0, 1.0, 1.0), (2.0, 0.20, 0.55), (3.0, 0.06, 0.35), (4.07, 0.03, 0.22))  # cyan: clean, glassy
WARM = ((1.0, 1.0, 1.0), (2.0, 0.50, 0.80), (3.0, 0.26, 0.60), (4.0, 0.13, 0.45),
        (5.0, 0.065, 0.35), (6.0, 0.03, 0.28))                                         # amber: warmer, rounder
SOFT = ((1.0, 1.0, 1.0), (2.0, 0.28, 0.60), (3.0, 0.10, 0.40))                          # error/body: muted
PURE = ((1.0, 1.0, 1.0), (2.0, 0.10, 0.50))
FELT = ((1.0, 1.0, 1.0), (2.0, 0.16, 0.50), (3.0, 0.04, 0.35))                          # music: no click
ERR = ((1.0, 1.0, 1.0), (2.0, 0.18, 0.60))                                               # error dyads: few partials, low roughness


def harmonic(f, partials, bright=None, phase0: float = 0.0) -> np.ndarray:
    """Phase-locked additive tone; f is a per-sample fundamental frequency array (Hz)."""
    f = np.asarray(f, dtype=np.float64)
    ph = 2.0 * np.pi * (np.cumsum(f) - f[0]) / FS + phase0
    out = np.zeros_like(f)
    fmax = float(f.max())
    for ratio, amp in partials:
        if fmax * ratio > NYQ_GUARD:
            continue
        w = amp if bright is None else amp * np.power(bright, ratio - 1.0)
        out += w * np.sin(ratio * ph)
    return out


def mallet(f0: float, tau: float, partials=GLASS, attack: float = 0.004, dur: float | None = None,
           glide_st: float = 0.0, glide_s: float = 0.1) -> np.ndarray:
    """Struck/plucked tone: raised-cosine attack, per-partial exponential decay (higher partials faster)."""
    if dur is None:
        dur = attack + 7.0 * tau  # ~ -60 dB
    n = n_of(dur)
    t = np.arange(n) / FS
    fm = 2.0 ** (glide_st / 12.0 * ease(t / glide_s)) if glide_st else np.ones(n)
    f = f0 * fm
    ph = 2.0 * np.pi * (np.cumsum(f) - f[0]) / FS
    out = np.zeros(n)
    for ratio, amp, ts in partials:
        if f0 * ratio * float(fm.max()) > NYQ_GUARD:
            continue
        out += amp * np.exp(-t / (tau * ts)) * np.sin(ratio * ph)
    na = max(1, n_of(attack))
    out[:na] *= rc_ramp(na)
    nf = min(n_of(0.01), n // 4)
    out[n - nf:] *= rc_ramp(nf)[::-1]
    return out


def grain(f0: float, dur: float, second: float = 0.0) -> np.ndarray:
    """Hann-windowed sine grain (no attack transient)."""
    m = n_of(dur)
    t = np.arange(m) / FS
    return (np.sin(2 * np.pi * f0 * t) + second * np.sin(4 * np.pi * f0 * t)) * np.hanning(m)


def noise_burst(rng: np.random.Generator, dur: float, shape: Callable) -> np.ndarray:
    m = n_of(dur)
    return shaped_noise(rng, max(m, 64), shape)[:m] * np.hanning(m)


# --------------------------------------------------------------------------------------
# Reverb: synthetic decaying-noise impulse response with frequency-dependent decay
# --------------------------------------------------------------------------------------
def make_ir(rng: np.random.Generator, rt_low: float, rt_high: float, length: float,
            predelay: float = 0.010, channels: int = 1, early: bool = True) -> np.ndarray:
    """Energy-normalised IR. RT60 interpolates geometrically from rt_low (125 Hz) to rt_high (8 kHz)."""
    n = n_of(length)
    t = np.arange(n) / FS
    f = np.fft.rfftfreq(n, 1.0 / FS)
    centres = np.array([125.0, 500.0, 2000.0, 8000.0])
    rts = rt_low * (rt_high / rt_low) ** (np.arange(4) / 3.0)
    lf, lc = np.log2(np.maximum(f, 1.0)), np.log2(centres)
    weights = []
    for i in range(4):  # triangular weights in log-frequency (partition of unity)
        w = np.zeros_like(f)
        if i == 0:
            w[lf <= lc[0]] = 1.0
        if i == 3:
            w[lf >= lc[3]] = 1.0
        if i > 0:
            m = (lf > lc[i - 1]) & (lf <= lc[i])
            w[m] = (lf[m] - lc[i - 1]) / (lc[i] - lc[i - 1])
        if i < 3:
            m = (lf > lc[i]) & (lf < lc[i + 1])
            w[m] = (lc[i + 1] - lf[m]) / (lc[i + 1] - lc[i])
        weights.append(w)
    pd = n_of(predelay)
    out = np.zeros((channels, n))
    for ch in range(channels):
        spec = np.fft.rfft(rng.standard_normal(n))
        ir = np.zeros(n)
        for w, rt in zip(weights, rts):
            ir += np.fft.irfft(spec * w, n) * np.exp(-6.907755 * t / rt)  # -60 dB at t = rt
        na = n_of(0.005)
        ir[:na] *= rc_ramp(na)
        if early:
            blip = np.hanning(24)
            for k in range(6):
                d = n_of(rng.uniform(0.003, 0.030))
                ir[d:d + 24] += 2.5 * 0.75 ** k * rng.choice([-1.0, 1.0]) * blip
        nf = n // 20
        ir[n - nf:] *= rc_ramp(nf)[::-1]
        ir = np.concatenate([np.zeros(pd), ir])[:n]
        out[ch] = ir / np.sqrt(np.sum(ir * ir))
    return out


def reverb_oneshot(x: np.ndarray, ir: np.ndarray, wet: float) -> np.ndarray:
    """Mono one-shot reverb; output keeps the input length (tail room is part of the cue length)."""
    x = np.asarray(x).reshape(-1)
    return x + wet * sps.fftconvolve(x, ir[0])[: x.size]


def reverb_loop(x: np.ndarray, ir: np.ndarray, wet: float, dry: float = 1.0) -> np.ndarray:
    """Circular convolution: the reverb tail of the loop end wraps into its start (seamless)."""
    x = np.atleast_2d(x)
    n = x.shape[1]
    assert ir.shape[1] < n, "IR must be shorter than the loop"
    h = np.fft.rfft(ir, n=n, axis=1)
    if x.shape[0] == 2 and ir.shape[0] == 2:
        src = np.stack([0.75 * x[0] + 0.25 * x[1], 0.25 * x[0] + 0.75 * x[1]])
    else:
        src = x
    wet_sig = np.fft.irfft(np.fft.rfft(src, axis=1) * h, n, axis=1)
    return dry * x + wet * wet_sig


# --------------------------------------------------------------------------------------
# Loudness (ITU-R BS.1770-4 / EBU Tech 3341-3342), true peak, signal checks
# --------------------------------------------------------------------------------------
# K-weighting at 48 kHz, coefficients from ITU-R BS.1770-4 Annex 1 (pre-filter, RLB filter).
K_SOS_48K = np.array([
    [1.53512485958697, -2.69169618940638, 1.19839281085285, 1.0, -1.69065929318241, 0.73248077421585],
    [1.0, -2.0, 1.0, 1.0, -1.99004745483398, 0.99007225036621],
])


def _lufs(ms: float) -> float:
    return -0.691 + 10.0 * math.log10(ms) if ms > 0 else -math.inf


def _window_max(p: np.ndarray, win: int, hop: int = 480) -> float:
    """Max mean-square over sliding windows (10 ms hop) with zero padding on both sides."""
    s = np.concatenate([np.zeros(win), p, np.zeros(win)])
    c = np.concatenate([[0.0], np.cumsum(s)])
    st = np.arange(0, s.size - win + 1, hop)
    return _lufs(float(((c[st + win] - c[st]) / win).max()))


def loudness_stats(x: np.ndarray) -> dict:
    """Integrated (gated), momentary max (400 ms) and short-term max (3 s) loudness in LUFS.

    Channel weights are 1.0 (mono, L, R). Integrated loudness follows BS.1770-4 2.8:
    400 ms blocks, 75 % overlap, absolute gate -70 LUFS, relative gate -10 LU. Returns None
    for integrated if the signal is shorter than one 400 ms block.
    """
    x = np.atleast_2d(np.asarray(x, dtype=np.float64))
    n = x.shape[1]
    tail = n_of(0.5)
    y = sps.sosfilt(K_SOS_48K, np.concatenate([x, np.zeros((x.shape[0], tail))], axis=1), axis=1)
    p_full = np.sum(y * y, axis=0)
    p = p_full[:n]
    win, hop = n_of(0.4), n_of(0.1)
    integrated = None
    if n >= win:
        c = np.concatenate([[0.0], np.cumsum(p)])
        st = np.arange(0, n - win + 1, hop)
        z = (c[st + win] - c[st]) / win
        with np.errstate(divide="ignore"):
            lk = -0.691 + 10.0 * np.log10(z)
        gate_abs = lk > -70.0
        if gate_abs.any():
            gamma_r = _lufs(float(z[gate_abs].mean())) - 10.0
            gate = gate_abs & (lk > gamma_r)
            integrated = _lufs(float(z[gate].mean()))
        else:
            integrated = -math.inf
    return {
        "integrated": integrated,
        "momentary_max": _window_max(p_full, n_of(0.4)),
        "short_term_max": _window_max(p_full, n_of(3.0)),
    }


def true_peak_dbtp(x: np.ndarray, circular: bool = False) -> float:
    """True-peak estimate: 4x polyphase oversampling (BS.1770-4 Annex 2 approach)."""
    x = np.atleast_2d(np.asarray(x, dtype=np.float64))
    if circular:
        x = np.concatenate([x[:, -64:], x, x[:, :64]], axis=1)
    up = sps.resample_poly(x, 4, 1, axis=1)
    pk = float(np.max(np.abs(up)))
    return 20.0 * math.log10(pk) if pk > 0 else -math.inf


def seam_checks(x: np.ndarray) -> dict:
    """Loop-seam continuity: sample jump, HF click energy and spectral continuity at end->start."""
    x = np.atleast_2d(np.asarray(x, dtype=np.float64))
    n = x.shape[1]
    jump = float(np.max(np.abs(x[:, 0] - x[:, -1])))
    jump_ref = max(float(np.percentile(np.abs(np.diff(x, axis=1)), 99.9)), 3 * LSB)
    # HF click detector: circular second difference energy in 5 ms windows, one centred on the seam
    e = x - 2.0 * np.roll(x, 1, axis=1) + np.roll(x, 2, axis=1)
    energy = np.sum(e * e, axis=0)
    w = 240
    rolled = np.roll(energy, w // 2)
    wins = rolled[: (n // w) * w].reshape(-1, w).sum(axis=1)
    ref = float(np.percentile(wins[1:], 99))
    click_db = 10.0 * math.log10(max(wins[0], 1e-30) / max(ref, 1e-30))
    # Spectral continuity: log-spectral distance between the 2048 samples before and after a
    # boundary, at the seam versus at 128 reference positions inside the loop.
    mono = x.mean(axis=0)
    frame = 2048
    win = np.hanning(frame)
    f = np.fft.rfftfreq(frame, 1.0 / FS)
    band = (f >= 40.0) & (f <= 16000.0)

    def lsd(i: int) -> float:
        a = mono[(i + np.arange(-frame, 0)) % n] * win
        b = mono[(i + np.arange(0, frame)) % n] * win
        la = 20.0 * np.log10(np.abs(np.fft.rfft(a))[band] + 1e-9)
        lb = 20.0 * np.log10(np.abs(np.fft.rfft(b))[band] + 1e-9)
        return float(np.sqrt(np.mean((la - lb) ** 2)))

    positions = np.arange(1, 129) * (n // 129)
    ref_lsd = max(lsd(int(i)) for i in positions)
    seam_lsd = lsd(0)
    return {
        "jump": jump, "jump_ref": jump_ref, "jump_ok": jump <= jump_ref,
        "click_db": click_db, "click_ok": click_db <= SEAM_CLICK_LIMIT_DB,
        "lsd_db": seam_lsd, "lsd_ref_db": ref_lsd, "lsd_ok": seam_lsd <= SEAM_LSD_FACTOR * ref_lsd,
    }


def mains_drone_db(x: np.ndarray) -> float:
    """Worst mains-drone prominence: mean power within +-1 Hz of 50/60/100/120 Hz relative to the mean
    power 5-15 Hz away (dB). Band means, not single bins: loops are periodic, so every FFT bin is a
    steady sinusoid and single-bin outliers of shaped noise are not audible tones."""
    m = np.atleast_2d(x).mean(axis=0)
    s = np.abs(np.fft.rfft(m * np.hanning(m.size))) ** 2
    f = np.fft.rfftfreq(m.size, 1.0 / FS)
    worst = -math.inf
    for f0 in (50.0, 60.0, 100.0, 120.0):
        b = np.abs(f - f0) <= 1.0
        nb = (np.abs(f - f0) >= 5.0) & (np.abs(f - f0) <= 15.0)
        worst = max(worst, 10.0 * math.log10(max(s[b].mean(), 1e-30) / max(s[nb].mean(), 1e-30)))
    return worst


def spectrum_info(x: np.ndarray) -> tuple[float, float]:
    """(energy above 18 kHz relative to total in dB, spectral centroid in Hz)."""
    m = np.atleast_2d(x).mean(axis=0)
    s = np.abs(np.fft.rfft(m * np.hanning(m.size))) ** 2
    f = np.fft.rfftfreq(m.size, 1.0 / FS)
    tot = float(s.sum())
    if tot <= 0:
        return -math.inf, 0.0
    hf = float(s[f >= 18000.0].sum())
    return (10.0 * math.log10(hf / tot) if hf > 0 else -200.0), float((f * s).sum() / tot)


# --------------------------------------------------------------------------------------
# Mastering: DC removal, fades, normalisation, dither, WAV I/O
# --------------------------------------------------------------------------------------
def rms_envelope(x: np.ndarray, win_s: float = 0.02) -> np.ndarray:
    """Centred sliding RMS (all channels pooled)."""
    p = np.mean(np.square(np.atleast_2d(x)), axis=0)
    w = max(1, n_of(win_s))
    return np.sqrt(np.maximum(np.convolve(p, np.ones(w) / w, mode="same"), 0.0))


def finalize_oneshot(x: np.ndarray) -> np.ndarray:
    """High-pass 20 Hz, trim the tail where it has decayed to TAIL_TRIM_DB, 40 ms raised-cosine
    fade-out, 1 ms fade-in, then exact DC removal that keeps both endpoints at zero."""
    x = np.atleast_2d(np.asarray(x, dtype=np.float64)).copy()
    x = sps.sosfilt(sps.butter(2, 20.0, "highpass", fs=FS, output="sos"), x, axis=1)
    env = rms_envelope(x)
    above = np.flatnonzero(env >= env.max() * db(TAIL_TRIM_DB))
    end = min(x.shape[1], int(above[-1]) + n_of(0.02))
    x = x[:, :end]
    ni = n_of(0.001)
    x[:, :ni] *= rc_ramp(ni)
    no = min(n_of(0.04), end // 4)
    x[:, -no:] *= rc_ramp(no)[::-1]
    w = np.hanning(x.shape[1])  # zero at both ends: removes DC without moving the endpoints
    x -= (x.sum(axis=1, keepdims=True) / w.sum()) * w
    return x


def finalize_loop(x: np.ndarray) -> np.ndarray:
    x = spectral_filter(np.atleast_2d(np.asarray(x, dtype=np.float64)), lambda f: hp(f, 20.0, 2))
    return x - x.mean(axis=1, keepdims=True)


def measure_for_target(x: np.ndarray, measure: str) -> float:
    return loudness_stats(x)[measure]


def normalize(x: np.ndarray, measure: str, target: float) -> np.ndarray:
    for _ in range(4):
        g = target - measure_for_target(x, measure)
        x = x * db(g)
        if abs(g) < 0.005:
            break
    return x


def quantize(x: np.ndarray, rng: np.random.Generator, oneshot: bool) -> tuple[np.ndarray, int]:
    """TPDF dither (+-1 LSB) and round to int16. One-shots keep exact digital silence outside the sound."""
    d = rng.random(x.shape) - rng.random(x.shape)
    if oneshot:
        active = np.flatnonzero(np.any(np.abs(x) * INT16_MAX >= 0.5, axis=0))
        mask = np.zeros(x.shape[1])
        if active.size:
            mask[active[0]:active[-1] + 1] = 1.0
        d *= mask
    q = np.round(x * INT16_MAX + d)
    clipped = int(np.count_nonzero((q > INT16_MAX) | (q < -INT16_MAX - 1)))
    return np.clip(q, -INT16_MAX - 1, INT16_MAX).astype(np.int16), clipped


def write_wav(path: Path, q: np.ndarray) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(path), "wb") as w:
        w.setnchannels(q.shape[0])
        w.setsampwidth(2)
        w.setframerate(FS)
        w.writeframes(np.ascontiguousarray(q.T).astype("<i2").tobytes())


def read_wav(path: Path) -> tuple[np.ndarray, int, int]:
    with wave.open(str(path), "rb") as w:
        ch, sw, fs, nf = w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes()
        raw = w.readframes(nf)
    if sw != 2:
        raise ValueError(f"{path.name}: expected 16-bit PCM, got {8 * sw}-bit")
    return np.frombuffer(raw, dtype="<i2").reshape(-1, ch).T.copy(), fs, sw


# --------------------------------------------------------------------------------------
# AMBIENCE (mono loops; every component is periodic in the loop length)
# --------------------------------------------------------------------------------------
def amb_room_tone(rng):
    n = n_of(30.0)
    base = shaped_noise(rng, n, lambda f: tilt(f, -0.9) * hp(f, 28, 2) * lp(f, 5000, 3)
                        * (1 + 0.6 * bump(f, 120, 0.35) + 0.4 * bump(f, 240, 0.3) + 0.25 * bump(f, 900, 0.5)))
    air = shaped_noise(rng, n, lambda f: hp(f, 2500, 2) * lp(f, 8000, 4))
    x = base * (1 + 0.08 * periodic_lfo(rng, n, 1, 4)) + db(-26) * air * (1 + 0.2 * periodic_lfo(rng, n, 1, 6))
    return reverb_loop(x, make_ir(rng, 0.55, 0.25, 1.2, predelay=0.006), 0.25)


def amb_hvac(rng):
    n = n_of(32.0)
    airflow = shaped_noise(rng, n, lambda f: bump(f, 420, 1.4) * hp(f, 50, 2) * lp(f, 4500, 3))
    rumble = shaped_noise(rng, n, lambda f: hp(f, 28, 2) * lp(f, 130, 3))
    hiss = shaped_noise(rng, n, lambda f: bump(f, 3000, 0.8) * lp(f, 8000, 2))
    # Fan blade-pass partials as narrowband noise (not pure tones), away from mains frequencies.
    fan = shaped_noise(rng, n, lambda f: gauss_hz(f, 93.5, 0.25) + 0.5 * gauss_hz(f, 187.0, 0.35))
    turb = 1 + 0.16 * periodic_lfo(rng, n, 3, 40, slope=0.6)  # turbulence up to 1.25 Hz
    swell = 1 + 0.10 * periodic_lfo(rng, n, 1, 3)
    x = swell * (airflow * turb + db(-5) * rumble + db(-23) * hiss * turb) + db(-27) * fan
    return reverb_loop(x, make_ir(rng, 0.9, 0.35, 1.8), 0.2)


def amb_equipment_hum(rng):
    """Distant equipment: 71 Hz harmonic family (not mains-related), each partial a slowly
    beating narrowband component, energy weighted to the 2nd-3rd harmonics, then 'distance'."""
    n = n_of(24.0)
    f0 = 71.0
    amps = (0.45, 1.0, 0.55, 0.32, 0.18, 0.10, 0.05)
    hum = np.zeros(n)
    for k, a in enumerate(amps, 1):
        nb = shaped_noise(rng, n, lambda f, fk=f0 * k, s=0.10 + 0.05 * k: gauss_hz(f, fk, s))
        hum += a * nb * (1 + 0.25 * periodic_lfo(rng, n, 1, 3))
    bed = shaped_noise(rng, n, lambda f: tilt(f, -1.6, 100) * hp(f, 30, 2) * lp(f, 600, 2))
    x = unit(hum) + db(-6) * bed
    x = spectral_filter(x, lambda f: lp(f, 1400, 2))
    return reverb_loop(x, make_ir(rng, 1.4, 0.5, 2.5, predelay=0.02), 0.35)


def amb_computer_idle(rng):
    n = n_of(20.0)
    fan = shaped_noise(rng, n, lambda f: bump(f, 1100, 1.5) * hp(f, 120, 2) * lp(f, 6500, 2))
    whirr = shaped_noise(rng, n, lambda f: gauss_hz(f, 233.0, 0.3) + 0.4 * gauss_hz(f, 466.0, 0.5))
    low = shaped_noise(rng, n, lambda f: hp(f, 40, 2) * lp(f, 250, 2))
    x = fan * (1 + 0.05 * periodic_lfo(rng, n, 1, 8)) + db(-29) * whirr + db(-10) * low
    # Very faint, non-tonal "drive/relay" textures (noise grains) - deliberately not UI-like tones.
    seeks = np.zeros(n)
    for t0 in spaced_times(rng, 4, 20.0, 3.0):
        for j in range(int(rng.integers(2, 4))):
            g = noise_burst(rng, rng.uniform(0.008, 0.016), lambda f: bump(f, 2200, 0.6))
            add_wrapped(seeks, n_of(t0 + j * rng.uniform(0.03, 0.06)), g, rng.uniform(0.5, 1.0))
    x = x + db(-20) * seeks / max(np.max(np.abs(seeks)), 1e-9) * np.max(np.abs(fan))
    return reverb_loop(x, make_ir(rng, 0.45, 0.22, 0.9), 0.15)


def amb_zone_chamber(rng):
    """Central chamber: airy, wide-band air, slow high shimmer partials in D (Lydian-safe set), long tail."""
    n = n_of(32.0)
    air = shaped_noise(rng, n, lambda f: tilt(f, -0.8) * hp(f, 250, 1) * lp(f, 8500, 6))
    sub = shaped_noise(rng, n, lambda f: hp(f, 22, 2) * lp(f, 90, 2))
    x = air * (1 + 0.25 * periodic_lfo(rng, n, 1, 5)) + db(-8) * sub * (1 + 0.2 * periodic_lfo(rng, n, 1, 3))
    shimmer = np.zeros(n)
    for name, a in (("D6", 1.0), ("A6", 0.8), ("E7", 0.55), ("F#7", 0.35), ("A7", 0.25)):
        f = hz_loop(hz(name), n)
        env = (0.5 + 0.5 * periodic_lfo(rng, n, 1, 4)) ** 3
        vib = 0.0012 * periodic_lfo(rng, n, 2, 6)
        ph = 2.0 * np.pi * np.cumsum(f * (1 + vib)) / FS + rng.uniform(0, 2 * np.pi)
        shimmer += a * env * np.sin(ph)
    big = make_ir(rng, 3.6, 1.8, 6.0, predelay=0.03)
    shimmer = reverb_loop(unit(shimmer), big, wet=1.0, dry=0.25)
    x = x + db(-17) * unit(shimmer[0])
    return reverb_loop(x, make_ir(rng, 1.6, 0.8, 3.0, predelay=0.02), 0.3)


def amb_zone_bench(rng):
    """Optical bench: quiet, precise; isolation-table air hiss, faint electronics hum, rare soft settles."""
    n = n_of(24.0)
    bed = shaped_noise(rng, n, lambda f: tilt(f, -1.1) * hp(f, 35, 2) * lp(f, 3500, 2))
    pneu = shaped_noise(rng, n, lambda f: hp(f, 2200, 2) * lp(f, 7500, 4))
    hum = shaped_noise(rng, n, lambda f: gauss_hz(f, 113.0, 0.15) + 0.5 * gauss_hz(f, 226.0, 0.2)
                       + 0.2 * gauss_hz(f, 339.0, 0.25))
    x = (bed * (1 + 0.06 * periodic_lfo(rng, n, 1, 4))
         + db(-20) * pneu * (0.6 + 0.4 * (0.5 + 0.5 * periodic_lfo(rng, n, 1, 3)))
         + db(-25) * hum)
    puffs = np.zeros(n)
    for t0 in spaced_times(rng, 3, 24.0, 5.0):
        add_wrapped(puffs, n_of(t0), noise_burst(rng, 0.06, lambda f: lp(f, 1200, 2) * hp(f, 80, 2)),
                    rng.uniform(0.5, 1.0))
    x = x + db(-16) * puffs / max(np.max(np.abs(puffs)), 1e-9) * np.max(np.abs(bed))
    return reverb_loop(x, make_ir(rng, 0.7, 0.3, 1.4), 0.22)


def amb_zone_cgh(rng):
    """CGH studio: compute fans plus sparse, reverb-washed Hann sine grains (no attacks)."""
    n = n_of(24.0)
    fans = shaped_noise(rng, n, lambda f: bump(f, 850, 1.5) * hp(f, 100, 2) * lp(f, 6000, 2))
    warm = shaped_noise(rng, n, lambda f: hp(f, 35, 2) * lp(f, 300, 2))
    x = fans * (1 + 0.06 * periodic_lfo(rng, n, 1, 6)) + db(-9) * warm
    pool = [hz(p) for p in ("D6", "E6", "F#6", "A6", "B6", "D7")]
    grains = np.zeros(n)
    for t0 in np.sort(rng.uniform(0.0, 24.0, 36)):
        g = grain(pool[int(rng.integers(len(pool)))], rng.uniform(0.05, 0.12))
        add_wrapped(grains, n_of(t0), g, rng.uniform(0.3, 1.0))
    gw = reverb_loop(grains, make_ir(rng, 1.8, 0.9, 3.0, predelay=0.02), wet=1.0, dry=0.3)[0]
    x = x + db(-21) * unit(gw)
    return reverb_loop(x, make_ir(rng, 0.8, 0.4, 1.5), 0.2)


def amb_zone_theatre(rng):
    """Presentation theatre: warmer spectrum, absorptive room, soft projector fan."""
    n = n_of(30.0)
    bed = shaped_noise(rng, n, lambda f: tilt(f, -1.4) * hp(f, 32, 2) * lp(f, 1800, 2) * (1 + 0.5 * bump(f, 170, 0.6)))
    proj = shaped_noise(rng, n, lambda f: bump(f, 900, 0.9) * lp(f, 4000, 2))
    projtone = shaped_noise(rng, n, lambda f: gauss_hz(f, 197.0, 0.3) + 0.35 * gauss_hz(f, 394.0, 0.4))
    air = shaped_noise(rng, n, lambda f: hp(f, 1500, 2) * lp(f, 5000, 2))
    x = (bed * (1 + 0.07 * periodic_lfo(rng, n, 1, 4))
         + db(-14) * proj * (1 + 0.1 * periodic_lfo(rng, n, 1, 5))
         + db(-30) * projtone + db(-26) * air)
    return reverb_loop(x, make_ir(rng, 1.3, 0.45, 2.4, predelay=0.025), 0.3)


# --------------------------------------------------------------------------------------
# EQUIPMENT (mono; one-shots plus one loop)
# --------------------------------------------------------------------------------------
def _eq_ir(rng):
    return make_ir(rng, 0.7, 0.3, 1.0, predelay=0.008)


def eq_power_up(rng):
    T = 4.2
    n = n_of(T)
    t = np.arange(n) / FS
    rise = ease(t / 1.35)
    tone = harmonic(110.0 * 4.0 ** rise, ((1, 1.0), (2, 0.35), (3, 0.14), (4, 0.06)), bright=0.15 + 0.85 * rise)
    tone *= env_ahd(n, 0.30, 1.15, 0.35)
    swell = tv_bandpass(shaped_noise(rng, n, lambda f: tilt(f, -1.0)), lambda tc: 300.0 * 10 ** ease(tc / 1.5), 0.35)
    swell = unit(swell) * env_ahd(n, 1.1, 0.0, 0.3)
    buf = np.zeros(n)
    place(buf, 0.0, tone, 0.5)
    place(buf, 0.02, mallet(55.0, 0.45, SOFT, attack=0.04), 0.35)
    place(buf, 0.0, swell, 0.06)
    place(buf, 1.32, mallet(hz("A5"), 0.45), 0.30)
    place(buf, 1.40, mallet(hz("E6"), 0.45), 0.22)
    return reverb_oneshot(buf, _eq_ir(rng), 0.2)


def eq_shutdown(rng):
    T = 3.6
    n = n_of(T)
    t = np.arange(n) / FS
    fall = ease((t - 0.12) / 1.3)
    tone = harmonic(440.0 * 0.25 ** fall, ((1, 1.0), (2, 0.35), (3, 0.14), (4, 0.06)), bright=1.0 - 0.85 * fall)
    tone *= env_ahd(n, 0.06, 0.25, 0.5, t0=0.10)
    swell = tv_bandpass(shaped_noise(rng, n, lambda f: tilt(f, -1.0)), lambda tc: 2600.0 * 0.1 ** ease((tc - 0.1) / 1.3), 0.35)
    swell = unit(swell) * env_ahd(n, 0.15, 0.0, 0.45, t0=0.1)
    buf = np.zeros(n)
    place(buf, 0.0, mallet(hz("E5"), 0.30, GLASS), 0.30)
    place(buf, 0.07, mallet(hz("A4"), 0.32, GLASS), 0.28)
    place(buf, 0.0, tone, 0.42)
    place(buf, 0.0, swell, 0.05)
    place(buf, 1.25, mallet(55.0, 0.35, SOFT, attack=0.03), 0.25)
    return reverb_oneshot(buf, _eq_ir(rng), 0.2)


def eq_servo(rng):
    T = 1.2
    n = n_of(T)
    t = np.arange(n) / FS
    s = np.minimum(ease(t / 0.14), ease((0.62 - t) / 0.14))  # accel / cruise / decel profile
    f = (170.0 + 230.0 * s) * (1.0 + 0.004 * smooth_noise(rng, n, 25.0))
    motor = harmonic(f, ((1, 0.55), (2, 1.0), (3, 0.4), (4, 0.2), (6, 0.08)))
    ripple = 1.0 + 0.10 * np.sin(2.0 * np.pi * np.cumsum(f / 3.0) / FS)
    gear = unit(tv_bandpass(rng.standard_normal(n), lambda tc: 4.0 * np.interp(tc, t, f), 0.25))
    sig = (0.6 * unit(motor) * ripple + 0.35 * gear) * s ** 0.8
    buf = 0.3 * sig
    place(buf, 0.60, mallet(140.0, 0.035, SOFT, attack=0.006), 0.3)
    return reverb_oneshot(buf, _eq_ir(rng), 0.12)


def eq_optical_scan(rng):
    T = 3.2
    n = n_of(T)
    t = np.arange(n) / FS

    def fc(tc):
        return 550.0 * 10.0 ** ease(tc / 1.9)  # 550 Hz -> 5.5 kHz

    band = unit(tv_bandpass(shaped_noise(rng, n, lambda f: tilt(f, -0.5)), fc, 0.22))
    env = env_ahd(n, 0.18, 1.45, 0.25)
    companion = harmonic(fc(t) / 2.0, ((1, 1.0), (2, 0.1)))
    buf = band * env * 0.25 + companion * env * 0.06
    for tl in np.arange(0.10, 1.80, 0.125):  # soft scan-line grains (Hann, no attack transient)
        place(buf, tl, grain(float(fc(tl)) * 0.75, 0.012), 0.05)
    return reverb_oneshot(buf, _eq_ir(rng), 0.18)


def eq_sim_start(rng):
    T = 3.0
    n = n_of(T)
    whoosh = unit(tv_bandpass(shaped_noise(rng, n, lambda f: tilt(f, -1.0)), lambda tc: 400.0 * 6.0 ** ease(tc / 0.45), 0.5))
    whoosh *= env_ahd(n, 0.28, 0.0, 0.18)
    buf = whoosh * 0.06
    place(buf, 0.18, mallet(hz("D5"), 0.35), 0.45)
    place(buf, 0.29, mallet(hz("A5"), 0.45), 0.50)
    pad = harmonic(np.full(n, hz("D5")), ((1, 1.0), (2, 0.15))) + harmonic(np.full(n, hz("A5")), ((1, 0.8), (2, 0.1)))
    buf += 0.10 * pad * env_ahd(n, 0.25, 0.3, 0.4, t0=0.18)
    return reverb_oneshot(buf, _eq_ir(rng), 0.22)


def eq_progress_tick(rng):
    buf = np.zeros(n_of(0.40))
    place(buf, 0.0, mallet(hz("A6"), 0.028, PURE, attack=0.003), 1.0)
    return reverb_oneshot(buf, make_ir(rng, 0.35, 0.18, 0.12, predelay=0.003), 0.05)


def eq_sim_complete(rng):
    T = 4.8
    n = n_of(T)
    buf = np.zeros(n)
    for t0, note, tau, g in ((0.0, "D5", 0.5, 0.38), (0.09, "F#5", 0.55, 0.36), (0.18, "A5", 0.6, 0.36), (0.30, "D6", 0.65, 0.42)):
        place(buf, t0, mallet(hz(note), tau), g)
    pad = sum(harmonic(np.full(n, hz(nm)), ((1, 1.0), (2, 0.12))) for nm in ("D5", "F#5", "A5"))
    buf += 0.06 * pad * env_ahd(n, 0.25, 0.2, 0.6, t0=0.3)
    place(buf, 0.42, mallet(hz("D7"), 0.4, PURE), 0.06)
    return reverb_oneshot(buf, _eq_ir(rng), 0.25)


def eq_validation_warning(rng):
    """Amber: warm timbre, descending minor third C5 -> A4."""
    T = 3.4
    n = n_of(T)
    buf = np.zeros(n)
    place(buf, 0.0, mallet(hz("C5"), 0.42, WARM, attack=0.010), 0.45)
    place(buf, 0.24, mallet(hz("A4"), 0.55, WARM, attack=0.010), 0.50)
    buf += 0.12 * harmonic(np.full(n, hz("A3")), ((1, 1.0), (2, 0.3))) * env_ahd(n, 0.03, 0.05, 0.35, t0=0.24)
    return reverb_oneshot(sos_lowpass(buf, 4000.0), _eq_ir(rng), 0.2)


def eq_failure(rng):
    """Distinct, not harsh: two muted tritone dyads stepping down, second one sagging, low body."""
    T = 3.8
    n = n_of(T)
    buf = np.zeros(n)
    for note in ("G4", "C#5"):
        place(buf, 0.0, mallet(hz(note), 0.28, ERR, attack=0.008), 0.35)
    for note in ("C4", "F#4"):
        place(buf, 0.26, mallet(hz(note), 0.55, ERR, attack=0.008, glide_st=-1.5, glide_s=0.7), 0.38)
    buf += 0.2 * harmonic(np.full(n, hz("G2")), ((1, 1.0), (2, 0.3))) * env_ahd(n, 0.02, 0.1, 0.5, t0=0.26)
    return reverb_oneshot(sos_lowpass(buf, 3200.0), _eq_ir(rng), 0.2)


def eq_sensor_capture(rng):
    T = 1.8
    n = n_of(T)
    buf = np.zeros(n)
    place(buf, 0.0, unit(noise_burst(rng, 0.05, lambda f: bump(f, 3200, 0.6))), 0.08)
    place(buf, 0.03, mallet(hz("E6"), 0.10), 0.40)
    place(buf, 0.10, mallet(hz("B6"), 0.22), 0.40)
    return reverb_oneshot(buf, _eq_ir(rng), 0.2)


def eq_data_export(rng):
    T = 3.0
    n = n_of(T)
    buf = np.zeros(n)
    for i, note in enumerate(("D6", "E6", "F#6", "A6", "B6", "D7")):
        place(buf, i * 0.065, grain(hz(note), 0.04, second=0.1), 0.18 + 0.02 * i)
    whoosh = unit(tv_bandpass(shaped_noise(rng, n, lambda f: tilt(f, -1.0)), lambda tc: 900.0 * 5.0 ** ease((tc - 0.05) / 0.5), 0.4))
    buf += 0.04 * whoosh * env_ahd(n, 0.25, 0.0, 0.15, t0=0.05)
    place(buf, 0.47, mallet(hz("A5"), 0.45), 0.35)
    place(buf, 0.52, mallet(hz("D6"), 0.45), 0.30)
    return reverb_oneshot(buf, _eq_ir(rng), 0.22)


def eq_laser_idle(rng):
    """Very subtle source-emitting loop: slowly beating G3 family + faint high sheen + air."""
    n = n_of(12.0)
    core = shaped_noise(rng, n, lambda f: gauss_hz(f, 196.0, 0.12) + 0.4 * gauss_hz(f, 392.0, 0.15)
                        + 0.12 * gauss_hz(f, 588.0, 0.2))
    sheen = shaped_noise(rng, n, lambda f: gauss_hz(f, 3300.0, 40.0) + 0.5 * gauss_hz(f, 4950.0, 60.0))
    air = shaped_noise(rng, n, lambda f: hp(f, 500, 2) * lp(f, 6000, 4))
    x = (core * (1 + 0.15 * periodic_lfo(rng, n, 1, 3))
         + db(-24) * sheen * (0.7 + 0.3 * periodic_lfo(rng, n, 1, 4))
         + db(-18) * air)
    return reverb_loop(x, make_ir(rng, 0.6, 0.3, 1.2), 0.15)


# --------------------------------------------------------------------------------------
# UI (mono, short, soft attacks; cyan = glass/D major, amber = warm/minor third, error = muted tritone)
# --------------------------------------------------------------------------------------
def _ui_ir(rng):
    return make_ir(rng, 0.35, 0.18, 0.45, predelay=0.004)


def ui_hover(rng):
    buf = np.zeros(n_of(0.40))
    place(buf, 0.0, mallet(hz("D7"), 0.016, PURE, attack=0.0025), 1.0)
    place(buf, 0.0, unit(noise_burst(rng, 0.014, lambda f: hp(f, 3000, 2) * lp(f, 9000, 2))), 0.04)
    return reverb_oneshot(buf, _ui_ir(rng), 0.06)


def ui_select(rng):
    buf = np.zeros(n_of(0.90))
    place(buf, 0.0, mallet(hz("D6"), 0.09, GLASS, attack=0.003), 1.0)
    place(buf, 0.0, mallet(hz("D5"), 0.06, SOFT, attack=0.003), 0.35)
    return reverb_oneshot(buf, _ui_ir(rng), 0.1)


def ui_toggle_on(rng):
    buf = np.zeros(n_of(0.80))
    place(buf, 0.0, mallet(hz("A5"), 0.045, GLASS, attack=0.003), 0.40)
    place(buf, 0.045, mallet(hz("E6"), 0.075, GLASS, attack=0.003), 0.45)
    return reverb_oneshot(buf, _ui_ir(rng), 0.08)


def ui_toggle_off(rng):
    buf = np.zeros(n_of(0.80))
    place(buf, 0.0, mallet(hz("E6"), 0.045, PURE, attack=0.003), 0.42)
    place(buf, 0.045, mallet(hz("A5"), 0.07, PURE, attack=0.003), 0.40)
    return reverb_oneshot(buf, _ui_ir(rng), 0.08)


def ui_mode_switch(rng):
    T = 1.3
    n = n_of(T)
    whoosh = unit(tv_bandpass(shaped_noise(rng, n, lambda f: tilt(f, -1.0)), lambda tc: 700.0 * 5.0 ** ease(tc / 0.3), 0.45))
    buf = np.zeros(n)
    place(buf, 0.0, whoosh[: n_of(0.32)] * np.hanning(n_of(0.32)), 0.10)
    place(buf, 0.14, mallet(hz("D6"), 0.14), 0.30)
    place(buf, 0.15, mallet(hz("A6"), 0.16), 0.25)
    return reverb_oneshot(buf, _ui_ir(rng), 0.12)


def ui_error(rng):
    buf = np.zeros(n_of(1.0))
    for t0 in (0.0, 0.15):
        for note in ("Eb4", "A4"):
            place(buf, t0, mallet(hz(note), 0.10, ERR, attack=0.006), 0.40)
    return reverb_oneshot(sos_lowpass(buf, 3000.0), _ui_ir(rng), 0.08)


def ui_warning(rng):
    buf = np.zeros(n_of(1.2))
    place(buf, 0.0, mallet(hz("C5"), 0.12, WARM, attack=0.008), 0.45)
    place(buf, 0.12, mallet(hz("A4"), 0.18, WARM, attack=0.008), 0.50)
    return reverb_oneshot(sos_lowpass(buf, 4000.0), _ui_ir(rng), 0.1)


def ui_success(rng):
    buf = np.zeros(n_of(1.3))
    for t0, note, tau, g in ((0.0, "F#5", 0.07, 0.32), (0.06, "A5", 0.08, 0.34), (0.12, "D6", 0.16, 0.42)):
        place(buf, t0, mallet(hz(note), tau, GLASS, attack=0.003), g)
    return reverb_oneshot(buf, _ui_ir(rng), 0.12)


def ui_notification(rng):
    buf = np.zeros(n_of(1.45))
    place(buf, 0.0, mallet(hz("A5"), 0.12, GLASS, attack=0.004), 0.40)
    place(buf, 0.0, mallet(hz("A4"), 0.10, SOFT, attack=0.004), 0.12)
    place(buf, 0.11, mallet(hz("D6"), 0.20, GLASS, attack=0.004), 0.45)
    return reverb_oneshot(buf, _ui_ir(rng), 0.14)


def ui_task_complete(rng):
    buf = np.zeros(n_of(1.5))
    for t0, note, tau, g in ((0.0, "D6", 0.10, 0.36), (0.07, "F#6", 0.12, 0.34), (0.14, "A6", 0.20, 0.38), (0.22, "D7", 0.20, 0.12)):
        place(buf, t0, mallet(hz(note), tau, GLASS, attack=0.003), g)
    place(buf, 0.14, mallet(hz("D5"), 0.20, SOFT, attack=0.006), 0.18)
    return reverb_oneshot(buf, _ui_ir(rng), 0.15)


# --------------------------------------------------------------------------------------
# MUSIC (stereo loops; chords cross-fade with equal-power ramps and wrap around the loop)
# --------------------------------------------------------------------------------------
def pad_note(rng, f0: float, m: int, cutoff: np.ndarray, pan: float, n_partials: int = 10,
             slope: float = 1.8, detune_cents: float = 3.0) -> np.ndarray:
    """Two detuned additive voices; each partial is scaled by a 2nd-order low-pass response at
    the (time-varying) cutoff, i.e. an evolving filter without any per-sample filter state."""
    t = np.arange(m) / FS
    out = np.zeros((2, m))
    for d, p in ((-detune_cents, pan - 0.25), (detune_cents, pan + 0.25)):
        fd = f0 * 2.0 ** (d / 1200.0)
        vib = 1.0 + 0.0012 * np.sin(2 * np.pi * rng.uniform(0.07, 0.17) * t + rng.uniform(0, 2 * np.pi))
        theta = 2 * np.pi * np.cumsum(fd * vib) / FS + rng.uniform(0, 2 * np.pi)
        r4 = (fd / cutoff) ** 4
        c2 = 2.0 * np.cos(theta)
        prev, cur = np.zeros(m), np.sin(theta)
        sig = np.zeros(m)
        for k in range(1, n_partials + 1):  # sin(k*theta) by Chebyshev recursion
            if fd * k > NYQ_GUARD:
                break
            sig += k ** -slope / np.sqrt(1.0 + r4 * k ** 4) * cur
            prev, cur = cur, c2 * cur - prev
        gl, gr = pan_gains(p)
        out[0] += gl * sig
        out[1] += gr * sig
    return out


def chord_env(m: int, xf: int) -> np.ndarray:
    e = np.ones(m)
    r = np.sin(0.5 * np.pi * np.arange(xf) / xf)  # equal-power cross-fade
    e[:xf] = r
    e[m - xf:] = r[::-1]
    return e


def render_theme(rng, length_s: float, chords: list, cutoff_centre: float, cutoff_oct: float,
                 rt: tuple, wet: float, extras: Callable, stem_levels: dict) -> np.ndarray:
    n = n_of(length_s)
    chord_s = length_s / len(chords)
    cutoff = cutoff_centre * 2.0 ** (cutoff_oct * periodic_lfo(rng, n, 1, 3, slope=1.2))
    xf_s = 6.0
    pads = np.zeros((2, n))
    bass = np.zeros((2, n))
    for i, (pad_names, bass_name, _) in enumerate(chords):
        start = n_of(i * chord_s - xf_s / 2)
        m = n_of(chord_s + xf_s)
        c = cutoff[(start + np.arange(m)) % n]
        env = chord_env(m, n_of(xf_s))
        names = pad_names.split()
        for j, name in enumerate(names):
            pan = -0.55 + 1.1 * j / max(1, len(names) - 1) + rng.uniform(-0.1, 0.1)
            add_wrapped(pads, start, pad_note(rng, hz(name), m, c, pan) * env)
        b = harmonic(np.full(m, hz(bass_name)), ((1, 1.0), (2, 0.2)))
        add_wrapped(bass, start, np.vstack([b, b]) * env)
    stems = {"pads": pads, "bass": bass}
    stems.update(extras(rng, n, chords, chord_s))
    ref = loudness_stats(stems["pads"])["integrated"]
    mix = np.zeros((2, n))
    for name, x in stems.items():
        g = ref + stem_levels[name] - loudness_stats(x)["integrated"]
        mix += x * db(g)
    ir = make_ir(rng, rt[0], rt[1], 7.0, predelay=0.025, channels=2, early=False)
    return reverb_loop(mix, ir, wet)


THEME_A_CHORDS = [  # D major / Lydian colour: Dmaj9 - Bm11 - Gmaj7#11 - Asus4(add6)
    ("D3 A3 F#4 C#5 E5", "D2", "F#5 A5 D6 E6"),
    ("B2 F#3 D4 A4 E5", "B1", "B5 D6 F#5 E6"),
    ("G2 D3 B3 F#4 C#5", "G1", "B5 D6 F#5 A5"),
    ("A2 E3 D4 B4 E5", "A1", "A5 B5 D6 E6"),
]
THEME_B_CHORDS = [  # A Aeolian: Am9 - Fmaj7#11 - C/G add9 - Em11
    ("A2 E3 C4 G4 B4", "A1", "A4 C5 E5 G5|E5 B5 C6"),
    ("F2 C3 A3 E4 B4", "F1", "F4 A4 C5 E5|A5 C6 E6"),
    ("G2 E3 C4 D4 G4", "G1", "G4 C5 D5 E5|G5 C6 D6"),
    ("E2 B2 G3 D4 A4", "E1", "E4 G4 B4 D5|G5 B5 D6"),
]


def mus_theme_a(rng):
    """'Coherence' - slow D-major pads, an evolving low-pass, sparse soft swell notes (no attacks)."""
    def extras(rng, n, chords, chord_s):
        swells = np.zeros((2, n))
        for slot in np.arange(0.0, n / FS, 4.0):
            if rng.random() < 0.6:
                t0 = slot + rng.uniform(0.0, 1.5)
                pool = chords[int(t0 // chord_s) % len(chords)][2].split()
                f = hz(pool[int(rng.integers(len(pool)))])
                m = n_of(9.0)
                v = harmonic(np.full(m, f), ((1, 1.0), (2, 0.08))) * env_ahd(m, 0.6, 0.4, 1.8)
                v[-n_of(0.5):] *= rc_ramp(n_of(0.5))[::-1]
                gl, gr = pan_gains(rng.uniform(-0.6, 0.6))
                add_wrapped(swells, n_of(t0), np.vstack([gl * v, gr * v]))
        air = np.vstack([shaped_noise(rng, n, lambda f: hp(f, 2000, 1) * lp(f, 8000, 2)) for _ in range(2)])
        return {"swells": swells, "air": air * (1 + 0.3 * periodic_lfo(rng, n, 1, 4))}
    return render_theme(rng, 64.0, THEME_A_CHORDS, 1100.0, 1.1, (4.2, 2.0), 0.32, extras,
                        {"pads": 0.0, "bass": -9.0, "swells": -10.0, "air": -30.0})


def mus_theme_b(rng):
    """'Interference' - darker A-minor pads; two felt-soft note cycles at 1.5 s and 1.8 s that drift
    in and out of phase (re-align every 9 s), loop length 72 s = 48 x 1.5 = 40 x 1.8."""
    def extras(rng, n, chords, chord_s):
        notes = np.zeros((2, n))
        span = n / FS
        swell = periodic_lfo(rng, n, 1, 2)
        for period, offset, pan, voice in ((1.5, 0.0, -0.45, 0), (1.8, 0.6, 0.45, 1)):
            for i, t0 in enumerate(np.arange(offset, span + offset - 1e-9, period)):
                pool = chords[int((t0 % span) // chord_s) % len(chords)][2].split("|")[voice].split()
                f = hz(pool[i % len(pool)])
                v = mallet(f, 1.1, FELT, attack=0.045, dur=5.0)
                g = 0.55 + 0.45 * (0.5 + 0.5 * swell[n_of(t0) % n])
                gl, gr = pan_gains(pan)
                add_wrapped(notes, n_of(t0), np.vstack([gl * v, gr * v]), g)
        return {"notes": notes}
    return render_theme(rng, 72.0, THEME_B_CHORDS, 900.0, 0.9, (4.6, 2.2), 0.34, extras,
                        {"pads": 0.0, "bass": -10.0, "notes": -8.0})


# --------------------------------------------------------------------------------------
# Cue registry (single source of truth for metadata, mix plan and accessibility mapping)
# --------------------------------------------------------------------------------------
@dataclass
class Cue:
    id: str
    category: str
    name: str
    render: Callable
    loop: bool
    target: float
    caption: str
    visual: str
    bus: str
    volume: float
    spatial: str
    attenuation: str | None
    concurrency: str
    description: str = ""
    channels: int = field(init=False)

    def __post_init__(self):
        self.channels = CATEGORY_RULES[self.category]["channels"]

    @property
    def measure(self) -> str:
        return "integrated" if self.loop else "short_term_max"

    @property
    def rel_path(self) -> str:
        return f"Art/Audio/{self.category}/{self.id}.wav"


ST = "3D at station (Lab mode); 2D at -3 dB (Desktop mode)"
UI2D = "2D, non-spatialised (both modes)"
CUES: list[Cue] = [
    # --- Ambience ---------------------------------------------------------------------
    Cue("HV_AUD_AMB_RoomTone", "Ambience", "Laboratory room tone", amb_room_tone, True, -34.0,
        "[Quiet laboratory room tone]", "None needed (non-informational atmosphere)",
        "Ambience", 1.0, "2D global bed (Lab mode only)", None, "1 instance",
        "Soft pink-ish room noise with gentle low-mid room resonances and slow breathing."),
    Cue("HV_AUD_AMB_HVAC", "Ambience", "HVAC / ventilation", amb_hvac, True, -34.0,
        "[Ventilation airflow]", "None needed (non-informational atmosphere)",
        "Ambience", 0.55, "2D global bed (Lab mode only)", None, "1 instance",
        "Broadband airflow with slow turbulence, duct rumble and faint narrowband fan partials (93.5/187 Hz)."),
    Cue("HV_AUD_AMB_EquipmentHum", "Ambience", "Distant equipment hum", amb_equipment_hum, True, -34.0,
        "[Distant equipment hum]", "None needed (non-informational atmosphere)",
        "Ambience", 0.45, "3D at equipment racks", "ATT_HV_ZoneBed", "1 per rack cluster",
        "71 Hz harmonic family (not mains-related), slowly beating narrowband partials, low-passed for distance."),
    Cue("HV_AUD_AMB_ComputerIdle", "Ambience", "Computer / instrument idle", amb_computer_idle, True, -34.0,
        "[Computer fans idling]", "None needed (non-informational atmosphere)",
        "Ambience", 0.5, "3D at workstations", "ATT_HV_Station", "1 per workstation, max 3 audible",
        "Soft fan noise, faint 233 Hz whirr, rare very quiet non-tonal drive textures."),
    Cue("HV_AUD_AMB_ZoneChamber", "Ambience", "Zone bed: central holographic chamber", amb_zone_chamber, True, -34.0,
        "[Airy chamber ambience]", "Zone name shown in the location HUD",
        "Ambience", 0.8, "3D zone bed (enveloping inside the zone)", "ATT_HV_ZoneBed", "1 instance",
        "Wide air, soft sub pressure, slow high shimmer partials (D6-A7) in a long reverb."),
    Cue("HV_AUD_AMB_ZoneOpticalBench", "Ambience", "Zone bed: optical engineering bench", amb_zone_bench, True, -34.0,
        "[Quiet optical bench ambience]", "Zone name shown in the location HUD",
        "Ambience", 0.7, "3D zone bed (enveloping inside the zone)", "ATT_HV_ZoneBed", "1 instance",
        "Quiet tilted noise, isolation-table air hiss, faint 113 Hz electronics family, rare soft settles."),
    Cue("HV_AUD_AMB_ZoneCGHStudio", "Ambience", "Zone bed: CGH creation studio", amb_zone_cgh, True, -34.0,
        "[Computing studio ambience]", "Zone name shown in the location HUD",
        "Ambience", 0.7, "3D zone bed (enveloping inside the zone)", "ATT_HV_ZoneBed", "1 instance",
        "Compute fans, warm low bed, sparse reverb-washed sine grains (no attacks)."),
    Cue("HV_AUD_AMB_ZoneTheatre", "Ambience", "Zone bed: presentation theatre", amb_zone_theatre, True, -34.0,
        "[Warm theatre ambience]", "Zone name shown in the location HUD",
        "Ambience", 0.75, "3D zone bed (enveloping inside the zone)", "ATT_HV_ZoneBed", "1 instance",
        "Warm, absorptive room: dark noise tilt, soft projector fan, short warm reverb."),
    # --- Equipment --------------------------------------------------------------------
    Cue("HV_AUD_EQ_PowerUp", "Equipment", "Device power-up", eq_power_up, False, -26.0,
        "[Power-up tone] Device online", "Device status strip animates to cyan 'Online'; diagnostics log entry",
        "Equipment", 0.9, ST, "ATT_HV_Station", "max 2, stop oldest",
        "Rising two-octave additive tone with brightening, soft low bloom, noise swell, A5+E6 ready chime."),
    Cue("HV_AUD_EQ_Shutdown", "Equipment", "Device shutdown", eq_shutdown, False, -27.0,
        "[Power-down tone] Device offline", "Status strip fades to graphite 'Offline'",
        "Equipment", 0.9, ST, "ATT_HV_Station", "max 2, stop oldest",
        "E5-A4 acknowledgement, falling darkening tone, descending noise swell, soft low settle."),
    Cue("HV_AUD_EQ_ServoMove", "Equipment", "Servo / mount movement", eq_servo, False, -29.0,
        "[Servo whir] Mount moving", "Mount gizmo shows motion; position read-out updates live",
        "Equipment", 0.8, ST, "ATT_HV_Station", "max 3; retrigger >= 150 ms",
        "Accelerate-cruise-decelerate motor partials with rotation ripple, gear band noise and a soft seat."),
    Cue("HV_AUD_EQ_OpticalScan", "Equipment", "Optical scanning sweep", eq_optical_scan, False, -27.0,
        "[Scanning sweep] Optical scan in progress", "Scan-line overlay sweeps the sensor/viewport; progress text",
        "Equipment", 0.85, ST, "ATT_HV_Station", "max 1 per device",
        "Narrow band-pass noise sweeping 550 Hz-5.5 kHz with a half-frequency companion and soft scan grains."),
    Cue("HV_AUD_EQ_SimStart", "Equipment", "Simulation start", eq_sim_start, False, -26.0,
        "[Rising chime] Simulation started", "Simulation Controls show 'Running'; progress bar appears",
        "Equipment", 0.9, ST, "ATT_HV_Station", "max 1",
        "Soft whoosh into a D5-A5 glass motif with a short sustained dyad."),
    Cue("HV_AUD_EQ_ProgressTick", "Equipment", "Simulation progress tick", eq_progress_tick, False, -38.0,
        "[Soft tick] Progress", "Progress bar percentage advances",
        "Equipment", 0.6, ST, "ATT_HV_StationSubtle", "max 1; retrigger >= 120 ms; optional pitch +-1.5 %",
        "Very soft A6 tick, 3 ms raised-cosine attack, 28 ms decay."),
    Cue("HV_AUD_EQ_SimComplete", "Equipment", "Simulation complete", eq_sim_complete, False, -26.0,
        "[Resolving chime] Simulation complete", "Cyan toast 'Simulation complete' + results panel highlight",
        "Equipment", 0.9, ST, "ATT_HV_Station", "max 1",
        "D5-F#5-A5-D6 glass arpeggio over a soft D-major dyad, light sparkle."),
    Cue("HV_AUD_EQ_ValidationWarning", "Equipment", "Validation warning", eq_validation_warning, False, -25.0,
        "[Warning tone] Validation warning", "Amber status strip + amber toast with diagnostic code; Diagnostics entry",
        "Equipment", 1.0, ST, "ATT_HV_StationAlert", "max 1; retrigger >= 2 s",
        "Amber grammar: warm rounded timbre, descending minor third C5-A4, low warm body."),
    Cue("HV_AUD_EQ_Failure", "Equipment", "Simulation / validation failure", eq_failure, False, -25.0,
        "[Failure tone] Simulation failed", "Red status strip + persistent error banner with diagnostic code and remedy",
        "Equipment", 1.0, ST, "ATT_HV_StationAlert", "max 1; retrigger >= 2 s",
        "Two two-partial tritone dyads stepping down (G4+C#5, C4+F#4 sagging 1.5 semitones), low G2 body, low-passed."),
    Cue("HV_AUD_EQ_SensorCapture", "Equipment", "Sensor capture", eq_sensor_capture, False, -28.0,
        "[Capture chime] Sensor frame captured", "Sensor thumbnail border flash + 'Captured' label",
        "Equipment", 0.85, ST, "ATT_HV_Station", "max 2; retrigger >= 100 ms",
        "Soft 3.2 kHz noise breath followed by E6 and B6 glass pings."),
    Cue("HV_AUD_EQ_DataExport", "Equipment", "Data export", eq_data_export, False, -27.0,
        "[Data chime] Export complete", "Toast 'Exported <file>' with a link to the output folder",
        "Equipment", 0.85, ST, "ATT_HV_Station", "max 1",
        "Six ascending D-pentatonic Hann grains, upward whoosh, A5+D6 confirmation."),
    Cue("HV_AUD_EQ_LaserIdleLoop", "Equipment", "Laser source idle (loop)", eq_laser_idle, True, -36.0,
        "[Faint laser hum] Source emitting", "Source emissive indicator lit (cyan) while emitting",
        "Equipment", 0.6, "3D at the source (Lab mode only)", "ATT_HV_StationSubtle", "1 per active source, max 4",
        "Slowly beating narrowband G3 family, very faint 3.3/4.95 kHz sheen and air."),
    # --- UI ---------------------------------------------------------------------------
    Cue("HV_AUD_UI_Hover", "UI", "Hover / focus", ui_hover, False, -38.0,
        "[Soft tick] Focus", "Hover highlight / focus ring",
        "UI", 0.8, UI2D, None, "max 1; retrigger >= 60 ms; disabled by 'Reduced audio'",
        "Tiny D7 tick (2.5 ms raised-cosine attack, 16 ms decay) with a breath of air."),
    Cue("HV_AUD_UI_Select", "UI", "Select / confirm", ui_select, False, -28.0,
        "[Confirm tone] Selected", "Pressed state + selection highlight",
        "UI", 1.0, UI2D, None, "max 2, stop oldest",
        "D6 glass tock with a soft D5 body."),
    Cue("HV_AUD_UI_ToggleOn", "UI", "Toggle on", ui_toggle_on, False, -30.0,
        "[Rising tick] On", "Switch thumb moves right; label 'On'",
        "UI", 1.0, UI2D, None, "max 2, stop oldest",
        "A5 -> E6 rising pair, 45 ms apart."),
    Cue("HV_AUD_UI_ToggleOff", "UI", "Toggle off", ui_toggle_off, False, -31.0,
        "[Falling tick] Off", "Switch thumb moves left; label 'Off'",
        "UI", 1.0, UI2D, None, "max 2, stop oldest",
        "E6 -> A5 falling pair, purer (darker) timbre."),
    Cue("HV_AUD_UI_ModeSwitch", "UI", "Mode switch", ui_mode_switch, False, -29.0,
        "[Swish] Mode changed", "Mode badge changes (Desktop/Lab, Scientific/Cinematic) + transition",
        "UI", 1.0, UI2D, None, "max 1",
        "Rising band-pass swish into a D6+A6 dyad."),
    Cue("HV_AUD_UI_Error", "UI", "Error", ui_error, False, -28.0,
        "[Error tone] Error", "Red inline message beside the control + error icon",
        "UI", 1.0, UI2D, None, "max 1; retrigger >= 500 ms",
        "Two short tritone dyads (Eb4+A4) with only two partials each, low-passed at 3 kHz: distinct, never harsh."),
    Cue("HV_AUD_UI_Warning", "UI", "Warning", ui_warning, False, -28.0,
        "[Warning tone] Warning", "Amber inline message + warning icon",
        "UI", 1.0, UI2D, None, "max 1; retrigger >= 500 ms",
        "Amber grammar: warm C5 -> A4 minor third."),
    Cue("HV_AUD_UI_Success", "UI", "Success", ui_success, False, -28.0,
        "[Success chime] Success", "Cyan check icon + inline confirmation",
        "UI", 1.0, UI2D, None, "max 1",
        "Cyan grammar: F#5-A5-D6 quick glass arpeggio."),
    Cue("HV_AUD_UI_Notification", "UI", "Notification", ui_notification, False, -28.0,
        "[Notification chime] Notification", "Toast in the notification area + badge count",
        "UI", 1.0, UI2D, None, "max 1; retrigger >= 1 s",
        "A5 then D6 (rising fourth), longer glass ring."),
    Cue("HV_AUD_UI_TaskComplete", "UI", "Task complete", ui_task_complete, False, -28.0,
        "[Completion chime] Task complete", "Task list item checked + toast",
        "UI", 1.0, UI2D, None, "max 1",
        "D6-F#6-A6 arpeggio with D7 sparkle and soft D5 body."),
    # --- Music ------------------------------------------------------------------------
    Cue("HV_AUD_MUS_ResearchThemeA", "Music", "Research theme A - 'Coherence'", mus_theme_a, True, -30.0,
        "[Calm ambient music]", "Music state shown in Audio Settings (Off / Low / Medium)",
        "Music", 1.0, "2D stereo", None, "1 theme at a time; 4 s cross-fade between themes",
        "Dmaj9 - Bm11 - Gmaj7#11 - Asus4, 16 s per chord, evolving low-pass 0.5-2.4 kHz, soft swell notes."),
    Cue("HV_AUD_MUS_ResearchThemeB", "Music", "Research theme B - 'Interference'", mus_theme_b, True, -30.0,
        "[Calm ambient music]", "Music state shown in Audio Settings (Off / Low / Medium)",
        "Music", 1.0, "2D stereo", None, "1 theme at a time; 4 s cross-fade between themes",
        "Am9 - Fmaj7#11 - C/G - Em11, 18 s per chord; two soft note cycles (1.5 s / 1.8 s) phasing."),
]


# --------------------------------------------------------------------------------------
# Self-test of the meters and gates (EBU Tech 3341 reference signals)
# --------------------------------------------------------------------------------------
def _sine(amp_dbfs: float, secs: float, f: float = 1000.0, phase: float = 0.0, stereo: bool = True) -> np.ndarray:
    t = np.arange(n_of(secs)) / FS
    s = db(amp_dbfs) * np.sin(2 * np.pi * f * t + phase)
    return np.vstack([s, s]) if stereo else s[None]


def selftest() -> list[tuple[str, bool, str]]:
    res = []

    def check(name, value, expected, tol):
        ok = value is not None and abs(value - expected) <= tol
        res.append((name, ok, f"measured {value:.3f}, expected {expected:.1f} +- {tol}"))

    cat = lambda parts: np.concatenate(parts, axis=1)  # noqa: E731
    check("EBU3341 #1 integrated (-23 dBFS 1 kHz stereo)", loudness_stats(_sine(-23, 20))["integrated"], -23.0, 0.1)
    check("EBU3341 #2 integrated (-33 dBFS)", loudness_stats(_sine(-33, 20))["integrated"], -33.0, 0.1)
    check("EBU3341 #3 integrated (relative gate)",
          loudness_stats(cat([_sine(-36, 10), _sine(-23, 60), _sine(-36, 10)]))["integrated"], -23.0, 0.1)
    check("EBU3341 #4 integrated (absolute + relative gate)",
          loudness_stats(cat([_sine(-72, 10), _sine(-36, 10), _sine(-23, 60), _sine(-36, 10), _sine(-72, 10)]))["integrated"], -23.0, 0.1)
    check("EBU3341 #9 short-term (1.34 s @ -20 / 1.66 s @ -30)",
          loudness_stats(cat([cat([_sine(-20, 1.34), _sine(-30, 1.66)]) for _ in range(5)]))["short_term_max"], -23.0, 0.1)
    check("Mono 1 kHz -23 dBFS reads -26 LUFS (single channel, G = 1)", loudness_stats(_sine(-23, 20, stereo=False))["integrated"], -26.0, 0.1)
    tp_sig = _sine(-6.0, 1.0, f=FS / 4, phase=np.pi / 4, stereo=False)
    check("True peak: fs/4 sine at 45 deg (sample peak -9 dBFS, true -6 dBFS)", true_peak_dbtp(tp_sig), -6.0, 0.3)
    n = n_of(2.0)
    rng = np.random.default_rng(1)
    good = (np.sin(2 * np.pi * hz_loop(1000.37, n) * np.arange(n) / FS) * 0.1 + 0.01 * shaped_noise(rng, n, lambda f: lp(f, 4000)))[None]
    bad = (np.sin(2 * np.pi * 1000.37 * np.arange(n) / FS) * 0.1 + 0.01 * sos_lowpass(rng.standard_normal(n), 4000.0))[None]
    sg, sb = seam_checks(good), seam_checks(bad)
    res.append(("Seam check passes a periodic loop", sg["jump_ok"] and sg["click_ok"] and sg["lsd_ok"], str({k: round(v, 3) if isinstance(v, float) else v for k, v in sg.items()})))
    res.append(("Seam check rejects a broken loop (jump and click both flagged)", not sb["jump_ok"] and not sb["click_ok"], str({k: round(v, 3) if isinstance(v, float) else v for k, v in sb.items()})))
    tone50 = (0.05 * shaped_noise(rng, n_of(10), lambda f: lp(f, 500)) + 0.05 * np.sin(2 * np.pi * 50 * np.arange(n_of(10)) / FS))[None]
    res.append(("Mains-drone check flags a 50 Hz tone", mains_drone_db(tone50) > MAINS_DRONE_LIMIT_DB, f"{mains_drone_db(tone50):.1f} dB"))
    return res


# --------------------------------------------------------------------------------------
# Pipeline
# --------------------------------------------------------------------------------------
def script_sha256() -> str:
    """SHA-256 of this script with LF line endings (stable across git checkouts)."""
    return hashlib.sha256(SCRIPT_PATH.read_bytes().replace(b"\r\n", b"\n")).hexdigest()


def file_sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def r2(v):
    if v is None or (isinstance(v, float) and not math.isfinite(v)):
        return None
    return round(float(v), 2)


def render_cue(cue: Cue) -> tuple[np.ndarray, int]:
    seed = seed_for(cue.id)
    rng = np.random.default_rng(seed)
    x = np.atleast_2d(cue.render(rng))
    if x.shape[0] != cue.channels:
        raise RuntimeError(f"{cue.id}: rendered {x.shape[0]} channels, expected {cue.channels}")
    if not np.all(np.isfinite(x)):
        raise RuntimeError(f"{cue.id}: non-finite samples")
    x = finalize_loop(x) if cue.loop else finalize_oneshot(x)
    x = normalize(x, cue.measure, cue.target)
    q, clipped = quantize(x, np.random.default_rng(seed ^ 0x5EED5EED), oneshot=not cue.loop)
    return q, clipped


def analyze(cue: Cue, path: Path) -> dict:
    q, fs, sw = read_wav(path)
    x = q.astype(np.float64) / INT16_MAX
    ch, n = x.shape
    dur = n / fs
    st = loudness_stats(x)
    tp = true_peak_dbtp(x, circular=cue.loop)
    sample_peak = float(np.max(np.abs(x)))
    dc = float(np.max(np.abs(x.mean(axis=1))))
    hf_db, centroid = spectrum_info(x)
    m = {
        "duration_s": round(dur, 3), "channels": ch, "sample_rate": fs, "bit_depth": 8 * sw,
        "integrated_lufs": r2(st["integrated"]), "short_term_max_lufs": r2(st["short_term_max"]),
        "momentary_max_lufs": r2(st["momentary_max"]), "true_peak_dbtp": r2(tp),
        "sample_peak_dbfs": r2(20 * math.log10(sample_peak) if sample_peak > 0 else None),
        "dc_offset_dbfs": r2(20 * math.log10(dc) if dc > 0 else -200.0),
        "full_scale_samples": int(np.count_nonzero(np.abs(q.astype(np.int32)) >= INT16_MAX)),
        "hf_above_18k_db": r2(hf_db), "spectral_centroid_hz": round(centroid, 1),
    }
    gates = []

    def gate(name, ok, value, limit):
        gates.append({"gate": name, "pass": bool(ok), "value": value, "limit": limit})

    rules = CATEGORY_RULES[cue.category]
    gate("format", fs == FS and sw == 2 and ch == rules["channels"], f"{fs} Hz/{8 * sw}-bit/{ch} ch", f"{FS} Hz/16-bit/{rules['channels']} ch")
    lo, hi = DURATION_RULES[(cue.category, cue.loop)]
    gate("duration", lo <= dur <= hi, round(dur, 3), f"{lo}-{hi} s")
    lw, hw = rules["target_window"]
    gate("target_in_category_window", lw <= cue.target <= hw, cue.target, f"{lw} to {hw} LUFS")
    measured = st[cue.measure]
    gate(f"loudness_{cue.measure}", measured is not None and abs(measured - cue.target) <= LOUDNESS_TOLERANCE_LU,
         r2(measured), f"{cue.target} +- {LOUDNESS_TOLERANCE_LU} LU")
    gate("true_peak", tp <= TRUE_PEAK_CEILING_DBTP, r2(tp), f"<= {TRUE_PEAK_CEILING_DBTP} dBTP")
    gate("no_clipping", m["full_scale_samples"] == 0, m["full_scale_samples"], "0 full-scale samples")
    gate("dc_offset", m["dc_offset_dbfs"] <= DC_LIMIT_DBFS, m["dc_offset_dbfs"], f"<= {DC_LIMIT_DBFS} dBFS")
    gate("hf_energy_above_18k", hf_db <= HF_LIMIT_DB, r2(hf_db), f"<= {HF_LIMIT_DB} dB re total")
    seam = None
    if cue.loop:
        s = seam_checks(x)
        seam = {k: (round(v, 6) if isinstance(v, float) else v) for k, v in s.items()}
        gate("loop_seam_jump", s["jump_ok"], round(s["jump"] * INT16_MAX, 1), f"<= {round(s['jump_ref'] * INT16_MAX, 1)} LSB (99.9th pct of sample steps)")
        gate("loop_seam_click", s["click_ok"], r2(s["click_db"]), f"<= {SEAM_CLICK_LIMIT_DB} dB re 99th pct HF window")
        gate("loop_seam_spectral", s["lsd_ok"], r2(s["lsd_db"]), f"<= {SEAM_LSD_FACTOR} x {r2(s['lsd_ref_db'])} dB")
    else:
        b = int(max(abs(int(q[:, 0].max(initial=0))), abs(int(q[:, 0].min(initial=0))),
                    abs(int(q[:, -1].max(initial=0))), abs(int(q[:, -1].min(initial=0)))))
        gate("starts_and_ends_silent", b <= BOUNDARY_LIMIT_LSB, b, f"<= {BOUNDARY_LIMIT_LSB} LSB")
        env = rms_envelope(x)
        fade_start = n - min(n_of(0.04), n // 4)
        tail_db = 20.0 * math.log10(max(env[fade_start], 1e-12) / max(env.max(), 1e-12))
        m["tail_level_db"] = r2(tail_db)
        gate("natural_tail", tail_db <= NATURAL_TAIL_LIMIT_DB, r2(tail_db),
             f"<= {NATURAL_TAIL_LIMIT_DB} dB re peak where the final fade starts")
    if cue.category == "Ambience":
        md = mains_drone_db(x)
        m["mains_drone_prominence_db"] = r2(md)
        gate("no_mains_drone", md <= MAINS_DRONE_LIMIT_DB, r2(md), f"<= {MAINS_DRONE_LIMIT_DB} dB at 50/60/100/120 Hz")
    return {"measurements": m, "gates": gates, "seam": seam, "pass": all(g["pass"] for g in gates)}


def loudness_note(cue: Cue, m: dict) -> str:
    if cue.loop:
        tgt = f"Normalised to {cue.target:.1f} LUFS integrated (ITU-R BS.1770-4, gated)."
    else:
        tgt = (f"Normalised to {cue.target:.1f} LUFS short-term max (BS.1770-4 / EBU Tech 3341 3 s window, "
               f"cue zero-padded = reading while the cue plays once in silence).")
    integ = "n/a (< 400 ms)" if m["integrated_lufs"] is None else f"{m['integrated_lufs']:.2f} LUFS"
    return (f"{tgt} Measured from the 16-bit file: integrated {integ}, short-term max {m['short_term_max_lufs']:.2f} LUFS, "
            f"momentary max {m['momentary_max_lufs']:.2f} LUFS, true peak {m['true_peak_dbtp']:.2f} dBTP (4x oversampled), "
            f"sample peak {m['sample_peak_dbfs']:.2f} dBFS, DC {m['dc_offset_dbfs']:.1f} dBFS. TPDF-dithered.")


def intended_mix(cue: Cue) -> dict:
    return {"bus": cue.bus, "default_volume": cue.volume, "spatialization": cue.spatial,
            "attenuation_preset": cue.attenuation, "concurrency": cue.concurrency}


def build_manifest(cue: Cue, result: dict, wav_path: Path, gen: dict) -> dict:
    m = result["measurements"]
    return {
        "schema_version": MANIFEST_SCHEMA,
        "asset_id": cue.id,
        "name": cue.name,
        "category": cue.category.lower(),
        "source_url": "",
        "creator": CREATOR,
        "license_id": LICENSE_ID,
        "license_url": "",
        "attribution_text": "",
        "date_verified_utc": PROVENANCE_DATE_UTC,
        "looping": cue.loop,
        "loudness_notes": loudness_note(cue, m),
        "caption_or_transcript": cue.caption,
        "local_file": cue.rel_path,
        "description": cue.description,
        "visual_equivalent": cue.visual,
        "duration_s": m["duration_s"],
        "channels": m["channels"],
        "sample_rate": m["sample_rate"],
        "bit_depth": m["bit_depth"],
        "seed": seed_for(cue.id),
        "loudness_target": {"measure": cue.measure, "lufs": cue.target, "tolerance_lu": LOUDNESS_TOLERANCE_LU,
                            "true_peak_ceiling_dbtp": TRUE_PEAK_CEILING_DBTP},
        "measurements": m,
        "gates_passed": result["pass"],
        "intended_mix": intended_mix(cue),
        "wav_sha256": file_sha256(wav_path),
        "provenance": {
            "source_type": "original",
            "method": "Deterministic procedural synthesis (additive tones, spectrally shaped noise, synthetic "
                      "decaying-noise reverb). No recorded, downloaded or third-party audio; no voice.",
            "generator": gen,
        },
    }


def write_json(path: Path, obj) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as fh:
        fh.write(json.dumps(obj, indent=2, ensure_ascii=True) + "\n")


def fmt(v, nd=1):
    return "n/a" if v is None else f"{v:.{nd}f}"


def update_doc(cues: list[Cue], results: dict) -> bool:
    if not DOC_PATH.exists():
        print(f"WARNING: {DOC_PATH} not found; generated tables not written")
        return False
    text = DOC_PATH.read_text(encoding="utf-8")
    rows = ["| ID | Category | Duration (s) | Ch | Loop | Gate measure | Target (LUFS) | Measured (LUFS) | "
            "Integrated (LUFS) | Momentary max (LUFS) | True peak (dBTP) | Caption |",
            "|---|---|---:|---:|---|---|---:|---:|---:|---:|---:|---|"]
    for c in cues:
        m = results[c.id]["measurements"]
        gm = m["integrated_lufs"] if c.loop else m["short_term_max_lufs"]
        rows.append(f"| `{c.id}` | {c.category} | {m['duration_s']:.2f} | {m['channels']} | {'yes' if c.loop else 'no'} | "
                    f"{'Integrated' if c.loop else 'Short-term max'} | {c.target:.1f} | {fmt(gm, 2)} | {fmt(m['integrated_lufs'])} | "
                    f"{fmt(m['momentary_max_lufs'])} | {fmt(m['true_peak_dbtp'])} | {c.caption} |")
    mix = ["| ID | Bus | Default volume | Spatialisation | Attenuation preset | Concurrency | Visual equivalent |",
           "|---|---|---:|---|---|---|---|"]
    for c in cues:
        mix.append(f"| `{c.id}` | {c.bus} | {c.volume:.2f} | {c.spatial} | {c.attenuation or '-'} | {c.concurrency} | {c.visual} |")
    for tag, body in (("CUE_TABLE", rows), ("MIX_TABLE", mix)):
        b, e = f"<!-- BEGIN GENERATED: {tag} -->", f"<!-- END GENERATED: {tag} -->"
        if b not in text or e not in text:
            print(f"WARNING: markers for {tag} missing in {DOC_PATH.name}")
            continue
        head, rest = text.split(b, 1)
        _, tail = rest.split(e, 1)
        text = head + b + "\n" + "\n".join(body) + "\n" + e + tail
    with open(DOC_PATH, "w", encoding="utf-8", newline="\n") as fh:
        fh.write(text)
    return True


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--verify-only", action="store_true", help="measure existing files, do not regenerate")
    ap.add_argument("--selftest", action="store_true", help="run the meter self-test only")
    ap.add_argument("--only", default="", help="comma-separated cue IDs (skips combined outputs)")
    args = ap.parse_args(argv)

    t_start = time.perf_counter()
    print(f"HOLOSPHERE VIRTUAL audio synthesis v{GENERATOR_VERSION} (python {platform.python_version()}, "
          f"numpy {np.__version__}, scipy {scipy.__version__})")
    st_results = selftest()
    for name, ok, detail in st_results:
        print(f"  [{'PASS' if ok else 'FAIL'}] selftest: {name} - {detail}")
    if not all(ok for _, ok, _ in st_results):
        print("ERROR: meter self-test failed; refusing to generate or verify audio")
        return 2
    if args.selftest:
        return 0

    only = {s.strip() for s in args.only.split(",") if s.strip()}
    unknown = only - {c.id for c in CUES}
    if unknown:
        print(f"ERROR: unknown cue IDs: {sorted(unknown)}")
        return 2
    cues = [c for c in CUES if not only or c.id in only]
    gen = {"script": "Tools/Audio/synthesize_audio.py", "script_sha256_lf": script_sha256(),
           "generator_version": GENERATOR_VERSION, "python": platform.python_version(),
           "numpy": np.__version__, "scipy": scipy.__version__}

    results, manifests, failures, total_bytes = {}, [], [], 0
    for c in cues:
        wav = REPO_ROOT / c.rel_path
        t0 = time.perf_counter()
        if not args.verify_only:
            q, clipped = render_cue(c)
            if clipped:
                failures.append(f"{c.id}: {clipped} samples clipped during quantisation")
            write_wav(wav, q)
        elif not wav.exists():
            failures.append(f"{c.id}: missing {c.rel_path}")
            continue
        res = analyze(c, wav)
        results[c.id] = res
        man = build_manifest(c, res, wav, gen)
        write_json(wav.with_suffix(".json"), man)
        manifests.append(man)
        total_bytes += wav.stat().st_size
        m = res["measurements"]
        bad = [g for g in res["gates"] if not g["pass"]]
        for g in bad:
            failures.append(f"{c.id}: gate '{g['gate']}' failed (value {g['value']}, limit {g['limit']})")
        gm = m["integrated_lufs"] if c.loop else m["short_term_max_lufs"]
        print(f"  [{'PASS' if not bad else 'FAIL'}] {c.id:<30} {m['duration_s']:7.2f} s  {m['channels']} ch  "
              f"{'loop' if c.loop else '    '}  {('I' if c.loop else 'S')} {fmt(gm, 2):>7} LUFS (target {c.target:.1f})  "
              f"M {fmt(m['momentary_max_lufs']):>6}  TP {fmt(m['true_peak_dbtp']):>6} dBTP  [{time.perf_counter() - t0:.1f} s]")

    if not only:
        if total_bytes > MAX_TOTAL_BYTES:
            failures.append(f"total size {total_bytes} B exceeds {MAX_TOTAL_BYTES} B")
        combined = {
            "schema_version": MANIFEST_SCHEMA,
            "set_name": "HOLOSPHERE VIRTUAL original sound set",
            "creator": CREATOR, "license_id": LICENSE_ID, "date_verified_utc": PROVENANCE_DATE_UTC,
            "generator": gen, "asset_count": len(manifests), "total_wav_bytes": total_bytes,
            "assets": manifests,
        }
        write_json(ART_DIR / "audio_manifest.json", combined)
        report = {
            "schema_version": MANIFEST_SCHEMA,
            "generator": gen,
            "method": {
                "loudness": "ITU-R BS.1770-4 K-weighting (48 kHz coefficients, Annex 1), channel weights 1.0. "
                            "Integrated: 400 ms blocks, 75 % overlap, absolute gate -70 LUFS, relative gate -10 LU. "
                            "Momentary 400 ms / short-term 3 s windows (EBU Tech 3341), 10 ms hop, zero-padded; "
                            "max reported. Mono files are measured as one channel (a mono file reads ~3 LU lower "
                            "than the same signal on two channels).",
                "true_peak": "4x polyphase oversampling (scipy.signal.resample_poly, Kaiser-windowed FIR); loops are "
                             "measured with circular padding so the seam is included.",
                "loop_seam": "Seam sample jump <= 99.9th percentile of |x[n+1]-x[n]| (min 3 LSB); HF click energy "
                             "(circular 2nd difference, 5 ms window on the seam) <= 99th percentile window + 3 dB; "
                             "log-spectral distance across the seam <= 1.25 x the max at 128 interior positions.",
                "dc": "|mean| per channel", "mains_drone": "mean power within +-1 Hz of 50/60/100/120 Hz vs mean power 5-15 Hz away (ambience only)",
            },
            "targets": {
                "Ambience": "-34 LUFS integrated", "Equipment": "-26 LUFS short-term max (per-cue offsets for hierarchy); loops integrated",
                "UI": "-28 LUFS short-term max (per-cue offsets for hierarchy)", "Music": "-30 LUFS integrated",
                "all": f"true peak <= {TRUE_PEAK_CEILING_DBTP} dBTP, DC <= {DC_LIMIT_DBFS} dBFS, no full-scale samples, "
                       f"loudness within +-{LOUDNESS_TOLERANCE_LU} LU of the per-cue target",
            },
            "selftest": [{"test": nm, "pass": ok, "detail": d} for nm, ok, d in st_results],
            "results": [{"asset_id": c.id, "category": c.category, "looping": c.loop,
                         "target": {"measure": c.measure, "lufs": c.target}, **results[c.id]} for c in cues if c.id in results],
            "summary": {"files": len(results), "total_wav_bytes": total_bytes, "failures": failures,
                        "all_passed": not failures},
        }
        write_json(ART_DIR / "loudness_report.json", report)
        update_doc(cues, results)

    elapsed = time.perf_counter() - t_start
    print(f"Files: {len(results)}  total WAV size: {total_bytes / 1e6:.2f} MB  elapsed: {elapsed:.1f} s")
    if failures:
        print("GATE FAILURES:")
        for f in failures:
            print(f"  - {f}")
        return 1
    print("All gates passed.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
