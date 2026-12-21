"""What a transposition does to a voice, harmonic by harmonic. Criteria and tolerances fixed on release 0.3.0, before the
work on 0.4.0 started; the same signals, metrics and tolerances judge every engine and every version.

Suites
  synthetic   source-filter voices with a known ideal: harmonics with the amplitude and the phase of the vocal tract at
              their own frequency, moving formants, vibrato, aspiration noise. The ideal transposition is the same voice
              at the new pitch.
  creaky      the same voices with periods that alternate (every second pulse weaker and displaced), from a trace of
              alternation to a full octave below. Which octave is "the" pitch is a matter of taste; the ideal
              transposition keeps the alternation as it is.
  recorded    VocalSet singing and speech (not included; --vocalset <...>/VocalSet/FULL). No ideal exists: the output is
              compared with the input at the same absolute frequency.
  speech      creaky frames of PTDB-TUG (not included; --ptdb <...>/PTDB-TUG/extracted/"SPEECH DATA"): where the audio
              has a visible second series of harmonics half-way between those of the higher octave.

Metrics (dB unless stated)
  env_dynamic   level of every output harmonic against the reference envelope, RMS over frames and harmonics after the
                mean of each frame is taken away. Reference: the true envelope (synthetic) or the line through the
                levels of the input harmonics (recorded).
  env_static    the same error averaged over the frames first: a constant change of timbre.
  noise         what lies half-way between the harmonics against the reference at the same frequency (signed; 0 = the
                breath of the voice is kept), after the mean gain of the harmonics is taken away.
  phase         degrees, synthetic only: phase of the harmonics against the ideal, weighted by amplitude, after the best
                shift in time. 0 = the pulses of the ideal voice, 90 = random phases.
  octave        creaky and speech: level of the second series against the first, output against input (or ideal), mean
                of the absolute error over the frames. A wrong octave removes the series or makes it as strong as the
                first one.

The pitch track of the recordings comes from normalised cross-correlation (independent of the plugin). Every signal is
read along that track, so that vibrato and glides do not smear the spectrum.

    .venv/Scripts/python Analysis/Python/voice_eval.py --vocalset "<path>/VocalSet/FULL" --out new.json
    .venv/Scripts/python Analysis/Python/voice_eval.py --compare old.json new.json
"""
from __future__ import annotations

import os

for _v in ("OPENBLAS_NUM_THREADS", "OMP_NUM_THREADS", "MKL_NUM_THREADS"):
    os.environ.setdefault(_v, "1")

import argparse
import json
import math
import sys
import time
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np
from scipy.ndimage import map_coordinates, spline_filter1d

sys.path.insert(0, str(Path(__file__).parent))
import material_eval as M  # noqa: E402

FS = 48000
SHIFTS = (-12, -5, 5, 12)
CYCLES = 8        # window length in periods: the point between two harmonics is four bins from both
FMAX = 5000.0     # harmonics above are not judged
CONFIGS = {
    "Vocal / Balanced / Auto": dict(mode="Vocal", quality="Balanced"),
    "Vocal / Balanced / PV": dict(mode="Vocal", quality="Balanced", algorithm="Phase Vocoder"),
    "Vocal / Balanced / PSOLA": dict(mode="Vocal", quality="Balanced", algorithm="PSOLA"),
    "Transparent / High / PV": dict(mode="Transparent", quality="High Quality", algorithm="Phase Vocoder"),
    "Vocal / Low Latency / Auto": dict(mode="Vocal", quality="Low Latency"),
}
# Largest change in the worse direction that still counts as "same".
TOLERANCE = {"env_dynamic": 0.3, "env_static": 0.3, "noise": 1.0, "phase": 3.0, "octave": 0.7}
ABSOLUTE = {"noise"}


# ---------------------------------------------------------------------------------------------------------------
# Spectra along a pitch track
def blackman_harris(n: int) -> np.ndarray:
    t = 2 * np.pi * np.arange(n) / n
    return 0.35875 - 0.48829 * np.cos(t) + 0.14128 * np.cos(2 * t) - 0.01168 * np.cos(3 * t)


class Reader:
    """Harmonics and what lies between them, read along the cycles of a pitch track (cycles[n] = turns of the
    fundamental up to sample n; the signal under test turns `ratio` times as fast)."""

    def __init__(self, y: np.ndarray, cycles: np.ndarray, ratio: float, fs: int):
        self.spline = spline_filter1d(y, order=3)
        self.cycles, self.ratio, self.fs = cycles, ratio, fs

    def frame(self, centre: int, f0: float):
        """(frequencies, harmonic levels dB, complex amplitudes at the centre, half-way frequencies, noise density dB)"""
        f = f0 * self.ratio
        per = 1 << int(math.ceil(math.log2(2.3 * (FMAX + f) / f)))
        n = CYCLES * per
        p = self.cycles[centre] + (np.arange(n) - n // 2) / (per * self.ratio)
        if p[0] <= self.cycles[0] or p[-1] >= self.cycles[-1]:
            return None
        lo = int(np.searchsorted(self.cycles, p[0])) - 1
        hi = int(np.searchsorted(self.cycles, p[-1])) + 1
        at = np.interp(p, self.cycles[lo:hi + 1], np.arange(lo, hi + 1))
        s = map_coordinates(self.spline, [at], order=3, prefilter=False, mode="nearest")
        w = blackman_harris(n)
        z = np.fft.rfft(np.roll(s * w, -(n // 2)))
        m = np.abs(z)
        k = np.arange(1, int(FMAX / f) + 1)
        b = k * CYCLES
        near = m[b[:, None] + np.arange(-2, 3)]
        i = np.clip(near.argmax(1), 1, 3)
        r = np.arange(len(k))
        a0, b0, c0 = (np.log(near[r, i + j] + 1e-30) for j in (-1, 0, 1))
        d = a0 - 2 * b0 + c0
        off = np.where(d < -1e-12, np.clip(0.5 * (a0 - c0) / np.where(d < -1e-12, d, -1.0), -0.5, 0.5), 0.0)
        level = 20 * np.log10(2 / w.sum()) + 20 / math.log(10) * (b0 - 0.25 * (a0 - c0) * off)
        mid = b - CYCLES // 2
        noise = 10 * np.log10(2 * m[mid] ** 2 / (np.sum(w ** 2) * per * f) + 1e-30)
        return k * f, level, 2 * z[b] / w.sum(), (k - 0.5) * f, noise


def rms(v) -> float:
    v = np.asarray(v)
    return float(np.sqrt(np.mean(v ** 2))) if len(v) else float("nan")


GRID = np.geomspace(300.0, 4500.0, 44)
BANDS = ((500.0, 1500.0), (1500.0, 3000.0), (3000.0, 5000.0))


def envelope_errors(frames: list) -> dict:
    """frames: (frequencies, output levels, reference levels, weight mask)."""
    each, curves = [], []
    for f, lo, ref, ok in frames:
        if ok.sum() < 4:
            continue
        e = lo - ref
        e = e - e[ok].mean()
        each.append(e[ok])
        inside = (GRID >= f[ok][0]) & (GRID <= f[ok][-1])
        curves.append(np.where(inside, np.interp(np.log(GRID), np.log(f[ok]), e[ok]), np.nan))
    if len(each) < 5:
        return dict(env_dynamic=float("nan"), env_static=float("nan"), frames=len(each))
    c = np.array(curves)
    seen = np.isfinite(c).sum(0) >= 0.3 * len(c)
    mean = np.nanmean(c[:, seen], 0)
    return dict(env_dynamic=rms(np.concatenate(each)), env_static=rms(mean - mean.mean()), frames=len(each))


# ---------------------------------------------------------------------------------------------------------------
# Synthetic voices
VOWELS = {
    "a": ((730, 90), (1090, 110), (2440, 160), (3400, 250), (4500, 300)),
    "i": ((290, 60), (2250, 110), (2950, 170), (3500, 250), (4600, 300)),
    "o": ((480, 70), (820, 90), (2550, 160), (3300, 250), (4500, 300)),
    "e": ((480, 70), (1850, 110), (2550, 160), (3500, 250), (4500, 300)),
}
VOICES = [("steady 100", 100.0, 0.0, "a", "a"), ("vibrato 130", 130.0, 40.0, "a", "e"), ("glide 150", 150.0, -5.0, "o", "a"),
          ("steady 220", 220.0, 0.0, "e", "i"), ("vibrato 260", 260.0, 50.0, "o", "a"), ("vibrato 400", 400.0, 60.0, "a", "a"), ("steady 600", 600.0, 0.0, "a", "o")]


def tract(f: np.ndarray, formants) -> np.ndarray:
    """Complex response of the vocal tract with the radiated glottal slope (-12 dB per octave above 150 Hz, one real pole
    pair, minus the radiation): minimum phase throughout."""
    s = 2j * np.pi * np.asarray(f, dtype=np.float64)
    h = np.ones_like(s)
    for fc, bw in formants:
        p = -np.pi * bw + 2j * np.pi * fc
        h = h * (abs(p) ** 2) / ((s - p) * (s - np.conj(p)))
    g = 2 * np.pi * 150.0
    return h * s / g / (1 + s / g) ** 2


def synthetic_voice(f0: float, movement: float, first: str, last: str, ratio: float, breath: float = 0.004, seconds: float = 2.6, seed: int = 4):
    """(signal, f0 track, function (frequencies, sample) -> ideal complex envelope). movement: vibrato depth in cents, or
    a glide in semitones when negative. The formants go from one vowel to the other between 1.0 and 1.6 s."""
    n = int(seconds * FS)
    t = np.arange(n) / FS
    if movement >= 0:
        track = f0 * 2 ** (movement / 1200 * np.sin(2 * np.pi * 5.3 * t + 0.4))
    else:
        track = f0 * 2 ** (movement / 12 * np.clip((t - 0.5) / 1.6, 0, 1))
    track = track * ratio
    phi = 2 * np.pi * np.cumsum(track) / FS
    mix = np.clip((t - 1.0) / 0.6, 0.0, 1.0)
    mix = mix * mix * (3 - 2 * mix)
    step = 96
    ti = np.arange(0, n + step, step)
    fi = [tuple((a[0] + (b[0] - a[0]) * m, a[1] + (b[1] - a[1]) * m) for a, b in zip(VOWELS[first], VOWELS[last]))
          for m in np.interp(ti, np.arange(n), mix)]
    x = np.zeros(n)
    top = int(min(10000.0, 0.45 * FS) / track.min())
    tr = np.interp(ti, np.arange(n), track)
    for k in range(1, top + 1):
        h = np.array([tract(np.array([k * v]), g)[0] if k * v < 10000.0 else 0.0 for v, g in zip(tr, fi)])
        a = np.interp(np.arange(n), ti, np.abs(h))
        p = np.interp(np.arange(n), ti, np.unwrap(np.angle(h)))
        x += a * np.cos(k * phi + p)
    scale = 1.0
    if breath > 0:
        # Aspiration: white noise through the same tract (overlap-add of short frames).
        rng = np.random.default_rng(seed)
        e = rng.normal(0, 1, n + 2048)
        size, hop = 1024, 256
        w = np.hanning(size + 1)[:-1]
        y = np.zeros(n + 2048)
        f = np.arange(size // 2 + 1) * FS / size
        for s in range(0, n, hop):
            h = tract(np.maximum(f, 1.0), fi[min(s // step, len(fi) - 1)])
            y[s: s + size] += np.fft.irfft(np.fft.rfft(e[s: s + size] * w) * h, size) * w / 1.5
        x = x + breath * math.sqrt(FS / 2) * y[:n]
    ideal = lambda freqs, sample: tract(freqs, fi[int(round(sample / step))])  # noqa: E731
    return x * scale, track, ideal


# (name, f0 of the higher octave, vibrato cents or glide, vowels, weaker pulse 0..1, displacement in periods)
CREAKY = [("creak 180, trace", 180.0, 15.0, "a", "e", 0.10, 0.004), ("creak 150, light", 150.0, -2.0, "o", "a", 0.25, 0.01),
          ("creak 200, half", 200.0, 20.0, "e", "a", 0.45, 0.02), ("creak 240, strong", 240.0, 10.0, "a", "o", 0.70, 0.0),
          ("creak 120, half", 120.0, 10.0, "a", "a", 0.45, 0.01), ("creak 320, light", 320.0, 30.0, "a", "e", 0.25, 0.01)]


def alternation(k: np.ndarray, weaker: float, displaced: float) -> np.ndarray:
    """Fourier coefficients (index k on the grid of the lower octave, k even = harmonics of the higher one) of two pulses
    per long period: 1 + a at 0 and 1 - a half a long period later, displaced by a fraction of the short period."""
    return 0.5 * ((1 + weaker) + (1 - weaker) * np.exp(-1j * np.pi * k * (1 + displaced)))


def creaky_voice(spec, ratio: float, seconds: float = 2.6):
    """The voice on the grid of the lower octave; the alternation belongs to the source and moves with the pitch."""
    name, f0, movement, first, last, weaker, displaced = spec
    n = int(seconds * FS)
    t = np.arange(n) / FS
    track = f0 * 2 ** (movement / 1200 * np.sin(2 * np.pi * 5.3 * t + 0.4)) if movement >= 0 else f0 * 2 ** (movement / 12 * np.clip((t - 0.5) / 1.6, 0, 1))
    low = 0.5 * track * ratio
    phi = 2 * np.pi * np.cumsum(low) / FS
    mix = np.clip((t - 1.0) / 0.6, 0.0, 1.0)
    mix = mix * mix * (3 - 2 * mix)
    step = 96
    ti = np.arange(0, n + step, step)
    fi = [tuple((a[0] + (b[0] - a[0]) * m, a[1] + (b[1] - a[1]) * m) for a, b in zip(VOWELS[first], VOWELS[last])) for m in np.interp(ti, np.arange(n), mix)]
    lt = np.interp(ti, np.arange(n), low)
    x = np.zeros(n)
    for k in range(1, int(9000.0 / low.min()) + 1):
        c = alternation(np.array([k]), weaker, displaced)[0]
        h = np.array([tract(np.array([k * v]), g)[0] if k * v < 9000.0 else 0.0 for v, g in zip(lt, fi)]) * c
        x += np.interp(np.arange(n), ti, np.abs(h)) * np.cos(k * phi + np.interp(np.arange(n), ti, np.unwrap(np.angle(h))))
    rng = np.random.default_rng(9)
    x += 1e-4 * np.abs(x).max() * rng.normal(0, 1, n)
    return x, track, (lambda freqs, sample: tract(freqs, fi[int(round(sample / step))]))


_CACHE: dict = {}


def series_ratio(levels: np.ndarray, freqs: np.ndarray, lo: float = 100.0, hi: float = 2500.0) -> float:
    """Second series (odd multiples of the lower octave) against the first, dB: mean over the odd partials of their level
    above the mean of their neighbours, the neighbours within 30 dB of the strongest one."""
    k = np.arange(1, len(levels) + 1)
    i = np.nonzero((k % 2 == 1) & (k > 1) & (k < len(levels)) & (freqs > lo) & (freqs < hi))[0]
    if len(i) < 2:
        return float("nan")
    near = 0.5 * (levels[i - 1] + levels[i + 1])
    ok = near > levels.max() - 30
    return float(np.mean(levels[i][ok] - near[ok])) if ok.sum() >= 2 else float("nan")


def alternates(levels: np.ndarray, freqs: np.ndarray, lo: float = 100.0, hi: float = 4000.0) -> bool:
    """A second series, not a vowel: a formant moves one odd partial down and the next one up, alternation moves all of
    them down (Student's t below -4 over at least five odd partials)."""
    k = np.arange(1, len(levels) + 1)
    i = np.nonzero((k % 2 == 1) & (k > 1) & (k < len(levels)) & (freqs > lo) & (freqs < hi))[0]
    near = 0.5 * (levels[i - 1] + levels[i + 1])
    d = (levels[i] - near)[near > levels.max() - 35]
    return len(d) >= 5 and d.mean() < -4.0 * (d.std(ddof=1) + 0.5) / math.sqrt(len(d))


def creaky_case(name: str, cname: str, cfg: dict, st: int, exe) -> dict:
    spec = next(v for v in CREAKY if v[0] == name)
    r = 2.0 ** (st / 12)
    if name not in _CACHE:
        _CACHE.clear()
        _CACHE[name] = creaky_voice(spec, 1.0)
    x, track, ideal = _CACHE[name]
    g = 0.3 / np.abs(x).max()
    y, _ = M.render(g * x, dict(cfg, pitch=st, preserve=1.0), exe=exe)
    y = (y if y.ndim == 1 else y[:, 0])[: len(x)] / g
    rout = Reader(y, np.cumsum(0.5 * track) / FS, r, FS)
    frames, octave = [], []
    for c in range(int(0.35 * FS), int(2.25 * FS), int(0.02 * FS)):
        b = rout.frame(c, 0.5 * track[c])
        if b is None:
            continue
        f, lo = b[0], b[1]
        k = np.arange(1, len(f) + 1)
        ref = 20 * np.log10(np.abs(ideal(f, c) * alternation(k, spec[5], spec[6])) + 1e-9)
        frames.append((f, lo, ref, (ref > ref.max() - 50) & (f > 100)))
        octave.append(abs(series_ratio(lo, f) - series_ratio(ref, f)))
    return dict(suite="creaky", material=name, config=cname, shift=st, octave=float(np.nanmean(octave)), **envelope_errors(frames))




def synthetic_case(name: str, cname: str, cfg: dict, st: int, exe) -> dict:
    _, f0, movement, first, last = next(v for v in VOICES if v[0] == name)
    r = 2.0 ** (st / 12)
    if name not in _CACHE:
        _CACHE.clear()
        _CACHE[name] = synthetic_voice(f0, movement, first, last, 1.0)
    x, track, ideal = _CACHE[name]
    g = 0.3 / np.abs(x).max()
    y, _ = M.render(g * x, dict(cfg, pitch=st, preserve=1.0), exe=exe)
    y = (y if y.ndim == 1 else y[:, 0])[: len(x)] / g
    cycles = np.cumsum(track) / FS
    rin, rout = Reader(x, cycles, 1.0, FS), Reader(y, cycles, r, FS)
    frames, phases, weights, nin, nout, gains = [], [], [], [], [], []
    for c in range(int(0.35 * FS), int(2.25 * FS), int(0.02 * FS)):
        a, b = rin.frame(c, track[c]), rout.frame(c, track[c])
        if a is None or b is None:
            continue
        f, lo, z, fm, no = b
        h = ideal(f, c)
        ref = 20 * np.log10(np.abs(h))
        ok = (ref > ref.max() - 50) & (f > 150)
        frames.append((f, lo, ref, ok))
        gains.append((lo - ref)[ok].mean())
        # Phase against the ideal after the best shift in time, over the harmonics up to 4 kHz.
        use = ok & (f < 4000)
        if use.sum() >= 3:
            k = np.arange(1, len(f) + 1)[use]
            d, w = np.angle(z[use] / h[use]), np.abs(h[use])
            theta = np.linspace(0, 2 * np.pi, 720, endpoint=False)
            s = np.abs(np.angle(np.exp(1j * (d - np.outer(theta, k))))) @ w / w.sum()
            phases.append(math.degrees(s.min()))
            weights.append(1.0)
        nin.append((a[3], a[4] - 20 * np.log10(np.abs(ideal(a[3], c)))))
        nout.append((fm, no - 20 * np.log10(np.abs(ideal(fm, c)))))
    out = envelope_errors(frames)
    out["phase"] = float(np.mean(phases)) if phases else float("nan")
    out.update(noise_change(nin, nout, float(np.mean(gains))))
    return dict(suite="synthetic", material=name, config=cname, shift=st, **out)


def noise_change(nin: list, nout: list, gain: float) -> dict:
    """Mean density (power) half-way between the harmonics per band, output against input, both relative to the envelope."""
    out = {}
    each = []
    for lo, hi in BANDS:
        a = np.concatenate([v[(f >= lo) & (f < hi)] for f, v in nin]) if nin else np.array([])
        b = np.concatenate([v[(f >= lo) & (f < hi)] for f, v in nout]) if nout else np.array([])
        if len(a) < 20 or len(b) < 20:
            continue
        # Median of the powers: a few frames with a wrong track must not decide.
        each.append(float(np.median(b) - np.median(a)) - gain)
    out["noise"] = float(np.mean(each)) if each else float("nan")
    return out


# ---------------------------------------------------------------------------------------------------------------
# Recordings
def pitch_track(x: np.ndarray, fs: int):
    """Continuous f0 of the clearly periodic stretches: (cycles per sample index, valid mask, f0 per sample)."""
    import vocalset_eval as V

    hop = int(0.01 * fs)
    f0, s = V.nccf_f0(x, fs, hop)
    good = (s > 0.85) & (f0 > 0) & V.energy_gate(x, fs, hop, len(s))
    lf = np.log(np.maximum(f0, 1.0))
    # A frame an octave (or more than a semitone) away from the median of its neighbours is not trusted.
    for i in np.nonzero(good)[0]:
        a = lf[max(0, i - 4): i + 5][good[max(0, i - 4): i + 5]]
        if len(a) < 4 or abs(lf[i] - np.median(a)) > 0.09:
            good[i] = False
    centre = (np.arange(len(f0)) * hop + 0.02 * fs + 0.5 * fs / np.maximum(f0, 60.0))
    if good.sum() < 10:
        return None
    n = np.arange(len(x))
    track = np.exp(np.interp(n, centre[good], lf[good]))
    # Valid where the nearest trusted frames are at most two hops apart.
    c = centre[good]
    i = np.clip(np.searchsorted(c, n), 1, len(c) - 1)
    valid = (c[i] - c[i - 1] <= 2.2 * hop) & (n >= c[0]) & (n <= c[-1])
    return np.cumsum(track) / fs, valid, track, s


def recorded_case(item: dict, configs: dict, shifts, exe) -> list[dict]:
    import vocalset_eval as V

    fs, x = V.load(item["path"])
    x = x[: int(5.0 * fs)]
    t = pitch_track(x, fs)
    if t is None:
        return []
    cycles, valid, track, _ = t
    count = np.concatenate([[0], np.cumsum(valid)])
    rin = Reader(x, cycles, 1.0, fs)
    centres = []
    for c in range(int(0.1 * fs), len(x) - int(0.1 * fs), int(0.02 * fs)):
        half = int(0.5 * CYCLES * fs / (track[c] * 0.5)) + 2  # window of the lowest output
        a, b = max(0, c - min(half, int(0.06 * fs))), min(len(x), c + min(half, int(0.06 * fs)))
        if count[b] - count[a] == b - a:
            centres.append(c)
    base = {c: rin.frame(c, track[c]) for c in centres}
    rows = []
    for cname, cfg in configs.items():
        for st in shifts:
            r = 2.0 ** (st / 12)
            y, _ = M.render(x, dict(cfg, pitch=st, preserve=1.0), fs=fs, exe=exe)
            rout = Reader((y if y.ndim == 1 else y[:, 0])[: len(x)], cycles, r, fs)
            frames, nin, nout, gains = [], [], [], []
            for c in centres:
                a = base[c]
                b = rout.frame(c, track[c])
                if a is None or b is None or len(a[0]) < 3:
                    continue
                f, lo, _, fm, no = b
                line = lambda q: np.interp(np.log(q), np.log(a[0]), a[1])  # noqa: E731
                ref = line(f)
                ok = (f >= a[0][0] * 0.99) & (f <= a[0][-1]) & (ref > a[1].max() - 50)
                if ok.sum() < 4:
                    continue
                frames.append((f, lo, ref, ok))
                gains.append((lo - ref)[ok].mean())
                nin.append((a[3], a[4] - line(a[3])))
                nout.append((fm, no - line(fm)))
            out = envelope_errors(frames)
            out.update(noise_change(nin, nout, float(np.mean(gains))) if gains else dict(noise=float("nan")))
            rows.append(dict(suite="recorded", material=f"{item['singer']} {item['technique']}", technique=item["technique"], config=cname, shift=st, **out))
    return rows


SPEECH = [f"{g}{i:02d}" for g in "FM" for i in range(1, 6)]   # development speakers of the tracker


def speech_files(root: Path, per_speaker: int = 12) -> list[tuple[str, str]]:
    """(wav, reference pitch) pairs: evenly spaced sentences of the development speakers."""
    out = []
    for s in SPEECH:
        wavs = sorted(root.rglob(f"MIC/{s}/*.wav"))
        for w in wavs[:: max(1, len(wavs) // per_speaker)][:per_speaker]:
            f = w.parents[2] / "REF" / s / (w.stem.replace("mic", "ref") + ".f0")
            if f.exists():
                out.append((str(w), str(f)))
    return out


def speech_case(job, configs: dict, shifts, exe) -> list[dict]:
    """The lower octave comes from the laryngograph or from half of it: the grid on which the audio shows both series."""
    from scipy.io import wavfile

    wav, ref = job
    fs, x = wavfile.read(wav)
    x = x.astype(np.float64) / 32768.0
    x = x[: int(6.0 * fs)]
    f = np.atleast_2d(np.loadtxt(ref))[:, 0]
    centre = ((np.arange(len(f)) * 0.010 + 0.028) * fs)   # 10 ms frames; offset found in tracker_eval.py
    good = f > 40
    if good.sum() < 10:
        return []
    n = np.arange(len(x))
    lf = np.log(np.maximum(f, 1.0))
    track = np.exp(np.interp(n, centre[good], lf[good]))
    c = centre[good]
    i = np.clip(np.searchsorted(c, n), 1, len(c) - 1)
    steady = np.abs(lf[good][i] - lf[good][i - 1]) < 0.06
    valid = (c[i] - c[i - 1] <= 1.2 * 0.010 * fs) & steady & (n >= c[0]) & (n <= c[-1])
    count = np.concatenate([[0], np.cumsum(valid)])
    rows = []
    found = []
    for grid in (1.0, 0.5):                             # the reference may be the lower or the higher octave
        cycles = np.cumsum(track * grid) / fs
        rin = Reader(x, cycles, 1.0, fs)
        for k in range(int(0.1 * fs), len(x) - int(0.1 * fs), int(0.02 * fs)):
            half = int(0.035 * fs)
            if count[min(len(x), k + half)] - count[max(0, k - half)] < 2 * half:
                continue
            a = rin.frame(k, track[k] * grid)
            if a is None or a[1].max() < -50:
                continue
            q = series_ratio(a[1], a[0])
            if q == q and -20.0 < q < -3.0 and alternates(a[1], a[0]):
                found.append((grid, k, q))
    if not found:
        return []
    for cname, cfg in configs.items():
        for st in shifts:
            r = 2.0 ** (st / 12)
            y, _ = M.render(x, dict(cfg, pitch=st, preserve=1.0), fs=fs, exe=exe)
            y = (y if y.ndim == 1 else y[:, 0])[: len(x)]
            e = []
            for grid in (1.0, 0.5):
                here = [(k, q) for g, k, q in found if g == grid]
                if not here:
                    continue
                rout = Reader(y, np.cumsum(track * grid) / fs, r, fs)
                for k, q in here:
                    b = rout.frame(k, track[k] * grid)
                    if b is not None:
                        v = series_ratio(b[1], b[0])
                        if v == v:
                            e.append(abs(v - q))
            if e:
                rows.append(dict(suite="speech", material=Path(wav).stem, config=cname, shift=st, frames=len(e), octave=float(np.mean(e))))
    return rows


# ---------------------------------------------------------------------------------------------------------------
def run_case(job) -> list[dict]:
    kind, args, exe = job
    if kind == "synthetic":
        name, configs, shifts = args
        return [synthetic_case(name, c, cfg, s, exe) for c, cfg in configs.items() for s in shifts]
    if kind == "creaky":
        name, configs, shifts = args
        return [creaky_case(name, c, cfg, s, exe) for c, cfg in configs.items() for s in shifts]
    if kind == "speech":
        return speech_case(*args, exe)
    return recorded_case(*args, exe)


def summary(rows: list[dict]) -> None:
    for suite in ("synthetic", "creaky", "recorded", "speech"):
        for config in dict.fromkeys(r["config"] for r in rows if r["suite"] == suite):
            for s in sorted({r["shift"] for r in rows}):
                g = [r for r in rows if r["suite"] == suite and r["config"] == config and r["shift"] == s]
                if not g:
                    continue
                cells = [f"{k} {np.nanmedian([r[k] for r in g]):6.2f}" for k in TOLERANCE if any(k in r and r[k] == r[k] for r in g)]
                print(f"{suite:10s} {config:28s} {s:+3d} n {len(g):3d}  " + "  ".join(cells))


def compare(old: dict, new: dict, only: str | None = None) -> int:
    """Medians per configuration and shift, and per singing technique for the recordings."""
    keys = ("suite", "config", "shift")
    worse, better, same = [], [], 0
    for extra in (None, "technique"):
        def group(rows):
            g: dict = {}
            for r in rows:
                if extra is None or r.get(extra):
                    g.setdefault(tuple(r[k] for k in keys) + ((r[extra],) if extra else ()), []).append(r)
            return g
        a, b = group(old["rows"]), group(new["rows"])
        for k, rows in b.items():
            if k not in a or (only and only not in k[1]):
                continue
            for m, tol in TOLERANCE.items():
                x, y = [r[m] for r in a[k] if r.get(m) == r.get(m) and m in r], [r[m] for r in rows if r.get(m) == r.get(m) and m in r]
                if not x or not y:
                    continue
                x, y = float(np.median(x)), float(np.median(y))
                p, q = (abs(x), abs(y)) if m in ABSOLUTE else (x, y)
                limit = tol * (2.0 if extra else 1.0)
                line = " / ".join(str(v) for v in k) + f" {m}: {x:.2f} -> {y:.2f}"
                if q - p > limit:
                    worse.append(line)
                elif p - q > limit:
                    better.append(line)
                else:
                    same += 1
    print(f"== improved ({len(better)}), unchanged within tolerance ({same}), regressed ({len(worse)})")
    for w in worse:
        print("  - " + w)
    for w in better:
        print("  + " + w)
    return 1 if worse else 0


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--suite", nargs="*", default=["synthetic", "creaky", "recorded", "speech"])
    ap.add_argument("--exe")
    ap.add_argument("--vocalset")
    ap.add_argument("--ptdb")
    ap.add_argument("--config", nargs="*", help="substrings of the configurations to run")
    ap.add_argument("--shift", nargs="*", type=int, default=list(SHIFTS))
    ap.add_argument("--step", type=int, default=1, help="every n-th recording")
    ap.add_argument("--set", action="append", default=[])
    ap.add_argument("--workers", type=int, default=8)
    ap.add_argument("--out", default=str(M.ROOT / "Analysis" / "Reports" / "generated" / "voice.json"))
    ap.add_argument("--compare", nargs=2)
    args = ap.parse_args()
    if args.compare:
        return compare(*(json.loads(Path(p).read_text()) for p in args.compare))
    extra = dict(s.split("=", 1) for s in args.set)
    configs = {k: dict(v, **extra) for k, v in CONFIGS.items() if not args.config or any(c in k for c in args.config)}
    jobs = []
    if "synthetic" in args.suite:
        jobs += [("synthetic", (v[0], configs, args.shift), args.exe) for v in VOICES]
    if "creaky" in args.suite:
        jobs += [("creaky", (v[0], configs, args.shift), args.exe) for v in CREAKY]
    if "speech" in args.suite and args.ptdb:
        jobs += [("speech", (j, configs, args.shift), args.exe) for j in speech_files(Path(args.ptdb))[:: args.step]]
    if "recorded" in args.suite and args.vocalset:
        import vocalset_eval as V

        jobs += [("recorded", (i, configs, args.shift), args.exe) for i in V.find_files(Path(args.vocalset), False)[:: args.step]]
    t0 = time.time()
    with ProcessPoolExecutor(args.workers, initializer=M.low_priority) as ex:
        rows = [r for part in ex.map(run_case, jobs, chunksize=1) for r in part]
    summary(rows)
    out = Path(args.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(dict(generated=time.strftime("%Y-%m-%d"), seconds=round(time.time() - t0, 1), settings=extra, rows=rows), indent=1))
    print(f"{len(rows)} rows in {time.time() - t0:.0f} s -> {out.name}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
