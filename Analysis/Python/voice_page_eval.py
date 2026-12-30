"""What the VOICE page does to recorded voices. Every measure has a truth or a natural counterpart, and "off" is always there.

Suites
  print    A low recording of which only every D-th harmonic is left (the mean of D copies moved by 1/D of a period each) is a
           high voice whose truth is known. The plug-in sings it an octave down; its new harmonics, half-way between the old
           ones, are compared with those taken away. Two singers the voice model never heard; print = two seconds of a fast
           scale on each of five vowels, other recordings than the ones tested. "systematic": mean error per recording and mel
           node, without what the scatter of single harmonics leaves in it; "frame": RMS of single frames.
  breath   Swell of the breath once per period: correlation of the middles of neighbouring gaps, one fundamental apart, against
           the envelope of the harmonics (0 = steady hiss). Input by pitch (how voices are) and output by transposition.
  side     Everything else: frames kept and frames at the wrong pitch, cents, bursts, level of the breath, on recordings.

    .venv/Scripts/python Analysis/Python/voice_page_eval.py --vocalset "<path>/VocalSet/FULL" --out voice_page.json
"""
from __future__ import annotations

import os

for _v in ("OPENBLAS_NUM_THREADS", "OMP_NUM_THREADS", "MKL_NUM_THREADS"):
    os.environ.setdefault(_v, "1")

import argparse
import json
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np
from scipy.io import wavfile
from scipy.ndimage import map_coordinates, spline_filter1d

sys.path.insert(0, str(Path(__file__).parent))
import material_eval as M  # noqa: E402
import vocalset_eval as V  # noqa: E402
import voice_eval as W  # noqa: E402
import voice_model as VM  # noqa: E402

BASE = dict(mode="Vocal", quality="Balanced", autolevel=0)
BANDS = ((1000, 3000), (3000, 6000), (6000, 10000))
PITCHES = ((100, 160), (160, 230), (230, 320), (320, 420), (420, 560))


def render(x: np.ndarray, fs: int, settings: dict, exe, learn: np.ndarray | None = None) -> np.ndarray:
    with tempfile.TemporaryDirectory() as d:
        wavfile.write(d + "/in.wav", fs, x.astype(np.float32))
        cmd = [exe or str(M.RENDER), "--in", d + "/in.wav", "--out", d + "/out.wav", "--align"]
        if learn is not None:
            wavfile.write(d + "/learn.wav", fs, learn.astype(np.float32))
            cmd += ["--learn", d + "/learn.wav"]
        for k, v in dict(BASE, **settings).items():
            cmd += ["--set", f"{k}={v}"]
        r = subprocess.run(cmd, capture_output=True, text=True)
        if r.returncode != 0:
            raise RuntimeError(r.stderr)
        return wavfile.read(d + "/out.wav")[1].astype(np.float64)[: len(x)]


def wavs(folder: Path) -> list[Path]:
    return sorted(p for p in folder.glob("*.wav") if not p.name.startswith("._")) if folder.is_dir() else []


def steady(valid: np.ndarray, track: np.ndarray, fs: int, periods: float, first: float, hop: float) -> list[int]:
    """Centres of windows of so many periods that lie within one clearly pitched stretch."""
    count = np.concatenate([[0], np.cumsum(valid)])
    out = []
    for c in range(int(first * fs), len(track) - int(first * fs), int(hop * fs)):
        h = int(0.5 * periods * fs / track[c]) + 2
        if count[min(len(track), c + h)] - count[max(0, c - h)] == 2 * h:
            out.append(c)
    return out


# ---------------------------------------------------------------------------------------------------------------
def print_case(job) -> list[dict]:
    root, singer, path, d, exe = job
    W.FMAX = 8800.0
    fs, x = V.load(path)
    x = x[: int(5 * fs)]
    t = W.pitch_track(x, fs)
    if t is None:
        return []
    cycles, valid, track, _ = t
    centres = steady(valid, track, fs, 8.4, 0.1, 0.01)
    if len(centres) < 40:
        return []
    truth = W.Reader(x, cycles, 1.0, fs)
    levels = {c: truth.frame(c, track[c])[1] for c in centres[4:-4:2]}
    n, spline, high = np.arange(len(x)), spline_filter1d(x, order=3), np.zeros(len(x))
    for q in range(d):
        high += map_coordinates(spline, [np.interp(cycles + (q - 0.5 * (d - 1)) / d, cycles, n)], order=3, prefilter=False, mode="nearest") / d
    on = np.zeros(len(x))
    for c in centres:
        on[max(0, c - fs // 100): c + fs // 100] = 1
    high *= np.minimum(1.0, np.convolve(on, np.hanning(fs // 50 + 1) * 100 / fs, "same"))
    learn = []
    for v in "aeiou":
        f = [p for p in wavs(Path(root) / singer / "scales" / "fast_forte") if p.stem.endswith("_" + v)]
        if f:
            learn += [V.load(str(f[0]))[1][int(0.3 * fs): int(2.3 * fs)], np.zeros(fs // 10)]
    rows = []
    for name, extra, take in (("off", {}, None), ("general voice", dict(voicePrint=1), None), ("voice print", dict(voicePrint=1), np.concatenate(learn))):
        y = render(high, fs, dict(extra, pitch=-12), exe, take)
        W.FMAX = 5000.0
        out = W.Reader(y, cycles * d, 0.5, fs)
        for c, ref in levels.items():
            b = out.frame(c, track[c] * d)
            if b is None:
                continue
            k = np.arange(1, len(b[0]) + 1) * (d // 2)
            k = k[k <= len(ref)]
            r, e, old = ref[k - 1], b[1][: len(k)] - ref[k - 1], k % d == 0
            ok = r > r.max() - 50
            if (ok & old).sum() < 3:
                continue
            e = e - np.median(e[ok & old])
            rows += [(name, float(track[c] * d), float(b[0][i]), float(e[i]), path) for i in np.nonzero(ok & ~old)[0]]
    return rows


def print_suite(root: Path, ex, exe) -> list[dict]:
    jobs = []
    for s in ("male4", "male9"):
        for cat, tech in (("scales", "slow_piano"), ("arpeggios", "straight"), ("arpeggios", "slow_forte"), ("excerpts", "straight")):
            jobs += [(str(root), s, str(p), d, exe) for p in wavs(root / s / cat / tech)[:3] for d in (2, 4)]
    r = [v for q in ex.map(print_case, jobs) for v in q]
    name, f0, f, e = np.array([v[0] for v in r]), *(np.array([v[i] for v in r], float) for i in (1, 2, 3))
    key = np.unique([v[4] for v in r], return_inverse=True)[1] * 100 + np.clip(np.round(VM.node_of(np.maximum(f, 80.0))), 0, 95).astype(int)
    rows = []
    for lo, hi in ((180, 300), (300, 420), (420, 700)):
        for m in ("off", "general voice", "voice print"):
            here = (name == m) & (f0 >= lo) & (f0 < hi)
            row = dict(suite="print", f0=[lo, hi], variant=m)
            for part, i in (("fundamental", here & (f < 0.6 * f0)), ("overtones", here & (f > 0.6 * f0) & (f > 250) & (f < 5000))):
                row[part] = VM.systematic(key[i], e[i])
                row[part + "_frame"] = float(np.sqrt(np.mean(e[i] ** 2)))
                row[part + "_mean"] = float(np.mean(e[i]))
            rows.append(row)
            print(f"print, voice at {lo}-{hi} Hz, {m:13s}: new fundamental {row['fundamental']:5.1f} dB off (mean {row['fundamental_mean']:+.1f}), new overtones {row['overtones']:.2f} dB (single frames {row['overtones_frame']:.1f})")
    return rows


# ---------------------------------------------------------------------------------------------------------------
def swell(y: np.ndarray, cycles: np.ndarray, ratio: float, fs: int, centres: list[int], track: np.ndarray) -> list[float]:
    spline = spline_filter1d(y, order=3)
    num, den = np.zeros(3), np.zeros(3)
    for c in centres:
        f = track[c] * ratio
        top = int(min(10000.0, 0.45 * fs) / f)
        per = 1 << int(np.ceil(np.log2(2.3 * (top + 1))))
        p = cycles[c] + (np.arange(8 * per) - 4 * per) / (per * ratio)
        if p[0] <= cycles[0] or p[-1] >= cycles[-1]:
            continue
        lo, hi = int(np.searchsorted(cycles, p[0])) - 1, int(np.searchsorted(cycles, p[-1])) + 1
        s = map_coordinates(spline, [np.interp(p, cycles[lo:hi + 1], np.arange(lo, hi + 1))], order=3, prefilter=False, mode="nearest")
        w = W.blackman_harris(len(p))
        z = np.fft.rfft(np.roll(s * w, -4 * per)) / w.sum()
        k = np.arange(1, top)
        h, m, fm = z[8 * k], z[8 * k + 4], (k + 0.5) * f
        for b, (a, e) in enumerate(BANDS):
            u = np.nonzero((fm[:-1] >= a) & (fm[1:] < e))[0]
            if len(u) >= 2:
                pulse, g = np.sum(h[u + 1] * np.conj(h[u])), 1.0 / (np.sum(np.abs(h[u]) ** 2) + 1e-30)
                num[b] += (np.sum(m[u + 1] * np.conj(m[u])) * np.conj(pulse) / (abs(pulse) + 1e-30)).real * g
                den[b] += 0.5 * np.sum(np.abs(m[u + 1]) ** 2 + np.abs(m[u]) ** 2) * g
    return [float(a / b) if b > 0 else float("nan") for a, b in zip(num, den)]


def breath_case(job) -> list[dict]:
    path, exe = job
    fs, x = V.load(path)
    x = x[: int(5 * fs)]
    t = W.pitch_track(x, fs)
    if t is None:
        return []
    cycles, valid, track, _ = t
    centres = steady(valid, track, fs, 9.0, 0.15, 0.02)
    if len(centres) < 15:
        return []
    rows = []
    for lo, hi in PITCHES:
        q = [c for c in centres if lo <= track[c] < hi]
        if len(q) >= 12:
            rows.append(dict(suite="breath", what="natural", f0=[lo, hi], swell=swell(x, cycles, 1.0, fs, q, track)))
    for st in (-12, -5, 5, 12):
        for v in (0, 1):
            y = render(x, fs, dict(pitch=st, breathPulse=v), exe)
            for lo, hi in PITCHES:
                q = [c for c in centres if lo <= track[c] < hi]
                if len(q) >= 12:
                    rows.append(dict(suite="breath", what="on" if v else "off", shift=st, f0=[lo, hi], out=float(np.median(track[q])) * 2 ** (st / 12), swell=swell(y, cycles, 2 ** (st / 12), fs, q, track)))
    return rows


def breath_suite(root: Path, ex, exe) -> list[dict]:
    jobs = []
    for s in sorted(p for p in root.iterdir() if p.is_dir()):
        for cat, tech in (("arpeggios", "breathy"), ("scales", "straight"), ("long_tones", "straight"), ("scales", "slow_piano")):
            jobs += [(str(p), exe) for p in wavs(s / cat / tech) if p.stem.endswith("_a")][:1]
    rows = [r for q in ex.map(breath_case, jobs) for r in q]
    med = lambda q, b: np.nanmedian([r["swell"][b] for r in q]) if q else float("nan")  # noqa: E731
    natural = {tuple(p): [med([r for r in rows if r["what"] == "natural" and tuple(r["f0"]) == p], b) for b in range(3)] for p in PITCHES}
    for p in PITCHES:
        print(f"breath, voices at {p[0]}-{p[1]} Hz by nature: 3-6 kHz {natural[p][1]:.2f}, 6-10 kHz {natural[p][2]:.2f}")
    for st in (-12, -5, 5, 12):
        for p in PITCHES[1:4]:
            q = {v: [r for r in rows if r.get("shift") == st and r["what"] == v and tuple(r["f0"]) == p] for v in ("off", "on")}
            goal = next((natural[g] for g in PITCHES if q["on"] and g[0] <= np.median([r["out"] for r in q["on"]]) < g[1]), [float("nan")] * 3)
            print(f"breath {st:+3d}, from {p[0]}-{p[1]} Hz: 3-6 kHz off {med(q['off'], 1):+.2f} on {med(q['on'], 1):+.2f} (voices there {goal[1]:.2f}), 6-10 kHz off {med(q['off'], 2):+.2f} on {med(q['on'], 2):+.2f} ({goal[2]:.2f})")
    return rows


# ---------------------------------------------------------------------------------------------------------------
VARIANTS = {"off": {}, "breath": dict(breathPulse=1), "print": dict(voicePrint=1), "both": dict(breathPulse=1, voicePrint=1)}


def side_case(job) -> list[dict]:
    item, st, exe = job
    W.FMAX = 5000.0
    fs, x = V.load(item["path"])
    x = x[: int(5 * fs)]
    hop, r = int(0.01 * fs), 2 ** (st / 12)
    f0, s = V.nccf_f0(x, fs, hop)
    s = np.where(V.energy_gate(x, fs, hop, len(s)), s, 0.0)
    t = W.pitch_track(x, fs)
    frames = steady(t[1], t[2], fs, 0.1 * t[2].min(), 0.1, 0.03) if t else []
    base = {c: W.Reader(x, t[0], 1.0, fs).frame(c, t[2][c]) for c in frames} if t else {}
    rows = []
    for name, extra in VARIANTS.items():
        y = render(x, fs, dict(extra, pitch=st), exe)
        g, q = V.nccf_f0(y, fs, hop, fmin=60 * min(1, r), fmax=1400 * max(1, r))
        n = min(len(f0), len(g))
        ok = (s[:n] > 0.85) & (q[:n] > 0.85) & (f0[:n] > 0) & (g[:n] > 0)
        e = 1200 * np.log2(np.maximum(g[:n][ok], 1e-9) / (f0[:n][ok] * r))
        fine = e[np.abs(e) <= 50]
        row = dict(suite="side", variant=name, shift=st, file=Path(item["path"]).name, technique=item["technique"], voiced=int((s[:n] > 0.85).sum()), frames=int(ok.sum()),
                   wrong=int((np.abs(e) > 50).sum()), rms_cents=float(np.sqrt(np.mean(fine ** 2))) if len(fine) else float("nan"), clicks=V.clicks(y, x, fs), finite=bool(np.isfinite(y).all()))
        if len(frames) > 10:
            rd, nin, nout, gains = W.Reader(y, t[0], r, fs), [], [], []
            for c in frames:
                p, b = base[c], rd.frame(c, t[2][c])
                if p is None or b is None or len(p[0]) < 3:
                    continue
                line = lambda v: np.interp(np.log(v), np.log(p[0]), p[1])  # noqa: B023, E731
                ref = line(b[0])
                k = (b[0] >= p[0][0]) & (b[0] <= p[0][-1]) & (ref > p[1].max() - 50)
                if k.sum() >= 4:
                    gains.append((b[1] - ref)[k].mean())
                    nin.append((p[3], p[4] - line(p[3])))
                    nout.append((b[3], b[4] - line(b[3])))
            if gains:
                row["breath_db"] = W.noise_change(nin, nout, float(np.mean(gains)))["noise"]
        rows.append(row)
    return rows


def side_suite(root: Path, ex, exe, step: int) -> list[dict]:
    items = V.find_files(root, False)[::step]
    rows = [r for q in ex.map(side_case, [(i, s, exe) for i in items for s in (-12, -5, 5, 12)]) for r in q]
    for st in (-12, -5, 5, 12):
        for v in VARIANTS:
            q = [r for r in rows if r["shift"] == st and r["variant"] == v]
            print(f"side {st:+3d} {v:6s}: frames kept {sum(r['frames'] for r in q)} of {sum(r['voiced'] for r in q)}, wrong pitch {sum(r['wrong'] for r in q)}, "
                  f"{np.nanmedian([r['rms_cents'] for r in q]):.1f} cents, bursts {sum(r['clicks'] for r in q)}, breath {np.nanmedian([r.get('breath_db', np.nan) for r in q]):+.2f} dB, all finite {all(r['finite'] for r in q)}")
    return rows


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--vocalset", type=Path, required=True)
    ap.add_argument("--suite", nargs="*", default=["print", "breath", "side"])
    ap.add_argument("--exe")
    ap.add_argument("--step", type=int, default=6, help="side: every n-th recording")
    ap.add_argument("--workers", type=int, default=6)
    ap.add_argument("--out", type=Path)
    a = ap.parse_args()
    t0, rows = time.time(), []
    with ProcessPoolExecutor(a.workers) as ex:
        if "print" in a.suite:
            rows += print_suite(a.vocalset, ex, a.exe)
        if "breath" in a.suite:
            rows += breath_suite(a.vocalset, ex, a.exe)
        if "side" in a.suite:
            rows += side_suite(a.vocalset, ex, a.exe, a.step)
    print(f"{time.time() - t0:.0f} s")
    if a.out:
        a.out.parent.mkdir(parents=True, exist_ok=True)
        a.out.write_text(json.dumps(dict(rows=rows)))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
