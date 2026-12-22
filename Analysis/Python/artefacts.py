"""Measures that a frozen comparator reads as worse although the output is closer to the ideal transposition
(docs/VALIDATION.md, docs/DEVELOPMENT_LOG.md 0.4.1). Every case uses synthetic signals whose ideal transposition is known,
so nothing depends on a dataset.

  trill       Lip trill an octave down. The lips modulate the level at their own rate (20-35 Hz), which a transposition
              keeps. With the lip rate unchanged, the pitch tracker of the recorded-voice suite (normalised
              cross-correlation, 30 Hz floor an octave down) locks onto the lip cycle: the ideal output fails the gross-error
              measure like the engine. A vocoder that halves the lip rate (0.3.0) passes it.
  ltas        Long-term spectrum below the new fundamental after an upward shift. The input has its fundamental there; the
              ideal output has only breath. Measured against the input, the cleaner output scores worse.
  lowlatency  Low Latency an octave down: harmonics and breath between them per band against the ideal, levels matched on
              the harmonics. The noise measure of voice_eval.py is taken against the output's own harmonics, which in
              0.3.0 were 15-48 dB off the ideal.

Usage: artefacts.py [trill] [ltas] [lowlatency] [--exe RENDER] [--old RENDER_OF_AN_OLDER_RELEASE]
"""
from __future__ import annotations

import argparse
import sys

import numpy as np

import material_eval as M
import vocalset_eval as V
import voice_eval as W

FS = 48000


def gross(x: np.ndarray, y: np.ndarray, r: float, fs: int) -> tuple[float, float, int]:
    """Gross error (% of the frames clearly periodic in both, more than 50 cents off), frames right (% of the clearly
    periodic input frames), valid frames - as vocalset_eval.py measures the recordings."""
    hop = int(0.01 * fs)
    f0, s = V.nccf_f0(x, fs, hop)
    s = np.where(V.energy_gate(x, fs, hop, len(s)), s, 0)
    f1, s1 = V.nccf_f0(np.pad(y, (0, fs)), fs, hop, fmin=60 * min(1, r), fmax=1400 * max(1, r))
    m = len(f0)
    f1, s1 = f1[:m], s1[:m]
    v = (s > 0.85) & (s1 > 0.85) & (f0 > 0) & (f1 > 0)
    c = np.where(v, 1200 * np.log2(np.maximum(f1, 1) / np.maximum(f0 * r, 1)), 0)
    return 100 * (v & (abs(c) > 50)).sum() / max(1, v.sum()), 100 * (v & (abs(c) <= 50)).sum() / max(1, (s > 0.85).sum()), int(v.sum())


def trill(exes: dict[str, str]) -> None:
    fs = 44100

    def voice(f0: float, lip: float, depth: float, seconds: float = 3.0, seed: int = 1) -> np.ndarray:
        rng = np.random.default_rng(seed)
        t = np.arange(int(seconds * fs)) / fs
        ph = 2 * np.pi * f0 * t
        x = sum(np.sin(k * ph) * (1.0 / k) * np.exp(-((k * f0 - 700) / 1500) ** 2 / 2 + 0.3) for k in range(1, int(5000 / f0)))
        am = 1.0 - depth * (0.5 + 0.5 * np.sin(2 * np.pi * lip * t + 0.5 * np.sin(2 * np.pi * 0.7 * t)))
        return x * am * 0.2 + 0.002 * rng.normal(size=len(t))

    configs = {"Vocal/Balanced/Auto": dict(mode="Vocal", quality="Balanced", preserve=1.0, autolevel=0),
               "Transparent/High/PV": dict(mode="Transparent", quality="High Quality", algorithm="Phase Vocoder", preserve=1.0, autolevel=0)}
    print("Lip trill an octave down: gross error % / frames right % / valid frames")
    for depth in (0.5, 0.8):
        for f0, lip in ((220.0, 24.0), (180.0, 28.0)):
            x, ideal = voice(f0, lip, depth), voice(f0 / 2, lip, depth)
            line = f"  depth {depth} f0 {f0:.0f} Hz lips {lip:.0f} Hz | ideal (lip rate kept) %.1f / %.1f / %d" % gross(x, ideal, 0.5, fs)
            for tag, exe in exes.items():
                for cname, cfg in configs.items():
                    y, _ = M.render(x, dict(cfg, pitch=-12), fs=fs, exe=exe)
                    y = y if y.ndim == 1 else y[:, 0]
                    line += f" | {tag} {cname} %.1f / %.1f / %d" % gross(x, y[: len(x)], 0.5, fs)
            print(line, flush=True)


def ltas(exes: dict[str, str]) -> None:
    """Long-term spectrum (third octaves 200 Hz - 5 kHz, voiced frames, as vocalset_eval.py): RMS distance of each output
    from the input (what the comparator measures) and from the ideal transposition (what it should measure)."""
    print("Long-term spectrum of synthetic voices, RMS over third octaves, dB: distance from the input | from the ideal")
    hop = int(0.01 * FS)
    for st in (-12, -5, 5, 12):
        r = 2 ** (st / 12)
        rows = {k: ([], []) for k in ["ideal"] + list(exes)}
        for name, f0, movement, first, last in W.VOICES:
            x, _, _ = W.synthetic_voice(f0, movement, first, last, 1.0)
            ideal = W.synthetic_voice(f0, movement, first, last, r)[0]
            g = 0.3 / np.abs(x).max()
            outs = {"ideal": g * ideal}
            for tag, exe in exes.items():
                y, _ = M.render(g * x, dict(mode="Vocal", quality="Balanced", pitch=st, preserve=1.0, autolevel=0), exe=exe)
                outs[tag] = y if y.ndim == 1 else y[:, 0]
            n = min(len(x), *(len(y) for y in outs.values()))
            mask = np.ones(n // hop - 30, bool)
            lin, lid = V.third_octave_ltas(g * x[:n], FS, mask, hop), V.third_octave_ltas(outs["ideal"][:n], FS, mask, hop)
            for tag, y in outs.items():
                lo = V.third_octave_ltas(y[:n], FS, mask, hop)
                for k, ref in enumerate((lin, lid)):
                    d = (lo - ref) - np.mean(lo - ref)
                    rows[tag][k].append(float(np.sqrt(np.mean(d ** 2))))
        print(f"  {st:+3d} st | " + " | ".join(f"{k} {np.median(v[0]):5.1f} | {np.median(v[1]):5.1f}" for k, v in rows.items()))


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


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("cases", nargs="*", default=["trill", "ltas", "lowlatency"])
    ap.add_argument("--exe", default=str(M.RENDER) if hasattr(M, "RENDER") else None)
    ap.add_argument("--old", default=None, help="render tool of an older release, for comparison")
    args = ap.parse_args()
    exes = {"new": args.exe}
    if args.old:
        exes = {"old": args.old, "new": args.exe}
    for c in args.cases:
        {"trill": trill, "ltas": ltas, "lowlatency": lowlatency}[c](exes)
    return 0


if __name__ == "__main__":
    sys.exit(main())
