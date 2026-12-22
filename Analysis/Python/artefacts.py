"""Measures that a frozen comparator reads as worse although the output is closer to the ideal transposition
(docs/VALIDATION.md, docs/DEVELOPMENT_LOG.md 0.4.1). Every case but the last uses synthetic signals whose ideal
transposition is known, so nothing depends on a dataset.

  trill       Lip trill an octave down. The lips modulate the level at their own rate (20-35 Hz), which a transposition
              keeps. With the lip rate unchanged, the pitch tracker of the recorded-voice suite (normalised
              cross-correlation, 30 Hz floor an octave down) locks onto the lip cycle: the ideal output fails the gross-error
              measure like the engine. A vocoder that halves the lip rate (0.3.0) passes it.
  ltas        Long-term spectrum below the new fundamental after an upward shift. The input has its fundamental there; the
              ideal output has only breath. Measured against the input, the cleaner output scores worse.
  lowlatency  Low Latency an octave down: harmonics and breath between them per band against the ideal, levels matched on
              the harmonics. The noise measure of voice_eval.py is taken against the output's own harmonics, which in
              0.3.0 were 15-48 dB off the ideal.
  breath      The same noise measure over eight realisations of the breath (voice_eval.py uses one): how much of a
              difference between two versions is the realisation.
  fry         Vocal fry an octave up, made pulse by pulse: cycles of irregular length and strength, partly alternating. The
              ideal output is the same kind of source at the new pitch. Its reading by the pitch tracker disagrees with the
              input's more often than any version's, and so does its envelope.
  speech      Speech with intonation, moving formants, jitter and breath, 5 semitones up. The comparator takes the reading
              of the input for the truth; here the truth is known. A vocoder that copies the input's cycles copies the
              errors of the reading too and scores better than the ideal.
  recordings  Needs --vocalset ROOT. The exact transposition of recorded singing: the recording resampled (every cycle
              exactly 1 / ratio as long), with a fixed equalisation that puts its long-term formants back. No pitch
              shifter is involved: what the comparator finds is what it cannot tell from an error.

Usage: artefacts.py [trill] [ltas] [lowlatency] [breath] [fry] [speech] [recordings] [--exe RENDER]
                    [--old RENDER_OF_AN_OLDER_RELEASE] [--vocalset ROOT] [--workers N]
"""
from __future__ import annotations

import argparse
import sys
import tempfile
from concurrent.futures import ProcessPoolExecutor
from fractions import Fraction
from pathlib import Path

import numpy as np
from scipy.io import wavfile
from scipy.signal import resample_poly

import material_eval as M
import vocalset_eval as V
import voice_eval as W

FS = 48000
WORKERS = 6
AUTO = dict(mode="Vocal", quality="Balanced", preserve=1.0, autolevel=0)
TRANSPARENT = dict(mode="Transparent", quality="High Quality", algorithm="Phase Vocoder", preserve=1.0, autolevel=0)


def mono(y: np.ndarray) -> np.ndarray:
    return y if y.ndim == 1 else y[:, 0]


def deviation(x: np.ndarray, y: np.ndarray, r: float, fs: int, stretch: float = 1.0) -> tuple[np.ndarray, np.ndarray, np.ndarray, np.ndarray]:
    """As vocalset_eval.py measures the recordings, per frame of 10 ms: clearly periodic in the input, clearly periodic in
    both, cents between the reading of y and r times the reading of x, reading of y. With stretch, y lasts that much less."""
    hop = int(0.01 * fs)
    f0, s = V.nccf_f0(x, fs, hop)
    s = np.where(V.energy_gate(x, fs, hop, len(s)), s, 0)
    f1, s1 = V.nccf_f0(np.pad(y, (0, fs)), fs, max(1, int(round(hop / stretch))), fmin=60 * min(1, r), fmax=1400 * max(1, r))
    m = min(len(f0), len(f1))
    f0, s, f1, s1 = f0[:m], s[:m], f1[:m], s1[:m]
    v = (s > 0.85) & (s1 > 0.85) & (f0 > 0) & (f1 > 0)
    return s > 0.85, v, np.where(v, 1200 * np.log2(np.maximum(f1, 1) / np.maximum(f0 * r, 1)), 0), f1


def counts(x: np.ndarray, y: np.ndarray, r: float, fs: int, stretch: float = 1.0) -> tuple[int, int, int, int, float]:
    """Frames valid, more than 50 cents off, right; clearly periodic input frames; RMS of the right ones in cents."""
    vin, v, c, _ = deviation(x, y, r, fs, stretch)
    ok = v & (abs(c) <= 50)
    return int(v.sum()), int((v & ~ok).sum()), int(ok.sum()), int(vin.sum()), float(np.sqrt(np.mean(c[ok] ** 2))) if ok.any() else float("nan")


def gross(x: np.ndarray, y: np.ndarray, r: float, fs: int) -> tuple[float, float, int]:
    """Gross error (% of the frames clearly periodic in both, more than 50 cents off), frames right (% of the clearly
    periodic input frames), valid frames - as vocalset_eval.py measures the recordings."""
    valid, off, right, periodic, _ = counts(x, y, r, fs)
    return 100 * off / max(1, valid), 100 * right / max(1, periodic), valid


def pooled(rows: list[tuple]) -> str:
    a = np.array(rows, float)
    return f"gross {100 * a[:, 1].sum() / max(1, a[:, 0].sum()):5.2f} % right {100 * a[:, 2].sum() / max(1, a[:, 3].sum()):4.1f} % rms {np.nanmedian(a[:, 4]):5.2f}"


def trill_job(a: tuple) -> str:
    depth, f0, lip, exes = a
    fs = 44100

    def voice(f0: float, lip: float, depth: float, seconds: float = 3.0, seed: int = 1) -> np.ndarray:
        rng = np.random.default_rng(seed)
        t = np.arange(int(seconds * fs)) / fs
        ph = 2 * np.pi * f0 * t
        x = sum(np.sin(k * ph) * (1.0 / k) * np.exp(-((k * f0 - 700) / 1500) ** 2 / 2 + 0.3) for k in range(1, int(5000 / f0)))
        am = 1.0 - depth * (0.5 + 0.5 * np.sin(2 * np.pi * lip * t + 0.5 * np.sin(2 * np.pi * 0.7 * t)))
        return x * am * 0.2 + 0.002 * rng.normal(size=len(t))

    x, ideal = voice(f0, lip, depth), voice(f0 / 2, lip, depth)
    line = f"  depth {depth} f0 {f0:.0f} Hz lips {lip:.0f} Hz | ideal (lip rate kept) %.1f / %.1f / %d" % gross(x, ideal, 0.5, fs)
    for tag, exe in exes.items():
        for cname, cfg in (("Vocal/Balanced/Auto", AUTO), ("Transparent/High/PV", TRANSPARENT)):
            y = mono(M.render(x, dict(cfg, pitch=-12), fs=fs, exe=exe)[0])
            line += f" | {tag} {cname} %.1f / %.1f / %d" % gross(x, y[: len(x)], 0.5, fs)
    return line


def trill(exes: dict[str, str]) -> None:
    print("Lip trill an octave down: gross error % / frames right % / valid frames")
    with ProcessPoolExecutor(WORKERS, initializer=M.low_priority) as ex:
        for line in ex.map(trill_job, [(d, f, v, exes) for d in (0.5, 0.8) for f, v in ((220.0, 24.0), (180.0, 28.0))]):
            print(line, flush=True)


def ltas_job(a: tuple) -> dict:
    (name, f0, movement, first, last), st, exes = a
    hop = int(0.01 * FS)
    x = W.synthetic_voice(f0, movement, first, last, 1.0)[0]
    g = 0.3 / np.abs(x).max()
    outs = {"ideal": g * W.synthetic_voice(f0, movement, first, last, 2 ** (st / 12))[0]}
    for tag, exe in exes.items():
        outs[tag] = mono(M.render(g * x, dict(AUTO, pitch=st), exe=exe)[0])
    n = min(len(x), *(len(y) for y in outs.values()))
    mask = np.ones(n // hop - 30, bool)
    refs = [V.third_octave_ltas(y[:n], FS, mask, hop) for y in (g * x, outs["ideal"])]
    return {tag: [float(np.std(V.third_octave_ltas(y[:n], FS, mask, hop) - ref)) for ref in refs] for tag, y in outs.items()}


def ltas(exes: dict[str, str]) -> None:
    """Long-term spectrum (third octaves 200 Hz - 5 kHz, voiced frames, as vocalset_eval.py): RMS distance of each output
    from the input (what the comparator measures) and from the ideal transposition (what it should measure)."""
    print("Long-term spectrum of synthetic voices, RMS over third octaves, dB: distance from the input | from the ideal")
    with ProcessPoolExecutor(WORKERS, initializer=M.low_priority) as ex:
        rows = list(ex.map(ltas_job, [(v, st, exes) for st in (-12, -5, 5, 12) for v in W.VOICES]))
    for k, st in enumerate((-12, -5, 5, 12)):
        part = rows[k * len(W.VOICES): (k + 1) * len(W.VOICES)]
        print(f"  {st:+3d} st | " + " | ".join(f"{tag} {np.median([r[tag][0] for r in part]):5.1f} | {np.median([r[tag][1] for r in part]):5.1f}" for tag in part[0]), flush=True)


def lowlatency(exes: dict[str, str]) -> None:
    bands = ((100, 500), (500, 1000), (1000, 2000), (2000, 4000), (4000, 8000))
    print("Low Latency -12, synthetic voices: harmonics / middle between them against the ideal per band, dB, levels matched on the harmonics")
    print("  bands " + " ".join(f"{lo}-{hi}" for lo, hi in bands))
    for f0 in (100.0, 220.0):
        x, _, _ = W.synthetic_voice(f0, 0.0, "a", "a", 1.0)
        xi = W.synthetic_voice(f0, 0.0, "a", "a", 0.5)[0]
        g = 0.3 / np.abs(x).max()
        fo = 0.5 * f0

        def spec(y: np.ndarray) -> np.ndarray:
            a = int(0.4 * FS)
            return np.abs(np.fft.rfft(y[a: a + FS] * np.hanning(FS))) ** 2

        def parts(p: np.ndarray) -> tuple[np.ndarray, np.ndarray]:
            h, m = [], []
            for lo, hi in bands:
                hk = [int(round(k * fo)) for k in range(1, 400) if lo <= k * fo < hi]
                h.append(10 * np.log10(np.mean([p[k - 2: k + 3].max() for k in hk])))
                m.append(10 * np.log10(np.median([p[int(k + fo / 2) - 3: int(k + fo / 2) + 4].mean() for k in hk])))
            return np.array(h), np.array(m)

        hi_, mi_ = parts(spec(g * xi))
        for tag, exe in exes.items():
            y, _ = M.render(g * x, dict(mode="Vocal", quality="Low Latency", pitch=-12, preserve=1.0, autolevel=0), exe=exe)
            h, m = parts(spec(y if y.ndim == 1 else y[:, 0]))
            off = np.mean(h - hi_)
            print(f"  f0 {f0:5.0f} {tag:6s} harmonics " + " ".join(f"{v:+6.1f}" for v in h - hi_ - off) + " | middle " + " ".join(f"{v:+6.1f}" for v in m - mi_ - off))


# --- breath ------------------------------------------------------------------------------------------------------------
def breath_job(a: tuple) -> float:
    name, seed, exe = a
    v = next(v for v in W.VOICES if v[0] == name)
    W._CACHE.clear()
    W._CACHE[name] = W.synthetic_voice(v[1], v[2], v[3], v[4], 1.0, seed=seed)
    c = "Vocal / Low Latency / Auto"
    return W.synthetic_case(name, c, W.CONFIGS[c], -12, exe)["noise"]


def breath(exes: dict[str, str]) -> None:
    names, seeds = [v[0] for v in W.VOICES], range(4, 12)
    print("Low Latency -12, noise between the harmonics (dB from the ideal), eight realisations of the breath")
    with ProcessPoolExecutor(WORKERS, initializer=M.low_priority) as ex:
        for tag, exe in exes.items():
            a = np.array(list(ex.map(breath_job, [(n, s, exe) for s in seeds for n in names]))).reshape(len(seeds), len(names))
            print(f"  {tag:6s} median over the voices " + " ".join(f"{v:.2f}" for v in np.median(a, 1)) + " | per voice, mean of the eight "
                  + " ".join(f"{v:.1f}" for v in a.mean(0)) + f" | overall {a.mean():.2f}", flush=True)


# --- vocal fry ---------------------------------------------------------------------------------------------------------
SUB = 32  # positions of a pulse between two samples


def pulse_bank(formants) -> np.ndarray:
    """One pulse through the tract, at SUB positions between two samples, 48 samples late."""
    n = 4096
    f = np.maximum(np.arange(n // 2 + 1) * FS / n, 1.0)
    h = W.tract(f, formants) * np.clip((12000 - f) / 2000, 0, 1)
    return np.array([np.fft.irfft(h * np.exp(-2j * np.pi * f * (q / SUB + 48) / FS), n)[:2400] for q in range(SUB)])


def between(first, last, share: float) -> list:
    return [(a[0] + (b[0] - a[0]) * share, a[1] + (b[1] - a[1]) * share) for a, b in zip(first, last)]


def glide(t: float) -> float:
    return min(1.0, max(0.0, (t - 0.8) / 1.4))


def pulses(times: np.ndarray, levels: np.ndarray, first, last, n: int) -> np.ndarray:
    steps = 8
    banks = [pulse_bank(between(first, last, i / steps)) for i in range(steps + 1)]
    x = np.zeros(n + 4096)
    for t, a in zip(times, levels):
        i = int(t * FS)
        x[i: i + 2400] += a * banks[int(round(steps * glide(t)))][int((t * FS - i) * SUB)]
    return x[48: n + 48]


def tract_noise(n: int, seed: int, first, last) -> np.ndarray:
    e = np.random.default_rng(seed).normal(size=n + 2048)
    w = np.hanning(1025)[:-1]
    f = np.maximum(np.arange(513) * FS / 1024, 1.0)
    b = np.zeros(n + 2048)
    for s in range(0, n, 256):
        b[s: s + 1024] += np.fft.irfft(np.fft.rfft(e[s: s + 1024] * w) * W.tract(f, between(first, last, glide(s / FS))), 1024) * w / 1.5
    return b[:n]


def cycles(f0, seconds: float, rng, jitter: float, shimmer: float, displaced: float, weaker: float) -> tuple[np.ndarray, np.ndarray]:
    """Times and levels of the pulses of a voice at f0 (t); every other pulse displaced and weaker."""
    t, times, levels, odd = 0.02, [], [], False
    while t < seconds - 0.06:
        times.append(t + (displaced / f0(t) if odd else 0.0))
        levels.append((1 + shimmer * rng.normal()) * (1 - weaker if odd else 1.0))
        t += (1 + jitter * rng.normal()) / f0(t)
        odd = not odd
    return np.array(times), np.array(levels)


def fry_voice(seed: int, r: float, seconds: float = 3.0) -> tuple[np.ndarray, np.ndarray]:
    """A fry at 75-260 Hz and the same kind of source at r times its pitch: same contour, same statistics of its cycles."""
    rng = np.random.default_rng(seed)
    vowels = list(W.VOWELS.values())
    first, last = vowels[rng.integers(4)], vowels[rng.integers(4)]
    f = 2 ** rng.uniform(np.log2(75), np.log2(260))
    jitter, shimmer, displaced, weaker = rng.uniform(0.004, 0.02), rng.uniform(0.02, 0.1), rng.uniform(0, 0.04), rng.uniform(0, 0.25)
    air, ph = rng.uniform(0.002, 0.012), rng.uniform(0, 2 * np.pi)
    n = int(seconds * FS)
    contour = lambda t: f * 2 ** (1.5 * np.sin(np.pi * t + ph) / 12)  # noqa: E731
    out = [pulses(*cycles(lambda t: q * contour(t), seconds, np.random.default_rng(seed + k), jitter, shimmer, displaced, weaker), first, last, n)
           for k, q in ((1, 1.0), (2, r))]
    b = tract_noise(n, seed + 1000, first, last)
    b *= 8 * air * np.std(out[0]) / np.std(b)
    g = 0.3 / np.abs(out[0]).max()
    return g * (out[0] + b), g * (out[1] + b)


def fry_job(a: tuple) -> dict:
    seed, exes = a
    x, ideal = fry_voice(seed, 2.0)
    outs = {"ideal": ideal}
    for tag, exe in exes.items():
        outs[tag] = mono(M.render(x, dict(AUTO, pitch=12), exe=exe)[0])
    res, real = {}, M.render
    with tempfile.TemporaryDirectory() as d:
        wavfile.write(d + "/x.wav", FS, x.astype(np.float32))
        for tag, y in outs.items():
            M.render = lambda x, cfg, fs=FS, exe=None, y=y: (y, {})  # the envelope measure of voice_eval.py, on this output
            rows = W.recorded_case(dict(path=d + "/x.wav", singer="", technique="fry"), {"": {}}, [12], None)
            res[tag] = counts(x, y, 2.0, FS) + (rows[0].get("env_dynamic", np.nan) if rows else np.nan,)
        M.render = real
    return res


def fry(exes: dict[str, str], voices: int = 40) -> None:
    with ProcessPoolExecutor(WORKERS, initializer=M.low_priority) as ex:
        rows = list(ex.map(fry_job, [(s, exes) for s in range(voices)]))
    print(f"Vocal fry an octave up, {voices} synthetic voices, Vocal/Balanced/Auto: pitch as the comparator reads it | envelope against the input, dB")
    for tag in rows[0]:
        print(f"  {tag:6s} {pooled([r[tag][:5] for r in rows])} | {np.nanmedian([r[tag][5] for r in rows]):.2f}", flush=True)


# --- speech ------------------------------------------------------------------------------------------------------------
def moving_tract(f: np.ndarray, formants: np.ndarray) -> np.ndarray:
    """W.tract with other formants (T, 5, 2) for each of the T frequencies."""
    s = 2j * np.pi * f
    h = np.ones_like(s)
    for j in range(formants.shape[1]):
        p = -np.pi * formants[:, j, 1] + 2j * np.pi * formants[:, j, 0]
        h = h * np.abs(p) ** 2 / ((s - p) * (s - np.conj(p)))
    g = 2 * np.pi * 150.0
    return h * s / g / (1 + s / g) ** 2


def speech_voice(f0: float, seed: int, r: float, jitter: float = 0.006, air: float = 0.01, seconds: float = 3.0) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    """Syllables on moving vowels with intonation, a new period in every cycle, breath: input, ideal at r, true pitch."""
    rng = np.random.default_rng(seed)
    n = int(seconds * FS)
    t = np.arange(n) / FS
    semitones = 2.5 * np.sin(2 * np.pi * 0.7 * t + rng.uniform(0, 6.28)) + np.sin(2 * np.pi * 2.3 * t + rng.uniform(0, 6.28)) - 1.5 * t / seconds
    track = f0 * 2 ** (semitones / 12)
    cycle = np.floor(np.cumsum(track) / FS).astype(int)
    track = track * (1 + jitter * rng.normal(size=cycle[-1] + 2)[cycle])
    step, syllable = 48, 0.24
    ti = np.arange(0, n, step)
    vowels = list(W.VOWELS.values())
    k = (ti / FS / syllable).astype(int)
    targets = np.array([vowels[i] for i in rng.integers(0, len(vowels), k[-1] + 2)], float)
    u = np.clip(((ti / FS / syllable) % 1.0 - 0.7) / 0.3, 0, 1)[:, None, None]
    formants = targets[k] * (1 - u) + targets[k + 1] * u
    ph = (t / (2 * syllable)) % 1.0
    level = np.clip(np.minimum(ph / 0.03, (0.88 - ph) / 0.05), 0, 1)
    level = level * level * (3 - 2 * level)
    e, w, b = rng.normal(size=n + 2048), np.hanning(1025)[:-1], np.zeros(n + 2048)
    f = np.maximum(np.arange(513) * FS / 1024, 1.0)
    for s in range(0, n, 256):
        now = np.repeat(formants[min(s // step, len(formants) - 1)][None], len(f), 0)
        b[s: s + 1024] += np.fft.irfft(np.fft.rfft(e[s: s + 1024] * w) * moving_tract(f, now), 1024) * w / 1.5
    out = []
    for q in (1.0, r):
        own = q * track
        phase, at = 2 * np.pi * np.cumsum(own) / FS, own[ti]
        x = np.zeros(n)
        for m in range(1, int(9000 / at.min()) + 1):
            h = moving_tract(m * at, formants) * np.clip((10000 - m * at) / 1000, 0, 1)
            x += np.interp(t, ti / FS, np.abs(h)) * np.cos(m * phase + np.interp(t, ti / FS, np.unwrap(np.angle(h))))
        out.append((x + air * np.sqrt(FS / 2) * b[:n]) * level)
    g = 0.3 / np.abs(out[0]).max()
    return g * out[0], g * out[1], track


def speech_job(a: tuple) -> dict:
    f0, seed, air, exes = a
    r = 2 ** (5 / 12)
    x, ideal, track = speech_voice(f0, seed, r, air=air)
    outs = {"ideal": ideal}
    for tag, exe in exes.items():
        outs[tag] = mono(M.render(x, dict(TRANSPARENT, pitch=5), exe=exe)[0])
    total, hop, reach = np.concatenate([[0], np.cumsum(track)]), int(0.01 * FS), int(0.04 * FS) + int(FS / f0)
    res = {}
    for tag, y in outs.items():
        _, v, c, f1 = deviation(x, y, r, FS)
        ends = np.minimum(len(track), np.arange(len(v)) * hop + reach)
        truth = (total[ends] - total[np.arange(len(v)) * hop]) / (ends - np.arange(len(v)) * hop)  # mean over what the tracker reads
        d = 1200 * np.log2(np.maximum(f1, 1) / (truth * r))
        ok = v & (abs(c) <= 50)
        res[tag] = float(np.sqrt(np.mean(c[ok] ** 2))), float(np.sqrt(np.mean(d[ok & (abs(d) <= 50)] ** 2)))
    return res


def speech(exes: dict[str, str]) -> None:
    print("Speech +5, ten synthetic voices, Transparent/High/PV: RMS cents against the reading of the input | against the true pitch")
    jobs = [(f, i) for i, f in enumerate((95, 110, 125, 140, 160, 180, 200, 215, 235, 260))]
    with ProcessPoolExecutor(WORKERS, initializer=M.low_priority) as ex:
        for air in (0.01, 0.003):
            rows = list(ex.map(speech_job, [(f, i, air, exes) for f, i in jobs]))
            print(f"  breath {air}: " + " | ".join(f"{tag} {np.median([r[tag][0] for r in rows]):5.2f} | {np.median([r[tag][1] for r in rows]):5.2f}" for tag in rows[0]), flush=True)


# --- recordings --------------------------------------------------------------------------------------------------------
def long_term_envelope(x: np.ndarray, fs: int, frames: np.ndarray, hop: int) -> tuple[np.ndarray, np.ndarray]:
    n, quefrency = 4096, int(fs / 500)
    w = np.hanning(n)
    power = np.zeros(n // 2 + 1)
    for i in np.nonzero(frames)[0]:
        if len(x) >= i * hop + n:
            power += np.abs(np.fft.rfft(x[i * hop: i * hop + n] * w)) ** 2
    cepstrum = np.fft.irfft(0.5 * np.log(power / max(1, frames.sum()) + 1e-14), n)
    k = np.minimum(np.arange(n), n - np.arange(n))
    return np.fft.rfft(cepstrum * np.where(k <= quefrency, 0.54 + 0.46 * np.cos(np.pi * k / (quefrency + 1)), 0)).real, np.arange(n // 2 + 1) * fs / n


def recordings_job(a: tuple) -> tuple:
    path, st = a
    fs, x = V.load(path)
    r, hop = 2 ** (st / 12), int(0.01 * fs)
    f0, s = V.nccf_f0(x, fs, hop)
    s = np.where(V.energy_gate(x, fs, hop, len(s)), s, 0)
    q = Fraction(1 / r).limit_denominator(400)
    y = resample_poly(x, q.numerator, q.denominator)
    e, f = long_term_envelope(x, fs, s > 0.85, hop)
    n = 1 << int(np.ceil(np.log2(len(y) + fs)))
    g = np.fft.rfftfreq(n, 1 / fs)
    y = np.fft.irfft(np.fft.rfft(y, n) * np.exp(np.clip(np.interp(g, f, e) - np.interp(g / r, f, e), -4, 4)), n)[: len(y)]
    d = V.third_octave_ltas(y, fs, s > 0.85, int(round(hop / r))) - V.third_octave_ltas(x, fs, s > 0.85, hop)
    return counts(x, y, r, fs, stretch=r) + (float(np.std(d)),)


def recordings(_: dict[str, str], root: str | None) -> None:
    if root is None:
        print("recordings: needs --vocalset ROOT")
        return
    items = V.find_files(Path(root), False)
    print("Recorded singing transposed exactly (resampled, long-term formants put back): what the comparator reads; last figure:"
          " distance of the long-term spectrum from the input, dB")
    shifts = (-12, -5, 5, 12)
    with ProcessPoolExecutor(WORKERS, initializer=M.low_priority) as ex:
        rows = dict(zip([(i["path"], st) for i in items for st in shifts], ex.map(recordings_job, [(i["path"], st) for i in items for st in shifts], chunksize=4)))
    for word in ["all"] + sorted({i["technique"] for i in items}):
        parts = [[rows[(i["path"], st)] for i in items if word in ("all", i["technique"])] for st in shifts]
        print(f"  {word:24s}" + " | ".join(f"{st:+3d} {pooled([q[:5] for q in part])} ltas {np.nanmedian([q[5] for q in part]):4.1f}" for st, part in zip(shifts, parts)), flush=True)


def main() -> int:
    global WORKERS
    ap = argparse.ArgumentParser()
    ap.add_argument("cases", nargs="*", default=["trill", "ltas", "lowlatency", "breath", "fry", "speech"])
    ap.add_argument("--exe", default=str(M.RENDER) if hasattr(M, "RENDER") else None)
    ap.add_argument("--old", default=None, help="render tool of an older release, for comparison")
    ap.add_argument("--vocalset", default=None, help="folder of the recordings (case recordings)")
    ap.add_argument("--workers", type=int, default=WORKERS)
    args = ap.parse_args()
    WORKERS = args.workers
    exes = {"new": args.exe}
    if args.old:
        exes = {"old": args.old, "new": args.exe}
    for c in args.cases:
        if c == "recordings":
            recordings(exes, args.vocalset)
        else:
            {"trill": trill, "ltas": ltas, "lowlatency": lowlatency, "breath": breath, "fry": fry, "speech": speech}[c](exes)
    return 0


if __name__ == "__main__":
    sys.exit(main())
