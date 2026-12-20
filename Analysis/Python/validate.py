"""ZYGOTE PITCH validation suite.

Renders synthetic signals with known ground truth through the offline renderer (zpitch_render, the
same DSP library as the plugin) and measures them with estimators that are independent of the
plugin's own analysis:

  * pitch accuracy in cents (spec matrix: 9 fundamentals x +-1, 2, 5, 7, 12, 24 semitones),
    from the interpolated peak of a long, zero-padded Hann spectrum;
  * formant preservation: output harmonic levels against the analytic vowel envelope;
  * latency and time alignment (cross-correlation), the null test at neutral settings and
    block-size invariance;
  * CPU cost (zpitch_perf).

Usage (from the repository root, after building):
    .venv/Scripts/python Analysis/Python/validate.py [--quick] [--out docs/VALIDATION_DATA.json]
"""
from __future__ import annotations

import argparse
import json
import math
import os
import subprocess
import sys
import tempfile
import time
from pathlib import Path

import numpy as np
from scipy.io import wavfile

ROOT = Path(__file__).resolve().parents[2]
BUILD = ROOT / "build" / "release"
RENDER = BUILD / "Tools" / "zpitch_render.exe"
PERF = BUILD / "Tools" / "zpitch_perf.exe"
FS = 48000

SPEC_F0 = [55.0, 65.406, 82.407, 110.0, 146.832, 220.0, 440.0, 880.0, 1760.0]
SPEC_SHIFTS = [1, 2, 5, 7, 12, 24]

VOWEL_A = [(730.0, 90.0), (1090.0, 110.0), (2440.0, 160.0), (3400.0, 250.0)]


# ---------------------------------------------------------------------------------------------
# Signals
def harmonic(f0: float, seconds: float, fmax: float = 9000.0, peak: float = 0.4, seed: int = 1) -> np.ndarray:
    """Harmonic signal with 1/k amplitudes up to min(fmax, 0.45 fs), random phases."""
    rng = np.random.default_rng(seed)
    t = np.arange(int(seconds * FS)) / FS
    x = np.zeros_like(t)
    k = 1
    while k * f0 < min(fmax, 0.45 * FS):
        x += np.sin(2 * np.pi * k * f0 * t + rng.uniform(0, 2 * np.pi)) / k
        k += 1
    return (peak * x / np.max(np.abs(x))).astype(np.float32)


def envelope_at(f: np.ndarray | float, formants=VOWEL_A) -> np.ndarray:
    """Source-filter vowel envelope: formant resonators with unity DC gain, -12 dB/oct glottal
    source above 100 Hz and +6 dB/oct lip radiation (same model as Tests/Support/TestSignals.h)."""
    f = np.asarray(f, dtype=float)
    g = np.ones_like(f)
    for fc, bw in formants:
        w, w0, b = 2 * np.pi * f, 2 * np.pi * fc, 2 * np.pi * bw
        g *= (w0 * w0) / np.sqrt((w0 * w0 - w * w) ** 2 + (b * w) ** 2)
    return g * 2.0 / (1.0 + (f / 100.0) ** 2) * (f / 100.0)


def vowel(f0: float, seconds: float, peak: float = 0.4, seed: int = 1) -> np.ndarray:
    rng = np.random.default_rng(seed)
    t = np.arange(int(seconds * FS)) / FS
    x = np.zeros_like(t)
    k = 1
    while k * f0 < min(9000.0, 0.45 * FS):
        x += envelope_at(k * f0) * np.sin(2 * np.pi * k * f0 * t + rng.uniform(0, 2 * np.pi))
        k += 1
    return (peak * x / np.max(np.abs(x))).astype(np.float32)


# ---------------------------------------------------------------------------------------------
# Rendering
def render(x: np.ndarray, settings: dict, align: bool = True, block: int | None = 512, random_seed: int | None = None):
    with tempfile.TemporaryDirectory() as d:
        src, dst = os.path.join(d, "in.wav"), os.path.join(d, "out.wav")
        data = x if x.ndim == 1 else x.T
        wavfile.write(src, FS, np.ascontiguousarray(data, dtype=np.float32))
        cmd = [str(RENDER), "--in", src, "--out", dst]
        for k, v in settings.items():
            cmd += ["--set", f"{k}={v}"]
        if align:
            cmd.append("--align")
        if random_seed is not None:
            cmd += ["--random-blocks", str(random_seed)]
        elif block is not None:
            cmd += ["--block", str(block)]
        res = subprocess.run(cmd, capture_output=True, text=True)
        if res.returncode != 0:
            raise RuntimeError(f"zpitch_render failed: {res.stderr}")
        meta = json.loads(Path(dst + ".json").read_text())
        _, y = wavfile.read(dst)
        return y.astype(np.float64), meta


# ---------------------------------------------------------------------------------------------
# Measurement
def peak_frequency(y: np.ndarray, expected: float, search_semitones: float = 0.75) -> float:
    """Frequency of the strongest spectral peak within +-search_semitones of the expectation,
    from a Hann-windowed, 16x zero-padded spectrum refined by quadratic interpolation of the
    log magnitude."""
    seg = y * np.hanning(len(y))
    nfft = 1 << int(math.ceil(math.log2(len(seg) * 16)))
    spec = np.abs(np.fft.rfft(seg, nfft))
    bin_hz = FS / nfft
    lo = max(2, int(expected * 2 ** (-search_semitones / 12) / bin_hz))
    hi = min(len(spec) - 2, int(expected * 2 ** (search_semitones / 12) / bin_hz) + 1)
    k = lo + int(np.argmax(spec[lo:hi]))
    a, b, c = np.log(spec[k - 1] + 1e-30), np.log(spec[k] + 1e-30), np.log(spec[k + 1] + 1e-30)
    off = 0.5 * (a - c) / (a - 2 * b + c) if (a - 2 * b + c) != 0 else 0.0
    return (k + off) * bin_hz


def periodicity_frequency(y: np.ndarray, expected: float, search_semitones: float = 0.75) -> float:
    """Fundamental as periodicity: the autocorrelation peak near the expected period, refined
    progressively at k = 2, 4, 8 ... times the period (each step predicts the next peak from the
    current estimate, so the multiple is never mistaken), with parabolic interpolation, while the
    normalised autocorrelation stays above 0.5. This is the pitch a listener hears even when
    amplitude modulation puts sidebands next to the partials."""
    seg = y - np.mean(y)
    n = len(seg)
    nfft = 1 << int(math.ceil(math.log2(2 * n)))
    spec = np.fft.rfft(seg, nfft)
    ac = np.fft.irfft(np.abs(spec) ** 2, nfft)[:n]
    ac /= ac[0] + 1e-30
    t0 = FS / expected
    lo = max(2, int(t0 * 2 ** (-search_semitones / 12)))
    hi = min(n // 4, int(t0 * 2 ** (search_semitones / 12)) + 2)
    lag = lo + int(np.argmax(ac[lo:hi]))

    def refine(i: int) -> float:
        a, b, c = ac[i - 1], ac[i], ac[i + 1]
        den = a - 2 * b + c
        return i + (0.5 * (a - c) / den if den != 0 else 0.0)

    period = refine(lag)
    if not (lo - 1 <= period <= hi + 1) or ac[lag] < 0.3:
        return float("nan")  # no periodicity near the expected period
    k = 1
    while 2 * k * period < n // 4:
        k *= 2
        c = int(round(k * period))
        w = max(2, int(0.25 * period))
        j = c - w + int(np.argmax(ac[c - w: c + w + 1]))
        if ac[j] < 0.5:
            break
        refined = refine(j) / k
        if not (0.9 * period <= refined <= 1.1 * period):
            break
        period = refined
    return FS / period


def cents(measured: float, target: float) -> float:
    if not (measured > 0.0) or not math.isfinite(measured):
        return float("nan")
    return 1200.0 * math.log2(measured / target)


def harmonic_levels_db(y: np.ndarray, f0: float, fmax: float = 4000.0) -> dict[int, float]:
    seg = y * np.hanning(len(y))
    nfft = 1 << int(math.ceil(math.log2(len(seg) * 4)))
    spec = np.abs(np.fft.rfft(seg, nfft))
    bin_hz = FS / nfft
    out = {}
    k = 1
    while k * f0 < fmax:
        c = int(round(k * f0 / bin_hz))
        out[k] = 20 * math.log10(np.max(spec[c - 3:c + 4]) + 1e-12)
        k += 1
    return out


def rms_about_mean(d: list[float]) -> float:
    a = np.asarray(d)
    return float(np.sqrt(np.mean((a - a.mean()) ** 2))) if len(a) else float("nan")


# ---------------------------------------------------------------------------------------------
# Suites
def pitch_matrix(configs: dict[str, dict], quick: bool) -> dict:
    freqs = [110.0, 220.0, 440.0] if quick else SPEC_F0
    shifts = [1, 7, 12] if quick else SPEC_SHIFTS
    results = {}
    for cname, base in configs.items():
        rows = []
        for f0 in freqs:
            seconds = 3.0 if f0 < 100 else 2.0
            x = harmonic(f0, seconds)
            for s in shifts:
                for sign in (+1, -1):
                    st = sign * s
                    target = f0 * 2 ** (st / 12)
                    if target > 0.45 * FS:
                        continue
                    y, _ = render(x, dict(base, pitch=st))
                    seg = y[int(0.8 * FS): len(y) - int(0.1 * FS)]
                    measured = periodicity_frequency(seg, target)
                    carrier = peak_frequency(seg, target)
                    rows.append(dict(f0=f0, shift=st, target=target, measured=measured, cents=cents(measured, target),
                                     spectral_peak=carrier, spectral_peak_cents=cents(carrier, target)))
        errs = np.abs([r["cents"] for r in rows])
        valid = errs[np.isfinite(errs)]
        results[cname] = dict(rows=rows, max_abs_cents=float(valid.max()) if len(valid) else float("nan"),
                              mean_abs_cents=float(valid.mean()) if len(valid) else float("nan"),
                              within_1_cent=int((valid <= 1.0).sum()), within_5_cents=int((valid <= 5.0).sum()),
                              not_periodic=int((~np.isfinite(errs)).sum()), count=len(rows))
        print(f"  pitch [{cname}]: {len(rows)} cases, max |err| {results[cname]['max_abs_cents']:.3f} ct, "
              f"mean {results[cname]['mean_abs_cents']:.3f} ct, no periodicity found {results[cname]['not_periodic']}")
    return results


def formant_suite(quick: bool) -> dict:
    rows = []
    for f0 in ([150.0] if quick else [110.0, 150.0, 220.0]):
        x = vowel(f0, 2.5)
        for st in ([-5, 5] if quick else [-12, -7, -5, -3, 3, 5, 7, 12]):
            r = 2 ** (st / 12)
            out = {}
            for pres in (1.0, 0.0):
                y, _ = render(x, dict(mode="Transparent", algorithm="Phase Vocoder", pitch=st, preserve=pres))
                seg = y[int(0.8 * FS): len(y) - int(0.1 * FS)]
                lv = harmonic_levels_db(seg, f0 * r)
                d = []
                for k, level in lv.items():
                    f = k * f0 * r
                    if 300 <= f <= 3500 and 300 <= f / r <= 3500:
                        d.append(level - 20 * math.log10(envelope_at(f)))
                out[pres] = rms_about_mean(d)
            rows.append(dict(f0=f0, shift=st, preserved_db=out[1.0], not_preserved_db=out[0.0]))
            print(f"  formants f0 {f0:g} shift {st:+d}: preserved {out[1.0]:.2f} dB, not preserved {out[0.0]:.2f} dB")
    return dict(rows=rows)


def integrity_suite() -> dict:
    out = {}
    x = harmonic(220.0, 1.5)
    # Null test: neutral Transparent settings return the input exactly (aligned).
    y, meta = render(x, dict(mode="Transparent"))
    out["null_max_abs_error"] = float(np.max(np.abs(y - x)))
    out["transparent_latency_samples"] = meta["latencySamples"]
    # Alignment: an impulse train through a +0 st render with formant processing active.
    imp = np.zeros(int(1.0 * FS), dtype=np.float32)
    imp[FS // 4] = 0.5
    y, meta = render(imp, dict(mode="Vocal", algorithm="Phase Vocoder"))
    out["impulse_peak_offset_samples"] = int(np.argmax(np.abs(y)) - FS // 4)
    # Block-size invariance: fixed 512-sample blocks against random block lengths.
    for cname, s in {"Vocal +5 Hybrid": dict(mode="Vocal", pitch=5),
                     "Polyphonic -7 PV": dict(mode="Polyphonic", pitch=-7, algorithm="Phase Vocoder"),
                     "Creative +3 Granular": dict(mode="Creative", pitch=3, algorithm="Granular")}.items():
        a, _ = render(x, s, block=512)
        b, _ = render(x, s, random_seed=7)
        out[f"block_invariance_max_diff [{cname}]"] = float(np.max(np.abs(a - b)))
    # Latency per quality (Phase Vocoder) and per engine (Balanced).
    lat = {}
    for q in ["Eco", "Low Latency", "Balanced", "High Quality", "Ultra", "Offline Master"]:
        _, meta = render(x[: FS // 2], dict(mode="Transparent", quality=q, algorithm="Phase Vocoder"))
        lat[f"Phase Vocoder / {q}"] = meta["latencySamples"]
    for a in ["PSOLA", "Granular", "Hybrid"]:
        _, meta = render(x[: FS // 2], dict(mode="Vocal", quality="Balanced", algorithm=a))
        lat[f"{a} / Balanced"] = meta["latencySamples"]
    out["latency_samples_48k"] = lat
    print(f"  null max error {out['null_max_abs_error']:.3g}, impulse offset {out['impulse_peak_offset_samples']}")
    return out


def perf_suite() -> str:
    res = subprocess.run([str(PERF), "5"], capture_output=True, text=True)
    return res.stdout


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--quick", action="store_true")
    ap.add_argument("--out", default=str(ROOT / "Analysis" / "Reports" / "generated" / "validation.json"))
    ap.add_argument("--no-perf", action="store_true")
    ap.add_argument("--perf-only", action="store_true", help="re-measure CPU only, into the existing JSON")
    args = ap.parse_args()
    if args.perf_only:
        out = Path(args.out)
        report = json.loads(out.read_text())
        report["perf"] = perf_suite()
        out.write_text(json.dumps(report, indent=2))
        print(report["perf"])
        return 0
    if not RENDER.exists():
        print(f"missing {RENDER}; build first (scripts/build.ps1)")
        return 2
    t0 = time.time()
    report = {"generated": time.strftime("%Y-%m-%d %H:%M"), "sampleRate": FS}
    print("pitch accuracy")
    report["pitch"] = pitch_matrix({
        "Transparent / High Quality / Phase Vocoder": dict(mode="Transparent", quality="High Quality", algorithm="Phase Vocoder"),
        "Vocal / Balanced / Phase Vocoder": dict(mode="Vocal", quality="Balanced", algorithm="Phase Vocoder"),
        "Vocal / Balanced / PSOLA": dict(mode="Vocal", quality="Balanced", algorithm="PSOLA"),
        "Creative / Balanced / Granular": dict(mode="Creative", quality="Balanced", algorithm="Granular"),
        "Vocal / Balanced / Hybrid (Adaptive)": dict(mode="Vocal", quality="Balanced", algorithm="Hybrid"),
    }, args.quick)
    print("formant preservation")
    report["formants"] = formant_suite(args.quick)
    print("integrity")
    report["integrity"] = integrity_suite()
    if not args.no_perf and PERF.exists():
        print("cpu")
        report["perf"] = perf_suite()
    report["seconds"] = round(time.time() - t0, 1)
    out = Path(args.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(report, indent=2))
    print(f"wrote {out} in {report['seconds']} s")
    return 0


if __name__ == "__main__":
    sys.exit(main())
