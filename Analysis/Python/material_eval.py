"""Material benchmark: what validate.py and vocalset_eval.py do not cover (added for release 0.3.0).

Suites (independent, run in parallel worker processes at below-normal priority):

  chords      chords of steady harmonic notes: energy away from the expected partials, relative to them (dB):
              off5 = outside +-5 Hz of every partial, off10c = outside max(5 Hz, 10 cents). Partial levels against an
              ideal chord synthesised at the target pitch (RMS dB, mean removed).
  attacks     synthetic drum hits, alone and over a sustained chord: pre-echo (energy 60..2 ms before the hit against
              the 60 ms after it), attack time (10-90 % of the 1 ms RMS envelope), peak level change.
  reference   instruments whose ideal transposition is known because they are synthesised: strings with independent
              vibrato, piano-like chord changes, overlapping plucked notes. Mean log-spectral distance (dB) to the
              ideal at two resolutions; "floor" = the ideal with other partial phases against itself.
  phase       source-filter vowel with natural phase, steady and with +-50 cent vibrato: error of the phase relations
              between harmonics (degrees, 0 = same waveform), pulse crest in 1.5-5 kHz against exact resampling.
  voicephase  the same phase-relation error on recorded singing (VocalSet), against the input's own relations.
  lowlatency  the Low Latency quality: reported latency, formant error with preservation, pitch, waveform shape.
  level       loudness change (ITU-R BS.1770 K-weighted, gated) on recorded singing.

Tolerances for the comparison with a previous release were fixed before the 0.3.0 work started (TOLERANCE below).

Usage (repository root):
    .venv/Scripts/python Analysis/Python/material_eval.py [--suite chords ...] [--exe path] [--vocalset ROOT]
                                                          [--set key=value ...] [--out file.json]
    .venv/Scripts/python Analysis/Python/material_eval.py --compare old.json new.json
"""
from __future__ import annotations

import os

for _v in ("OPENBLAS_NUM_THREADS", "OMP_NUM_THREADS", "MKL_NUM_THREADS"):
    os.environ.setdefault(_v, "1")  # one thread per worker process: the suites run in parallel

import argparse
import json
import math
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np
from scipy.io import wavfile
from scipy.signal import butter, lfilter, sosfiltfilt

ROOT = Path(__file__).resolve().parents[2]
RENDER = ROOT / "build" / "release" / "Tools" / ("zpitch_render.exe" if os.name == "nt" else "zpitch_render")
FS = 48000
SHIFTS = (-12, -5, 5, 12)

# Largest change that still counts as "same" (worse direction), per metric.
TOLERANCE = {"lsd": 0.3, "off5": 1.0, "off10c": 1.0, "level_rms": 0.5, "pre_echo": 1.5, "attack_ms": 1.0, "peak_change": 1.0,
             "shape_error": 3.0, "crest": 0.3, "voice_shape_error": 3.0, "latency": 0, "formant_error": 0.3,
             "pitch_cents": 0.5, "loudness_change": 0.5}
# Metrics whose distance from zero matters (either sign is an error).
ABSOLUTE = {"peak_change", "crest", "pitch_cents", "loudness_change"}

CHORDS = {
    "major triad": (261.63, 329.63, 392.0),
    "minor triad": (220.0, 261.63, 329.63),
    "low fifth": (98.0, 146.83),
    "wide tenth": (130.81, 261.63, 659.26),
    "major seventh": (174.61, 220.0, 261.63, 329.63),
}
VOICE_SINGERS = ("female2", "female5", "female8", "male3", "male6", "male8")
VOICE_TECHNIQUES = ("Scale straight", "Scale vibrato", "Excerpt vibrato", "Long tone messa di voce")


def low_priority() -> None:
    # Workers run below normal so that a DAW stays responsive; ZP_EVAL_NORMAL_PRIORITY=1 keeps the normal priority
    # (a PC busy with other work leaves almost nothing to a process below normal).
    if os.name == "nt" and not os.environ.get("ZP_EVAL_NORMAL_PRIORITY"):
        import ctypes

        k = ctypes.windll.kernel32
        k.GetCurrentProcess.restype = ctypes.c_void_p
        k.SetPriorityClass.argtypes = [ctypes.c_void_p, ctypes.c_uint32]
        k.SetPriorityClass(k.GetCurrentProcess(), 0x4000)


def render(x: np.ndarray, settings: dict, fs: int = FS, exe: str | None = None) -> tuple[np.ndarray, dict]:
    with tempfile.TemporaryDirectory() as d:
        src, dst = os.path.join(d, "in.wav"), os.path.join(d, "out.wav")
        wavfile.write(src, fs, x.astype(np.float32))
        cmd = [exe or str(RENDER), "--in", src, "--out", dst, "--align", "--block", "512"]
        for k, v in settings.items():
            cmd += ["--set", f"{k}={v}"]
        res = subprocess.run(cmd, capture_output=True, text=True)
        if res.returncode != 0:
            raise RuntimeError(f"zpitch_render failed: {res.stderr}")
        return wavfile.read(dst)[1].astype(np.float64), json.loads(Path(dst + ".json").read_text())


# ---------------------------------------------------------------------------------------------------------------
# Chords
def chord(freqs, ratio: float = 1.0, seconds: float = 2.5, fmax: float = 5000.0):
    """Sum of harmonic notes with 1/k partials (fixed random phases); partial list as (frequency, amplitude)."""
    rng = np.random.default_rng(5)
    t = np.arange(int(seconds * FS)) / FS
    x, partials = np.zeros_like(t), []
    for f in freqs:
        k = 1
        while k * f < fmax:
            x += np.sin(2 * np.pi * k * f * ratio * t + rng.uniform(0, 2 * np.pi)) / k
            partials.append((k * f * ratio, 1.0 / k))
            k += 1
    return 0.4 * x / np.abs(x).max(), partials


def chord_metrics(y: np.ndarray, ideal: np.ndarray, partials) -> dict:
    a, b = int(0.8 * FS), int(2.3 * FS)
    w = np.hanning(b - a)
    p, q = np.abs(np.fft.rfft(y[a:b] * w)) ** 2, np.abs(np.fft.rfft(ideal[a:b] * w)) ** 2
    f = np.arange(len(p)) * FS / (b - a)
    band = (f > 60) & (f < 11000)
    out = {}
    for name, tol in (("off5", lambda c: 5.0), ("off10c", lambda c: max(5.0, c * (2 ** (10 / 1200) - 1)))):
        near = np.zeros(len(f), bool)
        for c, _ in partials:
            near |= np.abs(f - c) <= tol(c)
        out[name] = 10 * math.log10(p[band & ~near].sum() / p[band & near].sum())
    top = max(amp for _, amp in partials)
    d = []
    for c, amp in partials:
        if amp < 0.01 * top or c > 10000:
            continue
        k = np.abs(f - c) <= 5.0
        d.append(10 * math.log10(p[k].sum() / q[k].sum()))
    out["level_rms"] = float(np.std(d))
    return out


# ---------------------------------------------------------------------------------------------------------------
# Instruments with a known ideal transposition
def instrument(name: str, ratio: float = 1.0, seed: int = 11, seconds: float = 2.4) -> np.ndarray:
    """Additive synthesis; `ratio` scales every partial frequency, all envelopes and vibratos stay in time."""
    rng, vib = np.random.default_rng(seed), np.random.default_rng(3)
    t = np.arange(int(seconds * FS)) / FS
    x = np.zeros_like(t)

    def note(f0, start, partials, decay, inharmonic=0.0, depth=0.0, rate=5.5, attack=0.004):
        s = int(start * FS)
        u = t[: len(t) - s]
        cents = depth * np.sin(2 * np.pi * rate * u + vib.uniform(0, 2 * np.pi)) * np.minimum(u / 0.3, 1.0)
        phi = 2 * np.pi * np.cumsum(f0 * 2 ** (cents / 1200)) / FS
        for k in range(1, partials + 1):
            fk = k * math.sqrt(1 + inharmonic * k * k)
            if fk * f0 > 6000:
                break
            env = np.minimum(u / attack, 1.0) * (np.exp(-u * (1.0 + 0.35 * k) / decay) if decay else 1.0)
            x[s:] += env / k ** 1.1 * np.sin(ratio * fk * phi + rng.uniform(0, 2 * np.pi))

    if name == "strings":
        for f, rate, depth in ((220.0, 5.2, 18.0), (261.63, 5.7, 22.0), (329.63, 6.1, 20.0), (440.0, 5.4, 16.0)):
            note(f, 0.0, 14, 0.0, depth=depth, rate=rate, attack=0.12)
    elif name == "piano chords":
        for i, c in enumerate(((130.81, 164.81, 196.0, 261.63), (110.0, 164.81, 220.0, 261.63), (87.31, 174.61, 220.0, 261.63), (98.0, 146.83, 196.0, 246.94))):
            for f in c:
                note(f, 0.05 + 0.55 * i, 18, 0.9, inharmonic=0.0004)
    elif name == "plucked arpeggio":
        for i, f in enumerate((164.81, 196.0, 246.94, 329.63, 392.0, 493.88, 392.0, 329.63, 246.94, 196.0, 164.81, 246.94, 329.63, 392.0)):
            note(f, 0.05 + 0.15 * i, 16, 0.35, inharmonic=0.0001, attack=0.002)
    return 0.4 * x / np.abs(x).max()


def log_spectral_distance(y: np.ndarray, ideal: np.ndarray) -> float:
    out = []
    for n in (1024, 4096):
        w = np.hanning(n)
        i = np.arange(int(0.2 * FS), min(len(y), len(ideal)) - n - int(0.05 * FS), n // 4)
        a = 20 * np.log10(np.abs(np.fft.rfft(y[i[:, None] + np.arange(n)] * w)) + 1e-9)
        b = 20 * np.log10(np.abs(np.fft.rfft(ideal[i[:, None] + np.arange(n)] * w)) + 1e-9)
        k = (b > b.max(axis=1, keepdims=True) - 50) & (np.arange(n // 2 + 1) * FS / n < 9000)
        out.append(np.minimum(np.abs(a - b), 40.0)[k].mean())
    return float(np.mean(out))


INSTRUMENTS = ("strings", "piano chords", "plucked arpeggio")


# ---------------------------------------------------------------------------------------------------------------
# Attacks
def hits(pad: bool):
    rng = np.random.default_rng(2)
    n = int(3.0 * FS)
    x, t = np.zeros(n), np.arange(int(0.4 * FS)) / FS
    onsets = [int(FS * (0.5 + 0.5 * i)) for i in range(4)]
    for o in onsets:
        x[o: o + len(t)] += 0.5 * np.exp(-t / 0.03) * rng.normal(0, 0.4, len(t)) + 0.5 * np.exp(-t / 0.08) * np.sin(2 * np.pi * 180 * t)
    x *= 0.6 / np.abs(x).max()
    if pad:
        x = x + 0.15 * chord(CHORDS["minor triad"], seconds=3.0)[0][:n]
    return x, onsets


def attack_metrics(y: np.ndarray, x: np.ndarray, onsets, pad: bool) -> dict:
    m = FS // 1000

    def envelope(s, o):
        return np.sqrt(np.add.reduceat(s[o - 60 * m: o + 60 * m] ** 2, np.arange(0, 120 * m, m)) / m)

    pre, att, peak = [], [], []
    for o in onsets:
        pre.append(10 * math.log10((np.sum(y[o - 60 * m: o - 2 * m] ** 2) + 1e-20) / (np.sum(y[o: o + 60 * m] ** 2) + 1e-20)))
        e, r = envelope(y, o), envelope(x, o)
        base = np.median(e[:40]) if pad else 0.0
        g = np.maximum(e - base, 0.0)
        i = int(np.argmax(g >= 0.9 * g.max()))
        j = i
        while j > 0 and g[j] > 0.1 * g.max():
            j -= 1
        att.append(i - j)
        peak.append(20 * math.log10(e.max() / r.max()))
    out = dict(attack_ms=float(np.median(att)), peak_change=float(np.median(peak)))
    if not pad:
        out["pre_echo"] = float(np.median(pre))
    return out


# ---------------------------------------------------------------------------------------------------------------
# Phase relations between harmonics
def harmonic_fit(y: np.ndarray, centre: int, f0: float, slope: float, fs: int, periods: float = 3.0, fmax: float = 4000.0):
    """Least-squares harmonic amplitudes and phases (at the window centre) with a linear frequency change."""
    half = int(0.5 * periods * fs / f0)
    if centre - half < 0 or centre + half >= len(y):
        return None
    t = np.arange(-half, half + 1) / fs
    phi = 2 * np.pi * (f0 * t + 0.5 * slope * t * t)
    k = np.arange(1, max(3, int(fmax / f0)) + 1)
    c, s = np.cos(np.outer(phi, k)), np.sin(np.outer(phi, k))
    a = np.concatenate([c, s], axis=1)
    g = a.T @ a
    g[np.diag_indices_from(g)] += 1e-9 * len(t)
    z = np.linalg.solve(g, a.T @ y[centre - half: centre + half + 1])
    n = len(k)
    return np.hypot(z[:n], z[n:]), np.arctan2(-z[n:], z[:n])


def relation_error(fit_in, fit_out) -> float:
    """Amplitude-weighted mean |delta_h(out) - delta_h(in)| in degrees, delta_h = theta_h - h theta_1."""
    (ai, ti), (ao, to) = fit_in, fit_out
    n = min(len(ai), len(ao))
    h = np.arange(1, n + 1)
    d = np.abs(np.angle(np.exp(1j * ((to[:n] - h * to[0]) - (ti[:n] - h * ti[0])))))
    w = ao[:n] * (ai[:n] > 0.01 * ai.max())
    return float(np.degrees(np.sum(w[1:] * d[1:]) / max(np.sum(w[1:]), 1e-12)))


def band_crest(y: np.ndarray, fs: int, period: int, a: int, b: int) -> float:
    z = sosfiltfilt(butter(4, [1500.0, 5000.0], btype="band", fs=fs, output="sos"), y)
    v = [20 * math.log10(np.abs(z[i: i + period]).max() / math.sqrt(np.mean(z[i: i + period] ** 2) + 1e-20)) for i in range(a, b - period, period)]
    return float(np.median(v))


def phase_case(f0: float, cents: float, st: float, settings: dict, exe) -> dict:
    import pghi_eval as P

    x, _, f0t = P.glottal_vowel(f0, 2.2, vibrato_cents=cents)
    slope = np.gradient(f0t) * FS
    r = 2.0 ** (st / 12)
    y, _ = render(x, dict(settings, pitch=st, preserve=0.0), exe=exe)
    err = []
    for c in range(int(0.6 * FS), int(1.9 * FS), int(0.013 * FS)):
        a = harmonic_fit(x, c, f0t[c], slope[c], FS)
        b = harmonic_fit(y, c, r * f0t[c], r * slope[c], FS)
        if a and b:
            err.append(relation_error(a, b))
    # Exact resampling keeps the waveform: its pulse crest is the reference.
    t = np.arange(int(len(x) / r)) * r
    xr = np.interp(t, np.arange(len(x)), x) if r < 1 else None
    if xr is None:
        from scipy.signal import resample_poly

        xr = resample_poly(x, 1000, int(round(1000 * r)))
    out = dict(shape_error=float(np.mean(err)))
    out["crest"] = band_crest(y, FS, int(FS / (f0 * r)), int(0.6 * FS), int(1.9 * FS)) - band_crest(xr, FS, int(FS / (f0 * r)), int(0.6 * FS / r), int(1.9 * FS / r))
    return out


def voice_items(root: Path) -> list[dict]:
    import vocalset_eval as E

    return [i for i in E.find_files(root, False) if i["singer"] in VOICE_SINGERS and i["technique"] in VOICE_TECHNIQUES]


def voice_phase_case(path: str, configs: dict, shifts, exe) -> list[dict]:
    """Phase-relation error on a recording. The f0 contour comes from normalised cross-correlation (independent of the
    plugin's tracker); windows need NCCF > 0.95, a continuous contour and a visible fundamental."""
    import vocalset_eval as E

    fs, x = E.load(path)
    x = x[: 4 * fs]
    hop = int(0.01 * fs)
    f0, st = E.nccf_f0(x, fs, hop)
    ok = (st > 0.95) & (f0 > 0) & E.energy_gate(x, fs, hop, len(st))
    lf = np.log(np.maximum(f0, 1.0))
    centres = (np.arange(len(f0)) * hop + 0.02 * fs + 0.5 * fs / np.maximum(f0, 60.0)).astype(int)
    windows = []
    for i in range(2, len(f0) - 2):
        if ok[i - 2: i + 3].all() and np.abs(np.diff(lf[i - 2: i + 3])).max() < 0.03:
            slope = f0[i] * np.polyfit(np.arange(-2, 3) * hop / fs, lf[i - 2: i + 3], 1)[0]
            a = harmonic_fit(x, centres[i], f0[i], slope, fs)
            if a and a[0][0] > 0.03 * a[0].max():
                windows.append((centres[i], f0[i], slope, a))
    rows = []
    for name, cfg in configs.items():
        for s in shifts:
            r = 2.0 ** (s / 12)
            y, _ = render(x, dict(cfg, pitch=s, preserve=0.0), fs=fs, exe=exe)
            e = []
            for c, f, sl, a in windows:
                b = harmonic_fit(y, c, r * f, r * sl, fs)
                if b and b[0][0] > 0.02 * b[0].max():
                    e.append(relation_error(a, b))
            rows.append(dict(config=name, shift=s, windows=len(e), voice_shape_error=float(np.median(e)) if len(e) > 20 else float("nan")))
    return rows


# ---------------------------------------------------------------------------------------------------------------
# Loudness (ITU-R BS.1770-4: K weighting, 400 ms blocks with 75 % overlap, absolute and relative gates)
def loudness(x: np.ndarray, fs: int) -> float:
    def shelf():
        g, q, fc = 3.999843853973347, 0.7071752369554196, 1681.974450955533
        k = math.tan(math.pi * fc / fs)
        vh, vb = 10 ** (g / 20), 10 ** (g / 20 * 0.4996667741545416)
        a0 = 1 + k / q + k * k
        return [(vh + vb * k / q + k * k) / a0, 2 * (k * k - vh) / a0, (vh - vb * k / q + k * k) / a0], [1.0, 2 * (k * k - 1) / a0, (1 - k / q + k * k) / a0]

    def high():
        q, fc = 0.5003270373238773, 38.13547087602444
        k = math.tan(math.pi * fc / fs)
        a0 = 1 + k / q + k * k
        return [1.0, -2.0, 1.0], [1.0, 2 * (k * k - 1) / a0, (1 - k / q + k * k) / a0]

    y = lfilter(*high(), lfilter(*shelf(), x))
    n, h = int(0.4 * fs), int(0.1 * fs)
    c = np.concatenate([[0.0], np.cumsum(y * y)])
    s = np.arange(0, len(y) - n, h)
    z = (c[s + n] - c[s]) / n
    z = z[-0.691 + 10 * np.log10(z + 1e-20) > -70]
    if not len(z):
        return float("nan")
    z = z[10 * np.log10(z) > 10 * math.log10(z.mean()) - 10]
    return -0.691 + 10 * math.log10(z.mean())


# ---------------------------------------------------------------------------------------------------------------
# Cases
PV_CONFIGS = {"Transparent / Balanced / PV": dict(mode="Transparent", quality="Balanced", algorithm="Phase Vocoder"),
              "Transparent / High / PV": dict(mode="Transparent", quality="High Quality", algorithm="Phase Vocoder")}


def run_case(job) -> list[dict]:
    suite, args, extra, exe = job
    if suite == "chords":
        name, cname, cfg, st = args
        x, _ = chord(CHORDS[name])
        ideal, partials = chord(CHORDS[name], 2.0 ** (st / 12))
        y, _ = render(x, dict(cfg, pitch=st, **extra), exe=exe)
        return [dict(suite=suite, material=name, config=cname, shift=st, **chord_metrics(y, ideal, partials))]
    if suite == "reference":
        name, cname, cfg, st = args
        r = 2.0 ** (st / 12)
        y, _ = render(instrument(name), dict(cfg, pitch=st, **extra), exe=exe)
        return [dict(suite=suite, material=name, config=cname, shift=st, lsd=log_spectral_distance(y, instrument(name, r)),
                     floor=log_spectral_distance(instrument(name, r, seed=12), instrument(name, r)))]
    if suite == "attacks":
        pad, cname, cfg, st = args
        x, onsets = hits(pad)
        y, _ = render(x, dict(cfg, pitch=st, **extra), exe=exe)
        return [dict(suite=suite, material="hits over chord" if pad else "hits", config=cname, shift=st, **attack_metrics(y, x, onsets, pad))]
    if suite == "phase":
        f0, cents, cname, cfg, st = args
        return [dict(suite=suite, material=f"vowel {f0:.0f} Hz, vibrato {cents:.0f}", config=cname, shift=st, **phase_case(f0, cents, st, dict(cfg, **extra), exe))]
    if suite == "voicephase":
        item, = args
        cfgs = {k: dict(v, **extra) for k, v in PV_CONFIGS.items()}
        rows = voice_phase_case(item["path"], cfgs, (-5, 5, 12), exe)
        rows += voice_phase_case(item["path"], {"PSOLA (reference)": dict(mode="Vocal", quality="Balanced", algorithm="PSOLA", **extra)}, (-5, 5, 12), exe)
        return [dict(suite=suite, material=f"{item['singer']} {item['technique']}", technique=item["technique"], **r) for r in rows]
    if suite == "lowlatency":
        import validate as V

        f0, st = args
        x = V.vowel(f0, 2.5)
        r = 2.0 ** (st / 12)
        cfg = dict(mode="Vocal", quality="Low Latency", pitch=st, **extra)
        y, meta = render(x, dict(cfg, preserve=1.0), exe=exe)
        seg = y[int(0.8 * FS): len(y) - int(0.1 * FS)]
        d = [lv - 20 * math.log10(V.envelope_at(k * f0 * r)) for k, lv in V.harmonic_levels_db(seg, f0 * r).items()
             if 300 <= k * f0 * r <= 3500 and 300 <= k * f0 <= 3500]
        return [dict(suite=suite, material=f"vowel {f0:.0f} Hz", config="Vocal / Low Latency / Auto", shift=st, latency=meta["latencySamples"],
                     formant_error=float(np.std(d)), pitch_cents=V.cents(V.periodicity_frequency(seg, f0 * r), f0 * r),
                     **phase_case(f0, 0.0, st, dict(mode="Vocal", quality="Low Latency", **extra), exe))]
    if suite == "level":
        import vocalset_eval as E

        item, = args
        fs, x = E.load(item["path"])
        ref = loudness(x, fs)
        rows = []
        for cname, cfg in {"Vocal / Balanced / Auto": dict(mode="Vocal", quality="Balanced"), "Transparent / High / PV": PV_CONFIGS["Transparent / High / PV"]}.items():
            for st in SHIFTS:
                y, _ = render(x, dict(cfg, pitch=st, preserve=1.0, **extra), fs=fs, exe=exe)
                rows.append(dict(suite=suite, material=f"{item['singer']} {item['technique']}", config=cname, shift=st, loudness_change=loudness(y, fs) - ref))
        return rows
    raise ValueError(suite)


def build_jobs(suites, vocalset: Path | None, extra: dict, exe: str | None) -> list:
    poly = {"Polyphonic / Balanced": dict(mode="Polyphonic", quality="Balanced"), "Polyphonic / High": dict(mode="Polyphonic", quality="High Quality"),
            "Vocal / Balanced (default)": dict(mode="Vocal", quality="Balanced")}
    drums = {f"{m} / {q}": dict(mode=m, quality=k) for m in ("Polyphonic", "Transient Preserve") for q, k in (("Balanced", "Balanced"), ("High", "High Quality"))}
    jobs = []
    if "chords" in suites:
        jobs += [("chords", (c, n, cfg, s), extra, exe) for c in CHORDS for n, cfg in poly.items() for s in SHIFTS]
    if "reference" in suites:
        jobs += [("reference", (m, n, cfg, s), extra, exe) for m in INSTRUMENTS for n, cfg in poly.items() if n.startswith("Poly") for s in SHIFTS]
    if "attacks" in suites:
        jobs += [("attacks", (p, n, cfg, s), extra, exe) for p in (False, True) for n, cfg in drums.items() for s in (-5, 5)]
    if "phase" in suites:
        jobs += [("phase", (f, v, n, cfg, s), extra, exe) for f, v in ((110.0, 0.0), (220.0, 0.0), (130.0, 50.0), (220.0, 50.0), (330.0, 50.0))
                 for n, cfg in PV_CONFIGS.items() for s in SHIFTS]
    if "lowlatency" in suites:
        jobs += [("lowlatency", (f, s), extra, exe) for f in (110.0, 150.0, 220.0) for s in SHIFTS]
    if vocalset is not None:
        for s in ("voicephase", "level"):
            if s in suites:
                jobs += [(s, (i,), extra, exe) for i in voice_items(vocalset)]
    return jobs


def summary(rows: list[dict]) -> None:
    groups: dict = {}
    for r in rows:
        groups.setdefault((r["suite"], r["config"]), []).append(r)
    for (suite, config), g in groups.items():
        keys = [k for k in TOLERANCE if any(k in r for r in g)]
        cells = []
        for k in keys:
            v = [r[k] for r in g if k in r and r[k] == r[k]]
            if v:
                cells.append(f"{k} {np.mean(v):.2f} [{min(v):.2f} .. {max(v):.2f}]")
        print(f"{suite:11s} {config:28s} n {len(g):3d}  " + "   ".join(cells))


def compare(old: dict, new: dict) -> int:
    index = {(r["suite"], r["material"], r["config"], r["shift"]): r for r in old["rows"]}
    worse, better, same = [], [], 0
    for r in new["rows"]:
        o = index.get((r["suite"], r["material"], r["config"], r["shift"]))
        if o is None:
            continue
        for k, tol in TOLERANCE.items():
            if k not in r or k not in o or o[k] != o[k] or r[k] != r[k]:
                continue
            a, b = (abs(o[k]), abs(r[k])) if k in ABSOLUTE else (o[k], r[k])
            line = f"{r['suite']} / {r['material']} / {r['config']} / {r['shift']:+d} {k}: {o[k]:.2f} -> {r[k]:.2f}"
            if b - a > tol:
                worse.append(line)
            elif a - b > tol:
                better.append(line)
            else:
                same += 1
    print(f"== improved ({len(better)}), unchanged within tolerance ({same}), regressed ({len(worse)})")
    for w in worse:
        print("  - " + w)
    return 1 if worse else 0


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--suite", nargs="*", default=["chords", "reference", "attacks", "phase", "voicephase", "lowlatency", "level"])
    ap.add_argument("--exe")
    ap.add_argument("--vocalset")
    ap.add_argument("--set", action="append", default=[])
    ap.add_argument("--workers", type=int, default=7)
    ap.add_argument("--out", default=str(ROOT / "Analysis" / "Reports" / "generated" / "material.json"))
    ap.add_argument("--compare", nargs=2)
    args = ap.parse_args()
    if args.compare:
        return compare(*(json.loads(Path(p).read_text()) for p in args.compare))
    extra = dict(s.split("=", 1) for s in args.set)
    jobs = build_jobs(args.suite, Path(args.vocalset) if args.vocalset else None, extra, args.exe)
    t0 = time.time()
    with ProcessPoolExecutor(args.workers, initializer=low_priority) as ex:
        rows = [r for part in ex.map(run_case, jobs, chunksize=1) for r in part]
    summary(rows)
    out = Path(args.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(dict(generated=time.strftime("%Y-%m-%d"), seconds=round(time.time() - t0, 1), settings=extra, rows=rows), indent=1))
    print(f"{len(rows)} rows in {time.time() - t0:.0f} s -> {out.name}")
    return 0


if __name__ == "__main__":
    sys.path.insert(0, str(Path(__file__).parent))
    sys.exit(main())
