"""Real-voice evaluation of ZYGOTE PITCH on VocalSet (Wilkins, Seetharaman, Wahl, Pardo, ISMIR 2018; CC BY 4.0).

The dataset is NOT part of this repository. Point --root (or the VOCALSET_ROOT environment variable) at the
"FULL" folder of an extracted VocalSet 1.1 copy. Files are only read.

Real singing has no exact ground truth, so the suite measures properties that can be checked, with estimators
that differ from the plugin's own analysis:

  pitch      frame-wise normalised cross-correlation (NCCF) f0 of input and output (latency-aligned); error of
             the output against input x ratio on frames confidently voiced in both; RMS and gross-error rate
             (|error| > 50 cents)
  formants   long-term average spectrum (third-octave bands, 200 Hz - 5 kHz, voiced frames) of the output
             against the input, with and without formant preservation; RMS distance in dB after removing the
             mean level (a preserved voice should keep its long-term envelope; a non-preserved one moves it)
  robustness clicks / dropouts: 1 ms bands of high-pass energy more than 25 dB above their local median that the
             input does not have; non-finite samples; level change on voiced frames

Usage (repository root, after building):
    .venv/Scripts/python Analysis/Python/vocalset_eval.py --root "<...>/VocalSet/extracted/FULL" [--quick]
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
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np
from scipy.io import wavfile
from scipy.signal import butter, resample, sosfilt

ROOT = Path(__file__).resolve().parents[2]
RENDER = Path(os.environ["ZPITCH_RENDER"]) if os.environ.get("ZPITCH_RENDER") else ROOT / "build" / "release" / "Tools" / "zpitch_render.exe"
OUT_JSON = ROOT / "Analysis" / "Reports" / "generated" / "vocalset.json"

# (category, technique folder) -> label. One file per singer and technique (vowel 'a' when available).
SELECTION = [
    ("scales", "straight", "Scale straight"),
    ("scales", "vibrato", "Scale vibrato"),
    ("scales", "fast_forte", "Scale fast forte"),
    ("arpeggios", "breathy", "Arpeggio breathy"),
    ("arpeggios", "vocal_fry", "Arpeggio vocal fry"),
    ("arpeggios", "belt", "Arpeggio belt"),
    ("arpeggios", "lip_trill", "Arpeggio lip trill"),
    ("long_tones", "messa", "Long tone messa di voce"),
    ("excerpts", "spoken", "Excerpt spoken"),
    ("excerpts", "vibrato", "Excerpt vibrato"),
]

CONFIGS = {
    "Vocal / Balanced / Auto": dict(mode="Vocal", quality="Balanced", algorithm="Auto"),
    "Transparent / High / PV": dict(mode="Transparent", quality="High Quality", algorithm="Phase Vocoder"),
    "Vocal / Balanced / PSOLA": dict(mode="Vocal", quality="Balanced", algorithm="PSOLA"),
    "Creative / Balanced / Granular": dict(mode="Creative", quality="Balanced", algorithm="Granular", preserve=1.0),
}
SHIFTS = [-5, 5]
EXTRA_SHIFTS = {"Vocal / Balanced / Auto": [-12, 12], "Transparent / High / PV": [-12, 12]}
MAX_SECONDS = 6.0


def find_files(root: Path, quick: bool) -> list[dict]:
    singers = sorted(p.name for p in root.iterdir() if p.is_dir())
    if quick:
        singers = [s for s in singers if s in ("female2", "female5", "male3", "male8")]
    out = []
    for singer in singers:
        for cat, tech, label in SELECTION:
            folder = root / singer / cat / tech
            if not folder.is_dir() and tech == "vibrato":
                folder = root / singer / cat / "vibrado"  # one singer's folder is spelled this way
            if not folder.is_dir():
                continue
            wavs = sorted(f for f in folder.iterdir() if f.suffix.lower() == ".wav" and not f.name.startswith("._"))
            if not wavs:
                continue
            pick = next((f for f in wavs if f.stem.endswith("_a")), wavs[0])
            out.append(dict(singer=singer, technique=label, path=str(pick)))
    return out


# ---------------------------------------------------------------------------------------------------------------
def load(path: str) -> tuple[int, np.ndarray]:
    fs, x = wavfile.read(path)
    if x.ndim > 1:
        x = x.mean(axis=1)
    if x.dtype == np.int16:
        x = x.astype(np.float64) / 32768.0
    elif x.dtype == np.int32:
        x = x.astype(np.float64) / 2147483648.0
    else:
        x = x.astype(np.float64)
    return fs, x[: int(MAX_SECONDS * fs)]


def render(fs: int, x: np.ndarray, settings: dict) -> np.ndarray:
    with tempfile.TemporaryDirectory() as d:
        src, dst = os.path.join(d, "in.wav"), os.path.join(d, "out.wav")
        wavfile.write(src, fs, x.astype(np.float32))
        cmd = [str(RENDER), "--in", src, "--out", dst, "--align", "--block", "512"]
        for k, v in settings.items():
            cmd += ["--set", f"{k}={v}"]
        res = subprocess.run(cmd, capture_output=True, text=True)
        if res.returncode != 0:
            raise RuntimeError(res.stderr)
        _, y = wavfile.read(dst)
        return y.astype(np.float64)


def nccf_f0(x: np.ndarray, fs: int, hop: int, fmin: float = 60.0, fmax: float = 1400.0):
    """Frame-wise f0 by normalised cross-correlation (40 ms window), parabolic peak refinement. Returns (f0,
    strength) per hop; strength = NCCF peak value."""
    win = int(0.04 * fs)
    lag_min, lag_max = int(fs / fmax), int(fs / fmin)
    n_frames = max(0, (len(x) - win - lag_max) // hop)
    f0 = np.zeros(n_frames)
    st = np.zeros(n_frames)
    for i in range(n_frames):
        s = i * hop
        a = x[s: s + win]
        ea = np.dot(a, a)
        if ea < 1e-8:
            continue
        seg = x[s: s + win + lag_max]
        # correlation of a with seg[lag : lag + win] for all lags (FFT)
        n = 1 << int(math.ceil(math.log2(len(seg) + win)))
        c = np.fft.irfft(np.fft.rfft(seg, n) * np.conj(np.fft.rfft(a, n)), n)[: lag_max + 1]
        e = np.cumsum(np.concatenate(([0.0], seg ** 2)))
        eb = e[np.arange(lag_max + 1) + win] - e[np.arange(lag_max + 1)]
        r = c / np.sqrt(ea * np.maximum(eb, 1e-12))
        k = lag_min + int(np.argmax(r[lag_min: lag_max]))
        # prefer the shortest lag whose peak is within 3 % of the best (avoids sub-octave picks)
        best = r[k]
        for j in range(lag_min, k):
            if r[j] > 0.97 * best and r[j] >= r[j - 1] and r[j] >= r[j + 1]:
                k = j
                break
        kk = float(k)
        if lag_min < k < lag_max:
            a0, b0, c0 = r[k - 1], r[k], r[k + 1]
            den = a0 - 2 * b0 + c0
            if den < 0:  # a true maximum: refine, offset limited to half a sample
                kk = k + min(0.5, max(-0.5, 0.5 * (a0 - c0) / den))
        else:
            continue  # peak at the edge of the lag range: no estimate for this frame
        f0[i] = fs / kk
        st[i] = r[k]
    return f0, st


def third_octave_ltas(x: np.ndarray, fs: int, voiced_mask: np.ndarray, hop: int) -> np.ndarray:
    """Long-term average spectrum in third-octave bands 200 Hz - 5 kHz (dB), over voiced hops."""
    n = 2048
    w = np.hanning(n)
    centres = 1000.0 * 2.0 ** (np.arange(-7, 8) / 3.0)  # 198 Hz .. 5040 Hz
    acc = np.zeros(len(centres))
    count = 0
    for i, v in enumerate(voiced_mask):
        if not v:
            continue
        s = i * hop
        if s + n > len(x):
            break
        p = np.abs(np.fft.rfft(x[s: s + n] * w)) ** 2
        f = np.arange(len(p)) * fs / n
        for b, fc in enumerate(centres):
            lo, hi = fc * 2 ** (-1 / 6), fc * 2 ** (1 / 6)
            acc[b] += p[(f >= lo) & (f < hi)].sum()
        count += 1
    return 10.0 * np.log10(acc / max(count, 1) + 1e-20)


def clicks(y: np.ndarray, x: np.ndarray, fs: int) -> int:
    """1 ms high-pass (>4 kHz) energy bands more than 25 dB above their 50 ms local median that the input does not
    show (within 10 dB of its own local median at the same place)."""
    sos = butter(4, 4000, btype="highpass", fs=fs, output="sos")
    hy, hx = sosfilt(sos, y), sosfilt(sos, x)
    m = int(0.001 * fs)
    nb = len(y) // m
    ey = 10 * np.log10(np.add.reduceat(hy[: nb * m] ** 2, np.arange(0, nb * m, m)) + 1e-14)
    ex = 10 * np.log10(np.add.reduceat(hx[: nb * m] ** 2, np.arange(0, nb * m, m)) + 1e-14)
    k = 25
    count = 0
    for i in range(k, nb - k):
        my = np.median(ey[i - k: i + k])
        mx = np.median(ex[i - k: i + k])
        if ey[i] > my + 25.0 and ex[i] < mx + 10.0 and ey[i] > -80.0:
            count += 1
    return count


def reference_rows(item: dict, fs: int, x: np.ndarray, f0_in: np.ndarray, st_in: np.ndarray, hop: int) -> list[dict]:
    """Measurement floor: the input resampled by 1/r (exact pitch ratio, formants moved, duration / r) through the
    same f0 estimator; frame i of the output corresponds to input time i * hop * r."""
    rows = []
    t_in = np.arange(len(f0_in)) * hop / fs
    for st in SHIFTS + [-12, 12]:
        r = 2.0 ** (st / 12.0)
        y = resample(x, int(round(len(x) / r)))
        f0_out, st_out = nccf_f0(y, fs, hop, fmin=60.0 * min(1.0, r), fmax=1400.0 * max(1.0, r))
        t_src = np.arange(len(f0_out)) * hop / fs * r
        ok = t_src <= t_in[-1] if len(t_in) else np.zeros(len(f0_out), bool)
        f_in = np.interp(t_src, t_in, f0_in)
        s_in = np.interp(t_src, t_in, st_in)
        voiced = ok & (s_in > 0.85) & (st_out > 0.85) & (f_in > 0) & (f0_out > 0)
        err = 1200.0 * np.log2(np.maximum(f0_out[voiced], 1e-9) / (f_in[voiced] * r)) if voiced.any() else np.array([])
        fine = err[np.abs(err) <= 50.0]
        rows.append(dict(singer=item["singer"], technique=item["technique"], file=Path(item["path"]).name,
                         config="Reference: resampling", shift=st, finite=True, frames=int(voiced.sum()),
                         voiced_input_frames=int((st_in > 0.85).sum()),
                         rms_cents=float(np.sqrt(np.mean(fine ** 2))) if len(fine) else float("nan"),
                         median_abs_cents=float(np.median(np.abs(fine))) if len(fine) else float("nan"),
                         gross_rate=float(np.mean(np.abs(err) > 50.0)) if len(err) else float("nan"),
                         ltas_distance_db=float("nan"), clicks=0, level_change_db=float("nan")))
    return rows


def energy_gate(x: np.ndarray, fs: int, hop: int, n: int, below_db: float = 35.0) -> np.ndarray:
    """True for frames (40 ms) within below_db of the loudest frame: excludes silence and low-level noise, where
    the NCCF can find spurious periodicity (seen before the first note of several files)."""
    win = int(0.04 * fs)
    lv = np.array([10 * np.log10(np.mean(x[i * hop: i * hop + win] ** 2) + 1e-14) for i in range(n)])
    return lv > lv.max() - below_db


def evaluate(item: dict) -> list[dict]:
    fs, x = load(item["path"])
    hop = int(0.01 * fs)
    f0_in, st_in = nccf_f0(x, fs, hop)
    st_in = np.where(energy_gate(x, fs, hop, len(st_in)), st_in, 0.0)
    rows = reference_rows(item, fs, x, f0_in, st_in, hop)
    for cname, base in CONFIGS.items():
        for st in SHIFTS + EXTRA_SHIFTS.get(cname, []):
            r = 2.0 ** (st / 12.0)
            res = {}
            for pres in (1.0, 0.0) if cname == "Vocal / Balanced / Auto" and abs(st) == 5 else (1.0,):
                settings = dict(base, pitch=st)
                settings["preserve"] = pres
                y = render(fs, x, settings)
                finite = bool(np.all(np.isfinite(y)))
                y = np.nan_to_num(y)
                f0_out, st_out = nccf_f0(y, fs, hop, fmin=60.0 * min(1.0, r), fmax=1400.0 * max(1.0, r))
                n = min(len(f0_in), len(f0_out))
                voiced = (st_in[:n] > 0.85) & (st_out[:n] > 0.85) & (f0_in[:n] > 0) & (f0_out[:n] > 0)
                err = 1200.0 * np.log2(np.maximum(f0_out[:n][voiced], 1e-9) / (f0_in[:n][voiced] * r)) if voiced.any() else np.array([])
                gross = float(np.mean(np.abs(err) > 50.0)) if len(err) else float("nan")
                # Untransposed share: energetic frames with some periodicity in both signals (NCCF > 0.5, looser than
                # above so lip trills and fry count) whose output pitch is nearer the input pitch than the target.
                loose = (st_in[:n] > 0.5) & (st_out[:n] > 0.5) & (f0_in[:n] > 0) & (f0_out[:n] > 0)
                if loose.any() and abs(st) >= 2:
                    d_in = np.abs(1200.0 * np.log2(f0_out[:n][loose] / f0_in[:n][loose]))
                    d_tg = np.abs(1200.0 * np.log2(f0_out[:n][loose] / (f0_in[:n][loose] * r)))
                    untransposed = float(np.mean(d_in < d_tg))
                else:
                    untransposed = float("nan")
                untransposed_frames = int(loose.sum()) if abs(st) >= 2 else 0
                fine = err[np.abs(err) <= 50.0]
                vin = (st_in[:n] > 0.85)
                ltas_in = third_octave_ltas(x, fs, vin, hop)
                ltas_out = third_octave_ltas(y, fs, vin, hop)
                d = (ltas_out - ltas_in)
                d -= d.mean()
                lvl = 10 * np.log10((np.mean(y[: len(x)] ** 2) + 1e-14) / (np.mean(x ** 2) + 1e-14))
                res[pres] = dict(finite=finite, frames=int(voiced.sum()), voiced_input_frames=int(vin.sum()),
                                 rms_cents=float(np.sqrt(np.mean(fine ** 2))) if len(fine) else float("nan"),
                                 median_abs_cents=float(np.median(np.abs(fine))) if len(fine) else float("nan"),
                                 gross_rate=gross, untransposed_rate=untransposed, untransposed_frames=untransposed_frames,
                                 ltas_distance_db=float(np.sqrt(np.mean(d ** 2))),
                                 clicks=clicks(y[: len(x)], x, fs), level_change_db=float(lvl))
            row = dict(singer=item["singer"], technique=item["technique"], file=Path(item["path"]).name,
                       config=cname, shift=st, **res[1.0])
            if 0.0 in res:
                row["ltas_distance_db_no_preservation"] = res[0.0]["ltas_distance_db"]
            rows.append(row)
    return rows


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", default=os.environ.get("VOCALSET_ROOT", ""))
    ap.add_argument("--quick", action="store_true")
    ap.add_argument("--workers", type=int, default=max(1, (os.cpu_count() or 4) // 2))
    ap.add_argument("--out", default=str(OUT_JSON))
    ap.add_argument("--render", default="", help="zpitch_render executable (default: the build tree's)")
    args = ap.parse_args()
    if args.render:
        global RENDER
        RENDER = Path(args.render)
        os.environ["ZPITCH_RENDER"] = args.render
    root = Path(args.root)
    if not root.is_dir():
        print("set --root to the VocalSet 'FULL' folder")
        return 2
    items = find_files(root, args.quick)
    print(f"{len(items)} files, {len(CONFIGS)} configurations, {args.workers} workers")
    t0 = time.time()
    rows = []
    with ProcessPoolExecutor(max_workers=args.workers) as ex:
        for i, part in enumerate(ex.map(evaluate, items)):
            rows += part
            if (i + 1) % 10 == 0:
                print(f"  {i + 1}/{len(items)} files ({time.time() - t0:.0f} s)")
    out = Path(args.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(dict(generated=time.strftime("%Y-%m-%d %H:%M"), files=len(items),
                                   seconds=round(time.time() - t0, 1), rows=rows), indent=1))
    print(f"wrote {out} ({len(rows)} rows) in {time.time() - t0:.0f} s")
    return 0


if __name__ == "__main__":
    sys.exit(main())
